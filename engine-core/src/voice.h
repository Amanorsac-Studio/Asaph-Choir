// Placeholder singer: a source-filter formant synthesiser that sings a whole
// phrase with consonants, diphthongs, glides and vibrato. It stands in for the
// neural voices behind the same renderVoice() call; it is NOT the product voice.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace asaph {

struct SungNote {
    double start = 0, duration = 0;      // seconds, phrase-relative
    double pitch = 60;
    double velocity = 0.8;
    bool melisma = false;
    std::vector<std::string> phonemes;
};

struct VoiceSettings {
    double formantScale = 1.0;           // vocal-tract size
    double breathiness = 0.3, vibrato = 0.5, brightness = 0.5;
    double vibratoRate = 5.3;
    double sloppiness = 0.0;             // "civilian singer" macro (brief 8.2)
    std::uint64_t seed = 1;
};

inline constexpr double kPreroll = 0.25; // seconds before the first note
inline constexpr double kRelease = 0.35; // seconds after the last

// Mono; sample 0 is kPreroll before the phrase start. Offline only.
std::vector<float> renderVoice(const std::vector<SungNote>&, const VoiceSettings&, double sampleRate);

} // namespace asaph
