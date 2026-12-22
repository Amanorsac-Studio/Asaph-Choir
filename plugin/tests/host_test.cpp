#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "PluginProcessor.h"

static int failures = 0;
#define CHECK(c, m) do { if (!(c)) { std::printf("FAIL line %d  %s\n", __LINE__, juce::String(m).toRawUTF8()); ++failures; } } while (0)

struct Head : juce::AudioPlayHead {
    bool playing = true;
    double ppq = 0, bpm = 76;
    asaph::TempoMap track{76};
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
        head.ppq = head.track.beats(head.track.seconds(beat) + i * kBlock / kRate);
        head.bpm = head.track.bpm(head.ppq);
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

    // --- the DAW's tempo track moves ---------------------------------------
    const auto furthest = [](const juce::AudioBuffer<float>& x, const juce::AudioBuffer<float>& y, int a0, int a1) {
        double d = 0;
        for (int i = a0; i < a1; ++i) d = std::max(d, static_cast<double>(std::abs(x.getSample(0, i) - y.getSample(0, i))));
        return d;
    };
    const auto quietest = [](const juce::AudioBuffer<float>& x, int a0, int a1) {
        float q = 1;
        for (int i = a0; i + 9600 <= a1; i += 4800) q = std::min(q, x.getMagnitude(0, i, 9600));
        return q;
    };
    for (const bool slide : {false, true}) {
        const juce::String kind = slide ? "slide: " : "step: ";
        head.track = slide ? asaph::TempoMap({{0, 76}, {8, 76}, {14, 56, true}}) : asaph::TempoMap({{0, 76}, {10, 104}, {20, 60}});
        AsaphProcessor t;
        t.enableAllBuses();
        t.setPlayHead(&head);
        t.setNonRealtime(true);
        t.prepareToPlay(kRate, kBlock);
        CHECK(t.setProject(demo).empty(), "loads");
        const auto first = bounce(t, head, 0, 20);
        const int plans = t.tempoRevision;
        const auto second = bounce(t, head, 0, 20);
        CHECK(t.tempoRevision <= plans + (slide ? 2 : 0), kind + "learned in one pass");
        const int sung = static_cast<int>(head.track.seconds(2.2) * kRate), n = first.getNumSamples();
        CHECK(quietest(first, sung, sung + 4 * 48000) > 0.002f, kind + "keeps singing on the first pass");

        // The truth: the same tempo track written into the song itself, no DAW.
        auto j = asaph::parseJson(demo);
        j["tempo_changes"] = asaph::temposToJson({head.track.points().begin() + 1, head.track.points().end()});
        asaph::Player player;
        asaph::RenderService service(player);
        asaph::Lexicon const& lex = t.lexicon();
        const auto score = asaph::scoreFromJson(j);
        service.setPlan(asaph::planScore(score, lex, kRate));
        service.waitIdle(120000);
        asaph::Plan plan;
        const auto audio = service.audio(plan);
        double late = 0;
        for (const auto& ph : t.service().phrases())
            for (const auto& q2 : plan.phrases)
                if (q2.bus == ph.bus && std::abs(q2.startSeconds - ph.start) < 0.2)
                    late = std::max({late, std::abs(q2.startSeconds - ph.start), std::abs(q2.endSeconds - ph.end)});
        CHECK(late < 0.012, kind + "phrases start and end on the DAW's beats, off by " + juce::String(late));
        if (!slide) CHECK(furthest(first, second, static_cast<int>((head.track.seconds(10) + 0.5) * kRate), static_cast<int>(head.track.seconds(20) * kRate)) < 0.9, "sane levels");

        juce::MemoryBlock saved;
        t.getStateInformation(saved);
        AsaphProcessor u;
        u.enableAllBuses();
        u.setPlayHead(&head);
        u.setNonRealtime(true);
        u.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
        u.prepareToPlay(kRate, kBlock);
        CHECK(!juce::String(u.project()).contains("host_tempo"), kind + "the editor never sees the learned track");
        const auto reopened = bounce(u, head, 0, 20), third = bounce(t, head, 0, 20);
        // Time offset between the two, second by second, by best correlation.
        int offset = 0;
        for (int at = static_cast<int>(sung); at + 48000 + 400 < n; at += 48000) {
            const float *x = reopened.getReadPointer(0, at), *y = third.getReadPointer(0, at);
            double best = 0;
            int lag = 0;
            for (int d = -380; d <= 380; ++d) {
                double c = 0;
                for (int i = 0; i < 24000; i += 3) c += static_cast<double>(x[i]) * y[i + d];
                if (c > best) { best = c; lag = d; }
            }
            offset = std::max(offset, std::abs(lag));
        }
        std::printf("%sreopened bounce is within %d samples\n", kind.toRawUTF8(), offset);
        CHECK(offset <= (slide ? 144 : 1), kind + "a reopened song is right the first time");
    }
    {
        const char* bad = "{\"version\":1,\"host_tempo\":[{\"start\":0,\"bpm\":\"x\"}]}";
        q.setStateInformation(bad, static_cast<int>(std::strlen(bad)));
        CHECK(q.project() == before, "a damaged tempo track is ignored");
    }
    {
        // Live, on its own thread, hearing the tempo change for the first time.
        head.track = asaph::TempoMap({{0, 76}, {7, 110}});
        AsaphProcessor t;
        t.enableAllBuses();
        t.setPlayHead(&head);
        t.prepareToPlay(kRate, kBlock);
        CHECK(t.setProject(demo).empty() && t.service().waitIdle(120000), "loads");
        juce::AudioBuffer<float> heard(1, static_cast<int>(8 * kRate) / kBlock * kBlock);
        double slowest = 0;
        std::thread audio([&] {
            juce::AudioBuffer<float> x(12, kBlock);
            juce::MidiBuffer none;
            auto due = std::chrono::steady_clock::now();
            for (int i = 0; i < heard.getNumSamples() / kBlock; ++i) {
                head.ppq = head.track.beats(i * kBlock / kRate);
                head.bpm = head.track.bpm(head.ppq);
                const auto t0 = std::chrono::steady_clock::now();
                t.processBlock(x, none);
                slowest = std::max(slowest, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
                heard.copyFrom(0, i * kBlock, x, 0, 0, kBlock);
                std::this_thread::sleep_until(due += std::chrono::microseconds(static_cast<int>(1e6 * kBlock / kRate)));
            }
            juce::MessageManager::getInstance()->stopDispatchLoop();
        });
        juce::MessageManager::getInstance()->runDispatchLoop();
        audio.join();
        const auto map = asaph::TempoMap(t.hostTempos());
        CHECK(map.points().size() == 2 && std::abs(map.points()[1].beat - 7) < 1e-3 && map.points()[1].bpm == 110, "learns while playing live");
        CHECK(quietest(heard, static_cast<int>(head.track.seconds(2.2) * kRate), heard.getNumSamples()) > 0.002f, "live singing has no hole at the change");
        std::printf("live: slowest block %.2f ms of %.2f\n", slowest * 1000, 1000 * kBlock / kRate);
    }
    head.track = asaph::TempoMap(76);

    head.playing = false;
    juce::AudioBuffer<float> b(12, kBlock);
    juce::MidiBuffer midi;
    for (int i = 0; i < 20; ++i) p.processBlock(b, midi);
    CHECK(b.getMagnitude(0, kBlock) == 0, "stops with the DAW");
    p.play(4.0);
    for (int i = 0; i < 40; ++i) p.processBlock(b, midi);
    CHECK(b.getMagnitude(0, kBlock) > 0 && p.transport().playing && !p.transport().host, "its own Play button works");

    std::printf(failures ? "host: %d failure(s)\n" : "host: all tests passed\n", failures);
    return failures ? 1 : 0;
}
