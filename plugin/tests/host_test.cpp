#include <cmath>
#include <cstdio>

#include "PluginProcessor.h"

static int failures = 0;
#define CHECK(c, m) do { if (!(c)) { std::printf("FAIL line %d  %s\n", __LINE__, m); ++failures; } } while (0)

struct Head : juce::AudioPlayHead {
    bool playing = true;
    double ppq = 0, bpm = 76;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo p;
        p.setIsPlaying(playing);
        p.setPpqPosition(ppq);
        p.setBpm(bpm);
        return p;
    }
};

static constexpr double kRate = 48000;
static constexpr int kBlock = 512;

// Plays from `beat` for `seconds`, as an offline bounce, returning all 12 channels.
static juce::AudioBuffer<float> bounce(AsaphProcessor& p, Head& head, double beat, double seconds) {
    const int blocks = static_cast<int>(seconds * kRate / kBlock);
    juce::AudioBuffer<float> out(p.getTotalNumOutputChannels(), blocks * kBlock), b(out.getNumChannels(), kBlock);
    juce::MidiBuffer midi;
    for (int i = 0; i < blocks; ++i) {
        head.ppq = beat + i * kBlock / kRate * head.bpm / 60;
        p.processBlock(b, midi);
        for (int c = 0; c < out.getNumChannels(); ++c) out.copyFrom(c, i * kBlock, b, c, 0, kBlock);
    }
    return out;
}

int main() {
    juce::ScopedJuceInitialiser_GUI gui;
    const auto demo = juce::File(ASAPH_DEMO).loadFileAsString().toStdString();
    AsaphProcessor p;
    p.enableAllBuses();
    CHECK(p.getTotalNumOutputChannels() == 12, "six stereo outputs");
    Head head;
    p.setPlayHead(&head);
    p.setNonRealtime(true);
    p.prepareToPlay(kRate, kBlock);
    CHECK(p.setProject(demo).empty(), "loads the demo");

    const auto a = bounce(p, head, 0, 8);
    CHECK(a.getMagnitude(0, a.getNumSamples()) > 0.05f, "bounce contains singing from the first pass");
    CHECK(a.getMagnitude(0, 0, static_cast<int>(1.2 * kRate)) < 1e-3f, "silent before the first note");
    CHECK(a.getMagnitude(0, static_cast<int>(2 * 60 / 76.0 * kRate), 24000) > 0.01f, "first note starts on beat 3");
    double worst = 0;
    for (int i = 0; i < a.getNumSamples(); ++i) {
        float stems = 0;
        for (int b = 1; b < 6; ++b) stems += a.getSample(b * 2, i);
        if (std::abs(stems) < 0.7f) worst = std::max(worst, static_cast<double>(std::abs(stems - a.getSample(0, i))));
    }
    CHECK(worst < 1e-4, "separate outputs add up to the mix");

    const auto late = bounce(p, head, 6, 2);                   // the DAW jumps to beat 6
    double diff = 0;
    const int from = static_cast<int>(6 * 60 / 76.0 * kRate);
    for (int i = 4800; i < late.getNumSamples(); ++i) diff = std::max(diff, static_cast<double>(std::abs(late.getSample(0, i) - a.getSample(0, from + i))));
    CHECK(diff < 1e-3, "jumping lands on the same audio");

    juce::MemoryBlock session;
    p.getStateInformation(session);
    AsaphProcessor q;
    q.enableAllBuses();
    q.setPlayHead(&head);
    q.setNonRealtime(true);
    q.setStateInformation(session.getData(), static_cast<int>(session.getSize()));
    q.prepareToPlay(kRate, kBlock);
    const auto again = bounce(q, head, 0, 8);
    diff = 0;
    for (int i = 0; i < a.getNumSamples(); ++i) diff = std::max(diff, static_cast<double>(std::abs(again.getSample(0, i) - a.getSample(0, i))));
    CHECK(diff < 1e-6, "a reopened session sounds identical");

    const auto before = q.project();
    for (const char* junk : {"", "x", "{\"version\":1}{", "{\"version\":1,\"key\":{\"tonic\":\"<b>\"}}"})
        q.setStateInformation(junk, static_cast<int>(std::strlen(junk)));
    CHECK(q.project() == before, "a damaged session is ignored");

    head.playing = false;
    juce::AudioBuffer<float> b(12, kBlock);
    juce::MidiBuffer midi;
    for (int i = 0; i < 20; ++i) p.processBlock(b, midi);
    CHECK(b.getMagnitude(0, kBlock) == 0, "stops with the DAW");
    p.play(3.0);
    for (int i = 0; i < 40; ++i) p.processBlock(b, midi);
    CHECK(b.getMagnitude(0, kBlock) > 0 && p.transport().playing && !p.transport().host, "its own Play button works");

    std::printf(failures ? "host: %d failure(s)\n" : "host: all tests passed\n", failures);
    return failures ? 1 : 0;
}
