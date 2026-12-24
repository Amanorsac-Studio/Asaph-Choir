// Score -> phrases -> audio. A phrase is a run of notes in one part bounded by
// rests or breath marks; it is the unit of rendering and caching (brief 5.2).
#pragma once
#include <array>
#include <memory>

#include "ensemble/ensemble.h"
#include "g2p.h"
#include "score.h"
#include "singers.h"
#include "voice.h"

namespace asaph {

inline constexpr int kEngineVersion = 5;                        // bump to invalidate caches
enum Bus { kMix = 0, kSoprano, kAlto, kTenor, kBass, kCongregation, kNumBuses };
inline const char* const kBusNames[kNumBuses] = {"Mix", "Soprano", "Alto", "Tenor", "Bass", "Congregation"};

struct PhraseJob {
    int bus = kSoprano;
    double startSeconds = 0, endSeconds = 0;                    // sung region
    std::vector<SungNote> notes;                                // phrase-relative
    Part settings;                                              // notes left empty
    Crowd crowd;                                                // Congregation only
    double sampleRate = 48000;
    std::shared_ptr<Singers> singers;                           // null: the placeholder singer
    std::uint64_t key = 0;                                      // hash of everything above but the start
    std::uint64_t shape = 0;                                    // same music at the same beats, whatever the tempo
};

struct Plan {
    std::vector<PhraseJob> phrases;                             // in timeline order
    std::map<std::string, int> extraSyllables;                  // part -> words with no note
    double seconds = 0;
    TempoMap tempo;
    double sampleRate = 48000;
};

// `hostTempo`, when given, replaces the project's own tempo.
Plan planScore(const Score&, const Lexicon&, double sampleRate, const TempoMap* hostTempo = nullptr,
               std::shared_ptr<Singers> singers = nullptr);

// Pure and thread-safe. Sample 0 sits kPreroll before startSeconds. Empty when `stop` was raised;
// throws std::runtime_error when the singers cannot run.
inline const std::atomic<bool> kNeverStop{false};
dsp::StereoBuffer renderPhrase(const PhraseJob&, const std::atomic<bool>& stop = kNeverStop);

// Fader, mute, solo and Congregation Blend combined, indexed by Bus.
std::array<float, kNumBuses> busGains(const Score&);

// Stops the mix bus from hard-clipping: transparent below 0.8, limits at 1.
float softLimit(float x);

} // namespace asaph
