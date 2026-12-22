// Project model (the .asaph JSON). Everything arriving here is untrusted: a DAW
// session, a file, or the editor. fromJson() bounds every field or throws.
#pragma once
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include "asaph_theory.h"

namespace asaph {

struct Note {
    std::string id;
    double start = 0, duration = 1;      // beats
    int pitch = 60;
    double velocity = 0.8;               // 0..1
    bool melisma = false, breath = false;
    std::vector<std::string> phonemes;   // manual override; empty = from lyrics
};

struct Part {
    std::vector<Note> notes;             // sorted, non-overlapping
    std::string lyric;
    int sectionSize = 4;                 // 1..16
    double breathiness = 0.3, vibrato = 0.5, brightness = 0.5, spread = 0.7;
};

struct Crowd {
    bool on = false;
    int size = 200;                      // 50..1000
    double distance = 0.4, room = 0.6, sloppiness = 0.5, octaveMix = 0.4, swell = 0.5, blend = 0.4;
};

struct Strip { double level = 0.8; bool mute = false, solo = false; };

struct Score {
    std::string title;
    double tempo = 72;
    std::string tonic = "C", mode = "major", language = "en";
    std::vector<std::pair<double, std::string>> chords;
    std::map<std::string, Part> parts;   // S A T B
    Crowd crowd;
    std::map<std::string, Strip> mixer;  // S A T B, C = congregation, M = master
};

inline constexpr size_t kMaxJsonBytes = 8 * 1024 * 1024;
inline const char* const kPartNames[] = {"S", "A", "T", "B"};

Score scoreFromJson(const nlohmann::json&);              // throws std::invalid_argument
nlohmann::json parseJson(const std::string& text);       // size-capped; throws

} // namespace asaph
