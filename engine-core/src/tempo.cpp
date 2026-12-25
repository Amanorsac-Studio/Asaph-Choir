#include "tempo.h"

#include <algorithm>
#include <cmath>

namespace asaph {

TempoMap::TempoMap(std::vector<TempoPoint> points) : p_(std::move(points)) {
    if (p_.empty()) p_.push_back({});
    std::stable_sort(p_.begin(), p_.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    for (size_t i = 1; i < p_.size();)                          // same beat twice: the later entry wins
        if (p_[i].beat - p_[i - 1].beat < 1e-9) p_.erase(p_.begin() + static_cast<std::ptrdiff_t>(i) - 1);
        else ++i;
    p_[0].glide = false;
    at_.assign(p_.size(), p_[0].beat * 60 / p_[0].bpm);
    for (size_t i = 1; i < p_.size(); ++i) {
        const double len = p_[i].beat - p_[i - 1].beat, b0 = p_[i - 1].bpm, k = slope(i - 1);
        at_[i] = at_[i - 1] + (std::abs(k) < 1e-9 ? 60 * len / b0 : 60 / k * std::log1p(k * len / b0));
    }
}

size_t TempoMap::segment(double beat) const noexcept {
    const auto it = std::upper_bound(p_.begin(), p_.end(), beat, [](double b, const TempoPoint& p) { return b < p.beat; });
    return it == p_.begin() ? 0 : static_cast<size_t>(it - p_.begin()) - 1;
}

double TempoMap::slope(size_t i) const noexcept {
    return i + 1 < p_.size() && p_[i + 1].glide ? (p_[i + 1].bpm - p_[i].bpm) / (p_[i + 1].beat - p_[i].beat) : 0;
}

double TempoMap::seconds(double beat) const noexcept {
    const size_t i = segment(beat);
    const double d = beat - p_[i].beat, k = d > 0 ? slope(i) : 0;
    return at_[i] + (std::abs(k) < 1e-9 ? 60 * d / p_[i].bpm : 60 / k * std::log1p(k * d / p_[i].bpm));
}

double TempoMap::beats(double s) const noexcept {
    const auto it = std::upper_bound(at_.begin(), at_.end(), s);
    const size_t i = it == at_.begin() ? 0 : static_cast<size_t>(it - at_.begin()) - 1;
    const double d = s - at_[i], k = d > 0 ? slope(i) : 0;
    return p_[i].beat + (std::abs(k) < 1e-9 ? d * p_[i].bpm / 60 : p_[i].bpm / k * std::expm1(k * d / 60));
}

double TempoMap::bpm(double beat) const noexcept {
    const size_t i = segment(beat);
    return p_[i].bpm + slope(i) * std::max(0.0, beat - p_[i].beat);
}

void TempoFollower::load(std::vector<TempoPoint> points) {
    known_ = !points.empty();
    map_ = known_ ? TempoMap(std::move(points)) : TempoMap();
    last_ = false;
}

bool TempoFollower::matches(double beat, double bpm, double window, double tolerance) const {
    double lo = std::min(map_.bpm(beat - window), map_.bpm(beat + window)), hi = std::max(map_.bpm(beat - window), map_.bpm(beat + window));
    const auto& p = map_.points();
    auto it = std::lower_bound(p.begin(), p.end(), beat - window, [](const TempoPoint& a, double b) { return a.beat < b; });
    for (; it != p.end() && it->beat <= beat + window; ++it) { lo = std::min(lo, it->bpm); hi = std::max(hi, it->bpm); }
    return bpm >= lo - tolerance && bpm <= hi + tolerance;
}

// The DAW runs at `bpm` from `from` on. What is known after the next recorded
// change stays, so editing one tempo does not forget the rest of the song.
void TempoFollower::assign(double from, double seen, double bpm) {
    auto p = map_.points();
    from = std::max(0.0, from);
    for (const auto& q : p) if (std::abs(q.beat - from) < 2e-3) from = q.beat;
    std::erase_if(p, [&](const TempoPoint& q) { return q.beat >= from && q.beat <= std::max(from, seen); });
    const auto next = std::find_if(p.begin(), p.end(), [&](const TempoPoint& q) { return q.beat > from; });
    p.insert(next, {from, bpm});
    for (size_t i = 1; i < p.size();)                           // drop changes that change nothing
        if (std::abs(p[i].bpm - p[i - 1].bpm) < 1e-9) p.erase(p.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;
    if (p.size() <= kMaxPoints) map_ = TempoMap(std::move(p));
}

bool TempoFollower::observe(double beat, double bpm, double blockSeconds, bool playing) {
    if (!std::isfinite(beat) || !std::isfinite(bpm) || bpm < kMinBpm || bpm > kMaxBpm || std::abs(beat) > 1e6) return false;
    const auto before = map_;
    if (!known_) {
        map_ = TempoMap(bpm);
        known_ = true;
    } else if (!playing) {
        // A parked playhead is only trusted for songs with one tempo: some DAWs
        // report the tempo of a different spot while stopped.
        if (map_.points().size() == 1 && std::abs(map_.points()[0].bpm - bpm) > 5e-4) map_ = TempoMap(bpm);
    } else {
        const double moved = beat - lastBeat_, slow = std::min(bpm, lastBpm_), fast = std::max(bpm, lastBpm_);
        const bool follows = last_ && moved > lastSeconds_ * slow / 60 - 2e-3 && moved < lastSeconds_ * fast / 60 + 2e-3;
        const bool steady = follows && std::abs(bpm - lastBpm_) < 1e-6;
        // During a slide the tempo differs in every block; steps of 0.04 bpm are plenty.
        const double window = std::min(0.1, 1.5 * blockSeconds * bpm / 60);
        if (!matches(beat, bpm, window, steady ? 5e-4 : 0.04)) {
            double from = beat;
            if (follows && !steady) {                           // how far the last block got tells where the change was
                const double x = (moved * 60 - lastSeconds_ * bpm) / (lastBpm_ - bpm);
                from = lastBeat_ + std::clamp(x, 0.0, lastSeconds_) * lastBpm_ / 60;
            }
            if (steady) {                                       // a change that is no longer there: undo it where it began
                from = lastBeat_;
                for (const auto& q : map_.points())
                    if (q.beat > 0 && q.beat <= from && q.beat >= from - 2 * window - moved && std::abs(map_.bpm(q.beat - 1e-6) - bpm) < 5e-4) from = q.beat;
            }
            assign(from, beat, bpm);
        }
    }
    last_ = playing;
    lastBeat_ = beat;
    lastBpm_ = bpm;
    lastSeconds_ = blockSeconds;
    quiet_ = map_ == before ? quiet_ + blockSeconds : 0;
    if (map_ == planned_) return false;
    return !playing || quiet_ > 0.3 || std::abs(map_.seconds(beat) - planned_.seconds(beat)) > 0.008;
}

} // namespace asaph
