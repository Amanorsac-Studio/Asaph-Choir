// engine-theory — pure C++20 port of the asaphlab Python reference
// (PROJECT_BRIEF.md §5.4). Zero dependencies on audio code. Behavior is
// validated against fixtures generated from Python (tests/fixtures_generated.h).
#pragma once

#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace asaph::theory {

// ---- pitch ----------------------------------------------------------------
int parsePitchClass(const std::string& name);   // "Bb" -> 10; throws std::invalid_argument

// ---- key / scale ----------------------------------------------------------
enum class Mode { Major, Minor, Dorian, Mixolydian };
Mode parseMode(const std::string& name);

class Key {
public:
    Key(const std::string& tonic, Mode mode);
    bool contains(int midi) const;
    int snap(int midi) const;                    // nearest scale note, ties downward
    int tonicPc() const { return tonicPc_; }
private:
    int tonicPc_;
    std::set<int> scalePcs_;
};

// ---- chords ---------------------------------------------------------------
struct Chord {
    std::string symbol;
    int rootPc = 0;
    std::vector<int> tonePcs;                    // ordered: root, 3rd, 5th, [ext]
    int bassPc = 0;
    bool hasTone(int pc) const;
};
Chord parseChord(const std::string& symbol);     // throws std::invalid_argument

// ---- Auto-Voice -----------------------------------------------------------
struct NoteEvent {
    double start = 0.0;                          // beats
    double duration = 0.0;
    int pitch = 0;                               // MIDI
};

struct VoicedNote {
    double start = 0.0;
    double duration = 0.0;
    int pitch = 0;
    std::vector<std::string> warnings;
};

struct PartRange { int low = 0; int high = 127; };
using RangeMap = std::map<std::string, PartRange>;
const RangeMap& defaultRanges();                 // S/A/T/B per §2.1

enum class VoicingMode { Gospel, Smooth };

struct AutoVoiceResult {
    std::vector<VoicedNote> alto;
    std::vector<VoicedNote> tenor;
};

AutoVoiceResult autoVoice(const std::vector<NoteEvent>& melody,
                          const std::vector<std::pair<double, std::string>>& chords,
                          VoicingMode mode = VoicingMode::Gospel,
                          const RangeMap& ranges = defaultRanges());

} // namespace asaph::theory
