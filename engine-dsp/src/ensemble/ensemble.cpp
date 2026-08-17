#include "ensemble.h"

#include <algorithm>
#include <cmath>

namespace asaph::dsp {

Rng::Rng(std::uint64_t seed) : state_(seed) {
    // splitmix64 scramble so nearby seeds diverge immediately
    state_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    state_ = z ^ (z >> 31);
    if (state_ == 0) state_ = 0x1234567890ABCDEFULL;
}

std::uint64_t Rng::next() {
    std::uint64_t x = state_;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return state_ = x;
}

double Rng::uniform(double lo, double hi) {
    const double u = static_cast<double>(next() >> 11) / 9007199254740992.0; // 2^53
    return lo + u * (hi - lo);
}

std::vector<CloneParams> makeCloneParams(std::uint64_t partSeed, int count) {
    std::vector<CloneParams> out;
    out.reserve(static_cast<size_t>(std::max(0, count)));
    Rng rng(partSeed);
    for (int i = 0; i < count; ++i) {
        CloneParams p;
        p.detuneCents = rng.uniform(-18.0, 18.0);
        p.onsetMs = rng.uniform(-40.0, 40.0);
        p.formantShift = rng.uniform(-0.03, 0.03);
        p.vibratoRateJitter = rng.uniform(-0.6, 0.6);
        p.pan = -1.0 + 2.0 * (i + 0.5) / count;    // seats spread across the width
        p.gainDb = rng.uniform(-1.5, 0.0);
        out.push_back(p);
    }
    return out;
}

namespace {

// Linear-interp resample by a fixed ratio: micro pitch shift for small cents.
void resampleInto(const std::vector<float>& in, double ratio, std::vector<float>& out) {
    const size_t n = in.size();
    out.assign(n, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        const double pos = std::min(static_cast<double>(n - 1), i * ratio);
        const size_t i0 = static_cast<size_t>(pos);
        const size_t i1 = std::min(n - 1, i0 + 1);
        const double frac = pos - static_cast<double>(i0);
        out[i] = static_cast<float>(in[i0] * (1.0 - frac) + in[i1] * frac);
    }
}

} // namespace

StereoBuffer stackSection(const std::vector<float>& mono,
                          const std::vector<CloneParams>& clones,
                          double sampleRate) {
    const size_t n = mono.size();
    StereoBuffer out;
    out.left.assign(n, 0.0f);
    out.right.assign(n, 0.0f);
    if (clones.empty() || n == 0) return out;

    const double norm = 1.0 / std::sqrt(static_cast<double>(clones.size()));
    std::vector<float> shifted;
    for (const auto& c : clones) {
        resampleInto(mono, std::pow(2.0, c.detuneCents / 1200.0), shifted);
        const auto delay = static_cast<long>(c.onsetMs / 1000.0 * sampleRate);
        const double g = std::pow(10.0, c.gainDb / 20.0) * norm;
        const double gl = g * std::sqrt((1.0 - c.pan) / 2.0);
        const double gr = g * std::sqrt((1.0 + c.pan) / 2.0);
        for (size_t i = 0; i < n; ++i) {
            const long j = static_cast<long>(i) - delay;
            if (j < 0 || j >= static_cast<long>(n)) continue;
            out.left[i] += static_cast<float>(shifted[static_cast<size_t>(j)] * gl);
            out.right[i] += static_cast<float>(shifted[static_cast<size_t>(j)] * gr);
        }
    }
    return out;
}

} // namespace asaph::dsp
