// Ensemble engine (PROJECT_BRIEF.md §5.5): section sound via per-clone DSP
// transforms of a small number of neural renders. Pure C++20, no JUCE.
// All processing here is offline/background — never on the audio thread.
#pragma once

#include <cstdint>
#include <vector>

namespace asaph::dsp {

// Deterministic RNG (splitmix64 -> xorshift) so golden-render tests are stable
// across platforms and standard libraries.
class Rng {
public:
    explicit Rng(std::uint64_t seed);
    double uniform(double lo, double hi);   // [lo, hi)
private:
    std::uint64_t state_;
    std::uint64_t next();
};

struct CloneParams {
    double detuneCents = 0.0;      // ±5–18 cents walk center (§5.5)
    double onsetMs = 0.0;          // ±10–40 ms scatter
    double formantShift = 0.0;     // ±3%
    double vibratoRateJitter = 0.0;
    double pan = 0.0;              // -1..+1 seat position
    double gainDb = 0.0;
};

// Deterministic per-clone draws for a section of `count` virtual singers.
std::vector<CloneParams> makeCloneParams(std::uint64_t partSeed, int count);

struct StereoBuffer {
    std::vector<float> left;
    std::vector<float> right;
};

// Stack a rendered mono part into a stereo section image. Offline only.
StereoBuffer stackSection(const std::vector<float>& mono,
                          const std::vector<CloneParams>& clones,
                          double sampleRate);

} // namespace asaph::dsp
