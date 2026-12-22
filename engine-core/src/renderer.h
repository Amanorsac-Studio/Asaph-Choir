// Score -> phrases -> audio. A phrase is a run of notes in one part bounded by
// rests or breath marks; it is the unit of rendering and caching (brief 5.2).
#pragma once
#include <array>
#include <memory>

#include "ensemble/ensemble.h"
#include "g2p.h"
#include "score.h"
#include "voice.h"

namespace asaph {

inline constexpr int kEngineVersion = 2;                        // bump to invalidate caches
enum Bus { kMix = 0, kSoprano, kAlto, kTenor, kBass, kCongregation, kNumBuses };
inline const char* const kBusNames[kNumBuses] = {"Mix", "Soprano", "Alto", "Tenor", "Bass", "Congregation"};

struct PhraseJob {
    int bus = kSoprano;
    double startSeconds = 0, endSeconds = 0;                    // sung region
    std::vector<SungNote> notes;                                // phrase-relative
    Part settings;                                              // notes left empty
    Crowd crowd;                                                // Congregation only
    double sampleRate = 48000;
    std::uint64_t key = 0;                                      // hash of everything above but the start
};

struct Plan {
    std::vector<PhraseJob> phrases;                             // in timeline order
    std::map<std::string, int> extraSyllables;                  // part -> words with no note
    double seconds = 0;
};

Plan planScore(const Score&, const Lexicon&, double sampleRate);

// Pure and thread-safe. Sample 0 sits kPreroll before startSeconds.
dsp::StereoBuffer renderPhrase(const PhraseJob&);

// Fader, mute, solo and Congregation Blend combined, indexed by Bus.
std::array<float, kNumBuses> busGains(const Score&);

// Stops the mix bus from hard-clipping: transparent below 0.8, limits at 1.
float softLimit(float x);

} // namespace asaph
