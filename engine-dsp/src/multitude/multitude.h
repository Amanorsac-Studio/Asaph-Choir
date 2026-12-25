// MULTITUDE — Congregation Mode crowd engine (PROJECT_BRIEF.md §8).
// Architecture: few neural seed renders × many cheap DSP clones.
// This module owns clone parameterization and the clone-stage DSP; the seed
// renders come from the render service like any phrase.
#pragma once

#include <cstdint>
#include <vector>

#include "../ensemble/ensemble.h"

namespace asaph::dsp {

struct MultitudeControls {                 // §8.5 panel, normalized 0..1 except size
    int crowdSize = 200;                   // 50–1000 virtual voices
    double distance = 0.5;
    double room = 0.5;
    double sloppiness = 0.5;
    double octaveMix = 0.3;                // share of clones on octave layers
    double swell = 0.5;
    double blend = 0.5;
};

struct CrowdCloneParams {
    int seedIndex = 0;                     // which neural seed render to transform
    double pitchDriftCents = 0.0;          // 25-70 cents wander around the true pitch (§8.1)
    double driftPhase = 0.0;
    double driftRateHz = 0.0;              // 0.3–2 Hz wander
    double onsetDelayMs = 0.0;             // 40–160 ms
    double formantShift = 0.0;             // ±6%
    double distance = 0.0;                 // 0..1 per-clone draw -> lowpass + ER send
    double pan = 0.0;                      // ±1 across full width
    bool muted = false;                    // dropped-word behavior at high sloppiness
};

// Number of neural seeds for a crowd size (8–16, §8.1).
int seedCountFor(int crowdSize);

// Octave of each seed: 0 = as written, -1 = men an octave down, +1 = octave up.
std::vector<int> seedOctaves(int seedCount);

// Deterministic clone draws. clones.size() == crowdSize; seedIndex < seedCount.
// octaveMix sets how many clones sing the octave layers (0 = all in unison).
std::vector<CrowdCloneParams> makeCrowdParams(std::uint64_t seed,
                                              const MultitudeControls& controls);

// Clone-stage DSP: transform seed renders into the dry crowd bed (offline).
StereoBuffer renderCrowd(const std::vector<std::vector<float>>& seeds,
                         const std::vector<CrowdCloneParams>& clones,
                         double sampleRate);

// Venue: early reflections + long tail (§8.4). Extends the buffer by the tail.
double roomDecaySeconds(double room);
void applyRoom(StereoBuffer& crowd, double room, double distance, double sampleRate);

// Crowd level follows the lead's phrase energy with a slow attack (§8.4).
void applySwell(StereoBuffer& crowd, const std::vector<float>& lead, double swell, double sampleRate);

// Crowd vs. choir: 0 = choir only, 0.5 = both full, 1 = crowd only.
struct BlendGains { double choir, crowd; };
BlendGains blendGains(double blend);

// One-pole lowpass cutoff for a distance draw (consonant wash, §8.3).
double distanceCutoffHz(double distance01);

} // namespace asaph::dsp
