#include "multitude.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace asaph::dsp {
namespace {
constexpr double kTwoPi = 6.283185307179586;
}

int seedCountFor(int crowdSize) {
    // 8 seeds up to ~250 voices, scaling to 16 at 1000 (§8.1).
    const int seeds = 8 + (std::clamp(crowdSize, 50, 1000) - 50) * 8 / 950;
    return std::clamp(seeds, 8, 16);
}

std::vector<int> seedOctaves(int seedCount) {
    std::vector<int> out(static_cast<size_t>(std::max(0, seedCount)));
    for (size_t i = 0; i < out.size(); ++i) out[i] = i % 4 == 2 ? -1 : i % 8 == 3 ? 1 : 0;
    return out;
}

std::vector<CrowdCloneParams> makeCrowdParams(std::uint64_t seed, const MultitudeControls& c) {
    const int size = std::clamp(c.crowdSize, 50, 1000);
    const auto octaves = seedOctaves(seedCountFor(size));
    std::array<std::vector<int>, 3> layer;                 // down, unison, up
    for (size_t i = 0; i < octaves.size(); ++i)
        layer[static_cast<size_t>(octaves[i] + 1)].push_back(static_cast<int>(i));
    const double slop = std::clamp(c.sloppiness, 0.0, 1.0);
    const double octave = 0.7 * std::clamp(c.octaveMix, 0.0, 1.0);

    Rng rng(seed);
    std::vector<CrowdCloneParams> out;
    out.reserve(static_cast<size_t>(size));
    for (int i = 0; i < size; ++i) {
        CrowdCloneParams p;
        const double pick = rng.uniform(0.0, 1.0);
        const auto& pool = layer[pick < octave * 0.75 ? 0 : pick < octave ? 2 : 1];
        p.seedIndex = pool[static_cast<size_t>(i) % pool.size()];
        p.pitchDriftCents = rng.uniform(25.0, 70.0) * (0.4 + 0.6 * slop);
        p.driftPhase = rng.uniform(0.0, kTwoPi);
        p.driftRateHz = rng.uniform(0.3, 2.0);
        p.onsetDelayMs = rng.uniform(40.0, 160.0) * (0.5 + 0.5 * slop);
        p.formantShift = rng.uniform(-0.06, 0.06);
        p.distance = std::clamp(c.distance + rng.uniform(-0.25, 0.25), 0.0, 1.0);
        p.pan = rng.uniform(-1.0, 1.0);
        p.muted = rng.uniform(0.0, 1.0) < 0.12 * slop;     // dropped words (§8.2)
        out.push_back(p);
    }
    return out;
}

double distanceCutoffHz(double distance01) {
    // Near: essentially open (14 kHz); far: 2.2 kHz - words melt into vowels.
    const double d = std::clamp(distance01, 0.0, 1.0);
    return 14000.0 * std::pow(2200.0 / 14000.0, d);
}

StereoBuffer renderCrowd(const std::vector<std::vector<float>>& seeds,
                         const std::vector<CrowdCloneParams>& clones, double sr) {
    StereoBuffer out;
    size_t n = 0;
    for (const auto& s : seeds) n = std::max(n, s.size());
    out.left.assign(n, 0.0f);
    out.right.assign(n, 0.0f);
    if (n == 0 || clones.empty()) return out;

    // Tract size and distance are applied to groups, not per clone: hundreds of
    // people collapse to three tract sizes and four distances per seed.
    constexpr int kTracts = 3, kDepths = 4;
    std::vector<std::vector<const CrowdCloneParams*>> groups(seeds.size() * kTracts * kDepths);
    for (const auto& c : clones) {
        if (c.muted) continue;
        const int tract = c.formantShift < -0.02 ? 0 : c.formantShift > 0.02 ? 2 : 1;
        const int depth = std::min(kDepths - 1, static_cast<int>(c.distance * kDepths));
        groups[(static_cast<size_t>(c.seedIndex) % seeds.size()) * kTracts * kDepths
               + static_cast<size_t>(tract * kDepths + depth)].push_back(&c);
    }
    const double norm = 1.0 / std::sqrt(static_cast<double>(clones.size()));
    std::vector<float> washed;
    for (size_t s = 0; s < seeds.size(); ++s) {
        if (seeds[s].empty()) continue;
        for (int t = 0; t < kTracts; ++t) {
            std::vector<float> voice;
            for (int d = 0; d < kDepths; ++d) {
                const auto& group = groups[s * kTracts * kDepths + static_cast<size_t>(t * kDepths + d)];
                if (group.empty()) continue;
                if (voice.empty()) voice = shiftFormants(seeds[s], (t - 1) * 0.04, sr);
                const double a = 1 - std::exp(-kTwoPi * distanceCutoffHz((d + 0.5) / kDepths) / sr);
                washed.resize(voice.size());
                double y = 0;
                for (size_t i = 0; i < voice.size(); ++i) {
                    y += a * (voice[i] - y);
                    washed[i] = static_cast<float>(y);
                }
                for (const auto* c : group) {
                    const double g = norm * (1.0 - 0.5 * c->distance);
                    addWandering(washed, {c->pitchDriftCents, c->driftRateHz, c->driftPhase},
                                 c->onsetDelayMs / 1000.0 * sr, g * std::sqrt((1.0 - c->pan) / 2.0),
                                 g * std::sqrt((1.0 + c->pan) / 2.0), out, sr);
                }
            }
        }
    }
    return out;
}

double roomDecaySeconds(double room) { return 0.7 * std::pow(10.0, std::clamp(room, 0.0, 1.0)); } // 0.7-7 s

void applyRoom(StereoBuffer& b, double room, double distance, double sr) {
    if (b.left.empty()) return;
    room = std::clamp(room, 0.0, 1.0);
    distance = std::clamp(distance, 0.0, 1.0);
    const double rt = roomDecaySeconds(room);
    const size_t n = b.left.size() + static_cast<size_t>(std::min(rt * 0.8, 4.5) * sr);
    const size_t dryLen = b.left.size();
    b.left.resize(n, 0.0f);
    b.right.resize(n, 0.0f);

    constexpr size_t L = 8;                                // 8-line feedback delay network
    constexpr double ms[L] = {31.7, 37.9, 41.3, 47.9, 53.3, 59.9, 67.1, 73.7};
    std::array<std::vector<float>, L> line;
    std::array<double, L> gain{}, damp{};
    std::array<size_t, L> at{};
    for (size_t i = 0; i < L; ++i) {
        const double len = ms[i] / 1000.0 * (0.7 + 0.8 * room);
        line[i].assign(static_cast<size_t>(len * sr), 0.0f);
        gain[i] = std::pow(10.0, -3.0 * len / rt);
    }
    const double dampA = 1 - std::exp(-kTwoPi * (6500 - 3000 * room) / sr);
    const double wet = (0.12 + 0.5 * room) * (0.6 + 0.4 * distance) * 0.55, dry = 1 - 0.45 * room * distance;
    const auto pre = static_cast<size_t>((0.008 + 0.045 * distance) * sr);
    constexpr double erMs[6] = {11, 19, 27, 36, 47, 61};
    const std::vector<float> inL = b.left, inR = b.right;
    const auto tap = [&](const std::vector<float>& v, size_t i, size_t d) { return i >= d && i - d < dryLen ? v[i - d] : 0.0f; };
    for (size_t i = 0; i < n; ++i) {
        double erL = 0, erR = 0;
        for (size_t k = 0; k < 6; ++k) {
            const auto d = static_cast<size_t>(erMs[k] * (0.5 + room) / 1000.0 * sr);
            const double g = 0.5 / (1.0 + static_cast<double>(k));
            (k % 2 ? erL : erR) += g * tap(inR, i, d);
            (k % 2 ? erR : erL) += g * tap(inL, i, d + 37);
        }
        std::array<double, L> x{};
        double sum = 0;
        for (size_t k = 0; k < L; ++k) {
            damp[k] += dampA * (line[k][at[k]] - damp[k]);
            x[k] = damp[k] * gain[k];
            sum += x[k];
        }
        const double feedL = tap(inL, i, pre) + erL * 0.5, feedR = tap(inR, i, pre) + erR * 0.5;
        double tailL = 0, tailR = 0;
        for (size_t k = 0; k < L; ++k) {
            (k % 2 ? tailR : tailL) += (k & 2 ? -1 : 1) * x[k];
            line[k][at[k]] = static_cast<float>(x[k] - sum * (2.0 / L) + (k % 2 ? feedR : feedL) * 0.5);
            if (++at[k] == line[k].size()) at[k] = 0;
        }
        const double fade = std::min(1.0, static_cast<double>(n - i) / (0.4 * sr));
        b.left[i] = static_cast<float>((dry * inL[i] + wet * (tailL + erL)) * fade);
        b.right[i] = static_cast<float>((dry * inR[i] + wet * (tailR + erR)) * fade);
    }
}

void applySwell(StereoBuffer& crowd, const std::vector<float>& lead, double swell, double sr) {
    swell = std::clamp(swell, 0.0, 1.0);
    if (swell <= 0 || lead.empty()) return;
    const double fast = 1 - std::exp(-1.0 / (0.05 * sr));
    const double attack = 1 - std::exp(-1.0 / (0.6 * sr)), release = 1 - std::exp(-1.0 / (1.2 * sr));
    std::vector<float> env(crowd.left.size());
    double power = 0, e = 0, peak = 1e-9;
    for (size_t i = 0; i < env.size(); ++i) {
        const double v = i < lead.size() ? lead[i] : 0.0;
        power += fast * (v * v - power);
        const double level = std::sqrt(power);
        e += (level > e ? attack : release) * (level - e);
        env[i] = static_cast<float>(e);
        peak = std::max(peak, e);
    }
    for (size_t i = 0; i < env.size(); ++i) {
        const auto g = static_cast<float>(1.0 - 0.85 * swell * (1.0 - env[i] / peak));
        crowd.left[i] *= g;
        crowd.right[i] *= g;
    }
}

BlendGains blendGains(double blend) {
    blend = std::clamp(blend, 0.0, 1.0);
    return {std::min(1.0, 2 * (1 - blend)), std::min(1.0, 2 * blend)};
}

} // namespace asaph::dsp
