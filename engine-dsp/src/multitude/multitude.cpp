#include "multitude.h"

#include <algorithm>
#include <cmath>

namespace asaph::dsp {

int seedCountFor(int crowdSize) {
    // 8 seeds up to ~250 voices, scaling to 16 at 1000 (§8.1).
    const int seeds = 8 + (std::clamp(crowdSize, 50, 1000) - 50) * 8 / 950;
    return std::clamp(seeds, 8, 16);
}

std::vector<CrowdCloneParams> makeCrowdParams(std::uint64_t seed,
                                              const MultitudeControls& c) {
    const int size = std::clamp(c.crowdSize, 50, 1000);
    const int seeds = seedCountFor(size);
    Rng rng(seed);
    std::vector<CrowdCloneParams> out;
    out.reserve(static_cast<size_t>(size));
    for (int i = 0; i < size; ++i) {
        CrowdCloneParams p;
        p.seedIndex = i % seeds;
        const double slop = std::clamp(c.sloppiness, 0.0, 1.0);
        p.pitchDriftCents = rng.uniform(25.0, 70.0) * (0.4 + 0.6 * slop);
        p.driftRateHz = rng.uniform(0.3, 2.0);
        p.onsetDelayMs = rng.uniform(40.0, 160.0) * (0.5 + 0.5 * slop);
        p.formantShift = rng.uniform(-0.06, 0.06);
        p.distance = std::clamp(c.distance + rng.uniform(-0.25, 0.25), 0.0, 1.0);
        p.pan = rng.uniform(-1.0, 1.0);
        p.muted = rng.uniform(0.0, 1.0) < 0.12 * slop;   // dropped words (§8.2)
        out.push_back(p);
    }
    return out;
}

double distanceCutoffHz(double distance01) {
    // Near: essentially open (14 kHz); far: 2.2 kHz — words melt into vowels.
    const double d = std::clamp(distance01, 0.0, 1.0);
    return 14000.0 * std::pow(2200.0 / 14000.0, d);
}

namespace {

void onePoleLowpass(std::vector<float>& buf, double cutoffHz, double sampleRate) {
    const double a = 1.0 - std::exp(-2.0 * 3.14159265358979 * cutoffHz / sampleRate);
    double state = 0.0;
    for (auto& s : buf) {
        state += a * (s - state);
        s = static_cast<float>(state);
    }
}

} // namespace

StereoBuffer renderCrowd(const std::vector<std::vector<float>>& seeds,
                         const std::vector<CrowdCloneParams>& clones,
                         double sampleRate) {
    StereoBuffer out;
    if (seeds.empty()) return out;
    size_t n = 0;
    for (const auto& s : seeds) n = std::max(n, s.size());
    out.left.assign(n, 0.0f);
    out.right.assign(n, 0.0f);
    if (n == 0 || clones.empty()) return out;

    const double norm = 1.0 / std::sqrt(static_cast<double>(clones.size()));
    std::vector<float> work;
    for (const auto& c : clones) {
        if (c.muted) continue;
        const auto& seed = seeds[static_cast<size_t>(c.seedIndex) % seeds.size()];
        if (seed.empty()) continue;

        // Static half-amplitude detune stands in for the drift walk here; the
        // full time-varying walk runs in the render service where the phrase
        // timeline (drift rate vs. note boundaries) is known.
        work.assign(n, 0.0f);
        const double ratio = std::pow(2.0, (c.pitchDriftCents * 0.5) / 1200.0);
        const size_t m = seed.size();
        for (size_t i = 0; i < m; ++i) {
            const double pos = std::min(static_cast<double>(m - 1), i * ratio);
            const size_t i0 = static_cast<size_t>(pos);
            const size_t i1 = std::min(m - 1, i0 + 1);
            const double frac = pos - static_cast<double>(i0);
            work[i] = static_cast<float>(seed[i0] * (1.0 - frac) + seed[i1] * frac);
        }
        onePoleLowpass(work, distanceCutoffHz(c.distance), sampleRate);

        const auto delay = static_cast<long>(c.onsetDelayMs / 1000.0 * sampleRate);
        const double g = norm * (1.0 - 0.5 * c.distance);
        const double gl = g * std::sqrt((1.0 - c.pan) / 2.0);
        const double gr = g * std::sqrt((1.0 + c.pan) / 2.0);
        for (size_t i = static_cast<size_t>(std::max(0L, delay)); i < n; ++i) {
            const size_t j = i - static_cast<size_t>(delay);
            if (j >= m) break;
            out.left[i] += static_cast<float>(work[j] * gl);
            out.right[i] += static_cast<float>(work[j] * gr);
        }
    }
    return out;
}

} // namespace asaph::dsp
