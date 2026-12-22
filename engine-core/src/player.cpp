#include "player.h"

#include <algorithm>
#include <cmath>

namespace asaph {

Player::~Player() {
    collect();
    delete pending_.load();
    delete current_;
    delete fading_;
}

void Player::prepare(double sampleRate) { fadeLen_ = std::max(1, static_cast<int>(sampleRate * 0.02)); }

void Player::publish(std::unique_ptr<Timeline> t) {
    delete pending_.exchange(t.release(), std::memory_order_acq_rel); // never seen by the audio thread
    collect();
}

void Player::collect() {
    unsigned r = retireRead_.load(std::memory_order_relaxed);
    while (r != retireWrite_.load(std::memory_order_acquire)) {
        delete retired_[r % retired_.size()];
        retireRead_.store(++r, std::memory_order_release);
    }
}

bool Player::take() noexcept {
    if (fading_) {
        if (fadeLeft_ > 0) return false;
        const unsigned w = retireWrite_.load(std::memory_order_relaxed);
        if (w - retireRead_.load(std::memory_order_acquire) >= retired_.size()) return false; // ring full: retry next block
        retired_[w % retired_.size()] = fading_;
        retireWrite_.store(w + 1, std::memory_order_release);
        fading_ = nullptr;
    }
    if (Timeline* next = pending_.exchange(nullptr, std::memory_order_acq_rel)) {
        fading_ = current_;
        current_ = next;
        fadeLeft_ = fading_ ? fadeLen_ : 0;
        return true;
    }
    return false;
}

void Player::render(const Timeline& t, std::int64_t pos, int offset, int n, const Outputs& out,
                    float from, float to) noexcept {
    for (const auto& c : t.clips) {
        const auto a = std::max(c.start, pos), b = std::min(c.end(), pos + n);
        if (a >= b) continue;
        const auto bus = static_cast<size_t>(c.bus);
        const float* src[2] = {c.audio->left.data() + (a - c.start), c.audio->right.data() + (a - c.start)};
        const float step = (to - from) / static_cast<float>(n);
        const float g0 = from + step * static_cast<float>(a - pos);
        for (size_t ch = 0; ch < 2; ++ch) {
            for (float* dst : {out[bus][ch], out[kMix][ch]}) {
                if (!dst) continue;
                float g = g0 * smooth_[bus];
                const float dg = step * smooth_[bus];
                float* d = dst + offset + (a - pos);
                for (std::int64_t i = 0; i < b - a; ++i, g += dg) d[i] += src[ch][i] * g;
            }
        }
    }
}

Player::Where Player::process(std::int64_t position, bool playing, const Outputs& out, int samples, const double* beat) noexcept {
    for (const auto& bus : out)
        for (float* ch : bus)
            if (ch) std::fill(ch, ch + samples, 0.0f);
    const bool swapped = take();
    if (beat && current_) {
        position = current_->sampleAt(*beat);
    } else if (swapped && fading_) {                                             // a new tempo keeps the beat
        const auto same = current_->sampleAt(fading_->beatAt(position));
        if (std::abs(same - position) > 2) position = same;
    }
    const Where where{position, beat ? *beat : current_ ? current_->beatAt(position) : 0.0};
    if (swapped && fading_) {
        // The old audio carries on from where it was; the new starts on the true
        // position under cover of the crossfade.
        fadePos_ = expected_ >= 0 ? expected_ : fading_->sampleAt(where.beat);
        if (expected_ >= 0) {
            expected_ = current_->sampleAt(fading_->beatAt(expected_));
            const auto off = std::abs(position - expected_);
            if (off > 2 && off < 6 * fadeLen_) expected_ = position;
        }
    }
    // Host positions jitter by a sample, and run slightly off while a tempo change
    // is being learned. Following that would click, so only real jumps are followed.
    if (playing && expected_ >= 0 && position != expected_) {
        const auto off = std::abs(position - expected_);
        const bool sounding = current_ && std::any_of(current_->clips.begin(), current_->clips.end(),
            [&](const Clip& c) { return c.start < expected_ + samples && c.end() > expected_; });
        if (off <= 2 || (sounding && off < 6 * fadeLen_)) position = expected_;
        else transport_ = 0;                                                     // jump or loop: fade back in
    }
    if (!playing && transport_ > 0 && expected_ >= 0) position = expected_;      // fade out in place

    // Small slices keep gain and transport ramps smooth at any host block size.
    for (int done = 0; done < samples;) {
        const int n = std::min(64, samples - done);
        for (size_t b = 0; b < smooth_.size(); ++b)
            smooth_[b] += 0.25f * (gain_[b].load(std::memory_order_relaxed) - smooth_[b]);
        const float t0 = transport_;
        transport_ = std::clamp(t0 + (playing ? 1.f : -1.f) * static_cast<float>(n) / static_cast<float>(fadeLen_) * 2, 0.f, 1.f);
        if (t0 > 0 || transport_ > 0) {
            const std::int64_t p = position + done;
            float in0 = 1, in1 = 1;
            if (fadeLeft_ > 0) {
                in0 = 1 - static_cast<float>(fadeLeft_) / static_cast<float>(fadeLen_);
                fadeLeft_ = std::max(0, fadeLeft_ - n);
                in1 = 1 - static_cast<float>(fadeLeft_) / static_cast<float>(fadeLen_);
                if (fading_) render(*fading_, fadePos_ + done, done, n, out, t0 * (1 - in0), transport_ * (1 - in1));
            }
            if (current_) render(*current_, p, done, n, out, t0 * in0, transport_ * in1);
        } else {
            fadeLeft_ = 0;
        }
        done += n;
    }
    expected_ = playing || transport_ > 0 ? position + samples : -1;
    fadePos_ += samples;

    for (size_t b = 0; b < out.size(); ++b) {
        float pk = 0;
        for (float* ch : out[b]) {
            if (!ch) continue;
            for (int i = 0; i < samples; ++i) {
                if (b == kMix) ch[i] = softLimit(ch[i] * smooth_[kMix]);
                pk = std::max(pk, std::abs(ch[i]));
            }
        }
        if (pk > peak_[b].load(std::memory_order_relaxed)) peak_[b].store(pk, std::memory_order_relaxed);
    }
    return where;
}

} // namespace asaph
