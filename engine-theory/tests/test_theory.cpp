// engine-theory test runner: validates the C++ port against fixtures generated
// from the Python reference (voicelab/export/make_fixtures.py) plus native cases.
#include "../src/asaph_theory.h"
#include "fixtures_generated.h"

#include <cstdio>
#include <string>

static int failures = 0;

#define CHECK(cond, msg)                                            \
    do {                                                            \
        if (!(cond)) {                                              \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, std::string(msg).c_str()); \
            ++failures;                                             \
        }                                                           \
    } while (0)

using namespace asaph::theory;

static void testChordFixtures() {
    for (const auto& f : kChordFixtures) {
        Chord c = parseChord(f.symbol);
        CHECK(c.rootPc == f.root, f.symbol + ": root");
        CHECK(c.tonePcs == f.tones, f.symbol + ": tones");
        CHECK(c.bassPc == f.bass, f.symbol + ": bass");
    }
}

static void testSnapFixtures() {
    for (const auto& f : kSnapFixtures) {
        Key k(f.tonic, parseMode(f.mode));
        CHECK(k.snap(f.in) == f.out,
              f.tonic + " " + f.mode + " snap(" + std::to_string(f.in) + ")");
    }
}

static void testAutoVoiceFixtures() {
    for (const auto& f : kAutoVoiceFixtures) {
        std::vector<NoteEvent> melody;
        for (size_t i = 0; i < f.sop.size(); ++i)
            melody.push_back({f.starts[i], f.durs[i], f.sop[i]});
        const auto mode = f.mode == "gospel" ? VoicingMode::Gospel : VoicingMode::Smooth;
        AutoVoiceResult r = autoVoice(melody, f.chords, mode);
        CHECK(r.alto.size() == f.alto.size(), f.name + ": alto count");
        for (size_t i = 0; i < f.alto.size(); ++i) {
            CHECK(r.alto[i].pitch == f.alto[i],
                  f.name + "/" + f.mode + ": alto[" + std::to_string(i) + "] = "
                  + std::to_string(r.alto[i].pitch) + " want " + std::to_string(f.alto[i]));
            CHECK(r.tenor[i].pitch == f.tenor[i],
                  f.name + "/" + f.mode + ": tenor[" + std::to_string(i) + "] = "
                  + std::to_string(r.tenor[i].pitch) + " want " + std::to_string(f.tenor[i]));
        }
    }
}

static void testErrors() {
    bool threw = false;
    try { parseChord("Hm"); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw, "parseChord rejects garbage");
    threw = false;
    try { autoVoice({{0, 1, 60}}, {}); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw, "autoVoice requires chords");
}

static void testInvariants() {
    std::vector<NoteEvent> melody{{0, 2, 70}, {2, 2, 70}, {4, 2, 72}, {6, 2, 70}};
    std::vector<std::pair<double, std::string>> chords{
        {0, "Bb"}, {2, "Gm7"}, {4, "Eb/G"}, {6, "F7sus4"}};
    for (auto mode : {VoicingMode::Gospel, VoicingMode::Smooth}) {
        auto r = autoVoice(melody, chords, mode);
        for (size_t i = 0; i < melody.size(); ++i) {
            CHECK(r.alto[i].pitch < melody[i].pitch, "alto below soprano");
            CHECK(r.tenor[i].pitch < r.alto[i].pitch, "tenor below alto");
        }
    }
}

int main() {
    testChordFixtures();
    testSnapFixtures();
    testAutoVoiceFixtures();
    testErrors();
    testInvariants();
    if (failures == 0) {
        std::printf("engine-theory: all tests passed\n");
        return 0;
    }
    std::printf("engine-theory: %d failure(s)\n", failures);
    return 1;
}
