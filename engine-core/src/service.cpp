#include "service.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace asaph {
namespace {
std::uint64_t taskKey(const PhraseJob& p, bool rehearsal) { return rehearsal ? p.key ^ 0x9e3779b97f4a7c15ULL : p.key; }
bool rehearses(const PhraseJob& p) { return p.singers && p.bus != kCongregation && p.settings.sectionSize > 1; }
}

RenderService::RenderService(Player& p, int threads, size_t cacheBytes) : player_(p), maxBytes_(cacheBytes) {
    if (threads <= 0) threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 6);
    for (int i = 0; i < threads; ++i) threads_.emplace_back([this] { work(); });
}

RenderService::~RenderService() {
    {
        std::lock_guard l(m_);
        stop_ = true;
        for (auto& r : running_) *r.second = true;
    }
    wake_.notify_all();
    for (auto& t : threads_) t.join();
}

RenderService::Audio RenderService::findLocked(std::uint64_t key) {
    const auto it = cache_.find(key);
    if (it == cache_.end()) return nullptr;
    lru_.splice(lru_.begin(), lru_, it->second);
    return it->second->audio;
}

void RenderService::setPlan(Plan plan, double playhead) {
    std::lock_guard l(m_);
    std::unordered_set<std::uint64_t> old;
    for (const auto& p : plan_.phrases) old.insert(p.key);
    plan_ = std::move(plan);
    queue_.clear();
    for (size_t i = 0; i < plan_.phrases.size(); ++i)
        if (!findLocked(plan_.phrases[i].key)) {
            queue_.push_back({i, false});
            if (rehearses(plan_.phrases[i]) && !takes_.contains(plan_.phrases[i].shape)) queue_.push_back({i, true});
        }
    // Back of the queue renders first: fresh edits, then what plays next, crowd last.
    const auto rank = [&](const Task& t) {
        const auto& p = plan_.phrases[t.phrase];
        const double ahead = p.endSeconds >= playhead ? p.startSeconds - playhead : 1e5 + p.startSeconds;
        return ahead + (old.contains(p.key) ? 1e6 : 0) + (p.bus == kCongregation ? 1e7 : 0) + (p.singers && !t.rehearsal ? 1e8 : 0);
    };
    std::stable_sort(queue_.begin(), queue_.end(), [&](const Task& a, const Task& b) { return rank(a) > rank(b); });
    std::unordered_set<std::uint64_t> shapes;
    for (const auto& p : plan_.phrases) shapes.insert(p.shape);
    std::erase_if(takes_, [&](const auto& t) { return !shapes.contains(t.first); });
    // A take nobody will hear is abandoned, so the new one starts at once.
    std::unordered_set<std::uint64_t> wanted;
    for (const auto& p : plan_.phrases) { wanted.insert(p.key); wanted.insert(taskKey(p, true)); }
    for (auto& [key, abandon] : running_) if (!wanted.contains(key)) *abandon = true;
    publishLocked();
    wake_.notify_all();
    idle_.notify_all();
}

// The singers take one phrase at a time. A second worker keeps them fed while the first one mixes;
// more would only claim phrases early and hold them against a change of plan.
bool RenderService::readyToWorkLocked() const {
    return !queue_.empty() && (running_.size() < 2 || !plan_.phrases[queue_.back().phrase].singers);
}

void RenderService::work() {
    std::unique_lock l(m_);
    while (true) {
        wake_.wait(l, [&] { return stop_ || readyToWorkLocked(); });
        if (stop_) return;
        const bool rehearsal = queue_.back().rehearsal;
        PhraseJob job = plan_.phrases[queue_.back().phrase];
        queue_.pop_back();
        const auto task = taskKey(job, rehearsal);
        if (rehearsal) job.settings.sectionSize = 1;
        if (running_.contains(task) || cache_.contains(job.key)) continue;
        const auto abandon = std::make_shared<std::atomic<bool>>(false);
        running_[task] = abandon;
        l.unlock();
        dsp::StereoBuffer take;
        std::string trouble;
        try {
            take = renderPhrase(job, *abandon);
        } catch (const std::exception& e) {                     // the song still plays, with the placeholder singer
            trouble = e.what();
            job.singers = nullptr;
            take = renderPhrase(job, *abandon);
        }
        l.lock();
        running_.erase(task);
        if (!trouble.empty()) trouble_ = trouble;
        wake_.notify_all();
        if (*abandon) {                                         // undone again meanwhile: it is wanted after all
            for (size_t i = 0; i < plan_.phrases.size(); ++i)
                if (plan_.phrases[i].key == job.key && !cache_.contains(job.key)) { queue_.push_back({i, rehearsal}); break; }
            continue;
        }
        auto audio = std::make_shared<const dsp::StereoBuffer>(std::move(take));
        ++finished_;
        const bool inPlan = std::any_of(plan_.phrases.begin(), plan_.phrases.end(), [&](const auto& p) { return p.shape == job.shape; });
        if (rehearsal) {                                        // heard until the full section replaces it
            if (inPlan && !takes_.contains(job.shape)) takes_[job.shape] = std::move(audio);
            publishLocked();
            idle_.notify_all();
            continue;
        }
        const size_t bytes = audio->left.size() * 2 * sizeof(float);
        lru_.push_front({job.key, std::move(audio), bytes});
        cache_[job.key] = lru_.begin();
        bytes_ += bytes;
        if (inPlan)
            takes_[job.shape] = lru_.front().audio;
        trimLocked();
        publishLocked();
        idle_.notify_all();
    }
}

void RenderService::trimLocked() {
    std::unordered_set<std::uint64_t> inUse;
    for (const auto& p : plan_.phrases) inUse.insert(p.key);
    for (auto it = lru_.end(); bytes_ > maxBytes_ && it != lru_.begin();) {
        --it;
        if (inUse.contains(it->key)) continue;
        bytes_ -= it->bytes;
        cache_.erase(it->key);
        it = lru_.erase(it);
    }
}

void RenderService::publishLocked() {
    auto t = std::make_unique<Timeline>();
    t->tempo = plan_.tempo;
    t->rate = plan_.sampleRate;
    for (const auto& p : plan_.phrases) {
        const auto it = cache_.find(p.key);
        if (it != cache_.end()) takes_[p.shape] = it->second->audio;
        if (const auto take = takes_.find(p.shape); take != takes_.end())
            t->clips.push_back({std::llround((p.startSeconds - kPreroll) * p.sampleRate), p.bus, take->second});
    }
    player_.publish(std::move(t));
}

int RenderService::remainingLocked() const {
    int n = 0;
    for (const auto& p : plan_.phrases) n += !cache_.contains(p.key);
    return n;
}
std::string RenderService::trouble() { std::lock_guard l(m_); return trouble_; }

template <class Done> bool RenderService::waitLocked(std::unique_lock<std::mutex>& l, int ms, Done done) {
    while (!done()) {
        const auto before = finished_;
        if (!idle_.wait_for(l, std::chrono::milliseconds(ms), [&] { return done() || finished_ != before; })) return false;
    }
    return true;
}

int RenderService::remaining() { std::lock_guard l(m_); return remainingLocked(); }

bool RenderService::waitIdle(int ms) {
    std::unique_lock l(m_);
    return waitLocked(l, ms, [&] { return remainingLocked() == 0; });
}

bool RenderService::waitReady(double from, double to, int ms) {
    std::unique_lock l(m_);
    return waitLocked(l, ms, [&] {
        return std::none_of(plan_.phrases.begin(), plan_.phrases.end(), [&](const auto& p) {
            const double tail = p.bus == kCongregation ? 6 : 2;     // room and release ring on
            return p.startSeconds - kPreroll <= to && p.endSeconds + tail >= from && !cache_.contains(p.key);
        });
    });
}

std::vector<RenderService::PhraseState> RenderService::phrases() {
    std::lock_guard l(m_);
    std::vector<PhraseState> out;
    for (const auto& p : plan_.phrases) out.push_back({p.bus, p.startSeconds, p.endSeconds, cache_.contains(p.key), takes_.contains(p.shape)});
    return out;
}

std::vector<RenderService::Audio> RenderService::audio(Plan& planOut) {
    std::lock_guard l(m_);
    planOut = plan_;
    std::vector<Audio> out;
    for (const auto& p : plan_.phrases) out.push_back(findLocked(p.key));
    return out;
}

} // namespace asaph
