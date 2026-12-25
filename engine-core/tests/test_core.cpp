// engine-core tests: lyrics parity with Python, untrusted input, phrase
// planning and caching, sung pitch, and the audio-thread rules.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <new>

#include "commands.h"
#include "g2p_fixtures_generated.h"
#include "wav.h"

// ---- allocation guard: counts heap use on the thread that arms it ----------
static thread_local bool armed = false;
static std::atomic<int> heapCalls{0};
void* operator new(std::size_t n) {
    if (armed) ++heapCalls;
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { if (armed) ++heapCalls; std::free(p); }
void operator delete(void* p, std::size_t) noexcept { if (armed) ++heapCalls; std::free(p); }

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf("FAIL line %d  %s\n", __LINE__, std::string(msg).c_str()); ++failures; } } while (0)

using namespace asaph;
using nlohmann::json;

static std::string joined(const Syllable& s) { std::string o; for (auto& p : s) o += (o.empty() ? "" : " ") + p; return o; }

static json song(json notes, const std::string& lyric = "", bool crowd = false) {
    return {{"version", 1}, {"tempo_bpm", 120}, {"key", {{"tonic", "G"}, {"mode", "major"}}},
            {"chords", json::array({{{"start", 0}, {"symbol", "G"}}})},
            {"parts", {{"S", {{"notes", std::move(notes)}, {"lyric_line", lyric}, {"section_size", 1}}}}},
            {"crowd", {{"on", crowd}, {"size", 50}}}};
}
static json note(double start, double dur, int pitch) { return {{"start", start}, {"duration", dur}, {"pitch", pitch}}; }

static void lyrics(const Lexicon& lex) {
    for (const auto& f : kWordFixtures) {
        std::string got;
        for (const auto& s : lex.word(f.word, f.language)) got += (got.empty() ? "" : "|") + joined(s);
        CHECK(got == f.syllables, std::string(f.word) + " -> " + got + " want " + f.syllables);
    }
    for (const auto& f : kLyricFixtures) {
        const auto d = distribute(lex, f.lyric, f.held, f.language);
        CHECK(d.extraSyllables == 0, f.lyric);
        for (size_t i = 0; i < f.held.size(); ++i)
            CHECK(joined(d.notes[i].phonemes) == f.phonemes[i] && d.notes[i].melisma == f.melisma[i],
                  std::string(f.lyric) + " note " + std::to_string(i) + ": " + joined(d.notes[i].phonemes));
    }
    CHECK(distribute(lex, "hallelujah", {false, false}, "en").extraSyllables == 2, "extra syllables are counted");
}

static void untrustedInput() {
    const auto rejected = [](const std::string& text) {
        try { scoreFromJson(parseJson(text)); return false; } catch (const std::exception&) { return true; }
    };
    CHECK(rejected("not json") && rejected("[]") && rejected("{}") && rejected("{\"version\":\"1\"}"), "junk");
    CHECK(rejected(std::string(100000, '[')), "deep nesting");
    CHECK(rejected(std::string(kMaxJsonBytes + 1, ' ')), "oversized");
    auto j = song(json::array({note(0, 1, 60)}));
    for (const auto& [path, v] : std::vector<std::pair<std::string, json>>{
             {"/parts/S/notes/0/duration", 0}, {"/parts/S/notes/0/pitch", "x"}, {"/parts/S/notes/0/phonemes", json::array({"QQ"})},
             {"/parts/S/notes", "x"}, {"/parts/S/lyric_line", std::string(50000, 'a')}, {"/chords/0/symbol", "Hx"},
             {"/key/mode", "zz"}, {"/language", "xx"}}) {
        auto b = j;
        b[json::json_pointer(path)] = v;
        CHECK(rejected(b.dump()), "accepted bad " + path);
    }
    CHECK(rejected(song(json::array({note(0, 2, 60), note(1, 1, 60)})).dump()), "overlap");
    auto wild = j;
    wild["tempo_bpm"] = 1e9;
    wild["parts"]["S"]["notes"][0]["pitch"] = 9999;
    const auto s = scoreFromJson(wild);
    CHECK(s.tempo == 240 && s.parts.at("S").notes[0].pitch == 96, "out-of-range numbers are clamped");
}

static void planning(const Lexicon& lex) {
    const auto plan = [&](const json& j) { return planScore(scoreFromJson(j), lex, 48000); };
    const auto one = plan(song(json::array({note(0, 1, 67), note(1, 1, 69), note(4, 1, 67)})));
    CHECK(one.phrases.size() == 2, "a rest splits phrases");
    CHECK(std::abs(one.phrases[1].startSeconds - 2.0) < 1e-9, "beats become seconds");
    const auto moved = plan(song(json::array({note(8, 1, 67), note(9, 1, 69), note(12, 1, 67)})));
    CHECK(moved.phrases[0].key == one.phrases[0].key, "moving a phrase reuses its audio");
    const auto edited = plan(song(json::array({note(0, 1, 67), note(1, 1, 71), note(4, 1, 67)})));
    CHECK(edited.phrases[0].key != one.phrases[0].key && edited.phrases[1].key == one.phrases[1].key, "an edit touches one phrase");
    const auto words = plan(song(json::array({note(0, 1, 67), note(1, 1, 69), note(4, 1, 67)}), "how sweet sound"));
    CHECK(words.phrases[0].key != one.phrases[0].key, "lyrics change the key");
    auto b = song(json::array({note(0, 1, 67), note(1, 1, 69)}));
    b["parts"]["S"]["notes"][0]["breath"] = true;
    CHECK(plan(b).phrases.size() == 2, "a breath splits phrases");
    CHECK(plan(song(json::array({note(0, 1, 67)}), "", true)).phrases.size() == 2, "congregation adds a layer");
    json lots = json::array();
    for (int i = 0; i < 80; ++i) lots.push_back(note(i, 1, 60));
    for (const auto& p : plan(song(lots)).phrases) CHECK(p.endSeconds - p.startSeconds <= 10.01, "long runs are split every 20 beats");
    auto fast = song(lots);
    fast["tempo_changes"] = json::array({{{"start", 7}, {"bpm", 200}}});
    const auto x = plan(song(lots)), y = plan(fast);
    CHECK(x.phrases.size() == y.phrases.size() && x.phrases[2].shape == y.phrases[2].shape, "a new tempo never regroups the notes");
}

static void singing(const Lexicon& lex) {
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        const auto p = planScore(scoreFromJson(song(json::array({note(0, 4, 69)}), "ah")), lex, sr);
        const auto a = renderPhrase(p.phrases[0]), again = renderPhrase(p.phrases[0]);
        CHECK(a.left == again.left, "renders are repeatable");
        // Strongest correlation lag over a steady second gives the sung pitch.
        const auto from = static_cast<size_t>((kPreroll + 0.7) * sr), len = static_cast<size_t>(sr * 0.5);
        double best = 0;
        size_t bestLag = 1;
        for (auto lag = static_cast<size_t>(sr / 520); lag < static_cast<size_t>(sr / 380); ++lag) {
            double c = 0;
            for (size_t i = 0; i < len; i += 2) c += static_cast<double>(a.left[from + i]) * a.left[from + i + lag];
            if (c > best) { best = c; bestLag = lag; }
        }
        const double cents = 1200 * std::log2(sr / static_cast<double>(bestLag) / 440);
        CHECK(std::abs(cents) < 25, "A4 is " + std::to_string(cents) + " cents off at " + std::to_string(sr));
        float peak = 0;
        for (float v : a.left) { CHECK(std::isfinite(v), "finite"); peak = std::max(peak, std::abs(v)); }
        CHECK(peak > 0.05f && peak < 1.2f, "sensible level " + std::to_string(peak));
    }
}

// A DAW playing `truth` from beat a to b. Returns how often the choir was re-planned.
static int listen(TempoFollower& f, const TempoMap& truth, double a, double b, double block, double* worst = nullptr) {
    int plans = 0;
    for (double t = truth.seconds(a); t < truth.seconds(b); t += block) {
        const double beat = truth.beats(t);
        if (f.observe(beat, truth.bpm(beat), block, true)) { f.planned(); ++plans; }
    }
    if (worst) {                                                // error in the length of any half-beat heard
        *worst = 0;
        for (double x = a + 0.5; x < b - 0.5; x += 0.5)
            *worst = std::max(*worst, std::abs((f.map().seconds(x) - f.map().seconds(a)) - (truth.seconds(x) - truth.seconds(a))));
    }
    return plans;
}

static void tempo(const Lexicon& lex) {
    const TempoMap m({{0, 120}, {4, 60}, {8, 120, true}});       // same numbers in ui/src/model and voicelab
    for (auto [beat, sec] : {std::pair{-2.0, -1.0}, {4.0, 2.0}, {5.0, 2.892574}, {8.0, 4.772589}, {10.0, 5.772589}})
        CHECK(std::abs(m.seconds(beat) - sec) < 1e-6 && std::abs(m.beats(sec) - beat) < 1e-5, "beat " + std::to_string(beat));

    for (double block : {64 / 48000.0, 512 / 48000.0, 2048 / 44100.0, 8192 / 48000.0}) {
        const auto at = " with blocks of " + std::to_string(block);
        const TempoMap steps({{0, 76}, {32, 92}, {64, 70}});
        double off = 0;
        TempoFollower f;
        CHECK(!f.known(), "knows nothing yet");
        CHECK(listen(f, steps, 0, 96, block, &off) <= 6 && off < 0.002, "learns steps, off by " + std::to_string(off) + at);
        CHECK(f.map().points().size() == 3, "three tempos, got " + std::to_string(f.map().points().size()) + at);
        CHECK(listen(f, steps, 0, 96, block * 0.77) == 0, "second pass changes nothing" + at);
        CHECK(listen(f, steps, 40, 48, block) + listen(f, steps, 40, 48, block) + listen(f, steps, 10, 90, block) == 0, "loops and jumps change nothing" + at);
        listen(f, TempoMap({{0, 76}, {32, 100}, {64, 70}}), 30, 40, block);
        CHECK(std::abs(f.map().bpm(63) - 100) < 1e-6 && f.map().bpm(65) == 70 && f.map().bpm(10) == 76, "an edited tempo keeps the rest" + at);
        const TempoMap moved({{0, 76}, {40, 92}, {64, 70}});
        listen(f, moved, 0, 96, block);
        CHECK(listen(f, moved, 0, 96, block, &off) == 0 && off < 0.02, "follows a moved change, off by " + std::to_string(off) + at);
    }
    for (double block : {128 / 48000.0, 1024 / 48000.0}) {       // a slide changes the tempo in every block
        const TempoMap slide({{0, 90}, {16, 90}, {24, 60, true}, {40, 60}});
        TempoFollower f;
        double off = 0;
        const int plans = listen(f, slide, 0, 40, block, &off);
        CHECK(plans < 40 && off < 0.012, "learns a slide, plans " + std::to_string(plans) + ", off by " + std::to_string(off));
        const int again = listen(f, slide, 0, 40, block * 0.9, &off);
        CHECK(again <= 2 && off < 0.012, "slide settles, plans " + std::to_string(again) + ", off by " + std::to_string(off));
    }
    {
        TempoFollower f;
        f.observe(12, 90, 0.01, false);
        f.planned();
        CHECK(f.observe(12, 95, 0.01, false) && f.map() == TempoMap(95), "a new song tempo is taken while stopped");
        for (double bad : {0.0, -5.0, 1e9, std::nan("")}) CHECK(!f.observe(0, bad, 0.01, true) && f.map() == TempoMap(95), "nonsense tempo ignored");
        CHECK(!f.observe(std::nan(""), 95, 0.01, true), "nonsense position ignored");
    }

    auto j = song(json::array({note(0, 2, 67), note(2, 4, 69), note(8, 1, 67)}), "how sweet sound");
    const auto plain = planScore(scoreFromJson(j), lex, 48000);
    j["tempo_changes"] = json::array({{{"start", 4}, {"bpm", 60}}});
    const auto slow = planScore(scoreFromJson(j), lex, 48000);
    CHECK(std::abs(slow.phrases[0].notes[1].duration - 3) < 1e-9, "a held note stretches across the change");
    CHECK(std::abs(slow.phrases[1].startSeconds - 6) < 1e-9, "later phrases move");
    CHECK(slow.phrases[0].key != plain.phrases[0].key && slow.phrases[0].shape == plain.phrases[0].shape, "same music, new take");
    CHECK(slow.phrases[0].shape != slow.phrases[1].shape, "different music");
    for (const json& bad : {json("x"), json::array({1}), json::array({{{"start", 1}}}), json(std::vector<json>(501, json{{"start", 1}, {"bpm", 90}}))}) {
        j["tempo_changes"] = bad;
        try { scoreFromJson(j); CHECK(false, "accepted bad tempo list"); } catch (const std::exception&) {}
    }

    // While a phrase is redone at a new tempo, the earlier take keeps singing.
    Player p;
    RenderService s(p, 1);
    s.setPlan(plain);
    CHECK(s.waitReady(0, 1, 30000), "first phrase ready");
    std::vector<float> l(480), r(480);
    Player::Outputs out{};
    out[kMix] = {l.data(), r.data()};
    float gap = 1;
    double beat = 0;
    for (int i = 0; i < 280; ++i) {
        if (i == 150) s.setPlan(slow);
        beat = i * 0.01 * 2;                                    // the DAW runs at 120 to beat 4 ...
        if (i > 200) beat = 4 + (i - 200) * 0.01;               // ... and at 60 from there
        const auto w = p.process(0, true, out, 480, &beat);
        CHECK(w.beat == beat, "reports the DAW's beat");
        float pk = 0;
        for (float v : l) pk = std::max(pk, std::abs(v));
        if (i > 20) gap = std::min(gap, pk);
    }
    CHECK(gap > 0.003f, "no hole in the singing, quietest block " + std::to_string(gap));
    CHECK(s.waitIdle(30000), "finishes");
}

static std::unique_ptr<Timeline> constant(float v, int bus = kSoprano) {
    auto b = std::make_shared<dsp::StereoBuffer>();
    b->left.assign(48000, v);
    b->right.assign(48000, v);
    auto t = std::make_unique<Timeline>();
    t->clips.push_back({0, bus, b});
    return t;
}

static void audioThread() {
    Player p;
    p.prepare(48000);
    std::array<std::array<std::vector<float>, 2>, kNumBuses> mem;
    Player::Outputs out{};
    for (size_t b = 0; b < kNumBuses; ++b)
        for (size_t c = 0; c < 2; ++c) { mem[b][c].assign(4096, 9.f); out[b][c] = mem[b][c].data(); }
    const auto& mix = mem[kMix][0];

    p.publish(constant(0.5f));
    p.process(0, false, out, 512);
    CHECK(mix[100] == 0, "silent when stopped");

    float last = 0, jump = 0;
    std::int64_t pos = 0;
    armed = true;
    for (int i = 0; i < 40; ++i) {
        const int n = i % 3 == 0 ? 64 : i % 3 == 1 ? 480 : 37;
        if (i == 15) { armed = false; p.publish(constant(-0.5f)); armed = true; }
        if (i == 30) p.setGain(kSoprano, 0.0f);
        p.process(pos + (i % 5 == 4 ? 1 : 0), true, out, n);      // host position jitter
        for (int k = 0; k < n; ++k) { jump = std::max(jump, std::abs(mix[static_cast<size_t>(k)] - last)); last = mix[static_cast<size_t>(k)]; }
        pos += n;
        if (i == 12) CHECK(std::abs(last - 0.5f) < 0.01f, "plays the clip");
        if (i == 29) CHECK(std::abs(last + 0.5f) < 0.01f, "swapped to the new render");
    }
    armed = false;
    CHECK(heapCalls == 0, "audio thread touched the heap " + std::to_string(heapCalls.load()) + " times");
    CHECK(jump < 0.15f, "no clicks across swaps, gain moves and jitter: " + std::to_string(jump));

    p.setGain(kSoprano, 1);
    p.publish(constant(0.4f, kTenor));
    Player::Outputs partial{};                                    // stem buses not connected
    partial[kMix] = out[kMix];
    for (int i = 0; i < 20; ++i) p.process(i * 512, true, partial, 512);
    CHECK(std::abs(mix[500] - 0.4f) < 0.01f, "mix works without stem outputs");
    {
        // Internal transport: a new tempo keeps the beat, not the clock time.
        Player q;
        q.prepare(48000);
        auto a = constant(0.1f), b = constant(0.1f);
        a->tempo = TempoMap(120);
        b->tempo = TempoMap(60);
        q.publish(std::move(a));
        auto w = q.process(24000, true, partial, 480);
        CHECK(w.position == 24000 && std::abs(w.beat - 1) < 1e-6, "half a second is beat 1 at 120");
        q.publish(std::move(b));
        w = q.process(24480, true, partial, 480);
        CHECK(std::abs(w.beat - 1.02) < 1e-3 && std::abs(w.position - 48960) < 4, "still beat 1 at 60");
    }
    CHECK(softLimit(0.5f) == 0.5f && softLimit(50.f) <= 1.f && softLimit(-50.f) >= -1.f, "limiter");
}

static void service(const Lexicon& lex) {
    Player p;
    RenderService s(p, 2);
    const auto play = [&] {
        std::vector<float> l(4800), r(4800);
        Player::Outputs out{};
        out[kMix] = {l.data(), r.data()};
        float pk = 0;
        for (int i = 0; i < 10; ++i) { p.process(i * 4800, true, out, 4800); for (float v : l) pk = std::max(pk, std::abs(v)); }
        return pk;
    };
    s.setPlan(planScore(scoreFromJson(song(json::array({note(0, 1, 67), note(2, 1, 69)}), "how sweet")), lex, 48000));
    CHECK(s.waitIdle(30000), "renders finish");
    CHECK(play() > 0.02f, "rendered audio reaches the player");
    Plan plan;
    const auto audio = s.audio(plan);
    const auto mix = mixdown(plan, audio, {1, 1, 1, 1, 1, 1});
    const auto wav = encodeWav(mix[kMix], 48000);
    CHECK(wav.size() == 44 + mix[kMix].left.size() * 6 && wav.compare(0, 4, "RIFF") == 0, "24-bit WAV");
    for (int i = 0; i < 20; ++i)                                  // rapid edits must not wedge or crash
        s.setPlan(planScore(scoreFromJson(song(json::array({note(0, 1, 55 + i)}))), lex, 48000));
    CHECK(s.waitIdle(30000) && s.phrases().size() == 1 && s.phrases()[0].ready, "settles on the last edit");
    s.setPlan({});
    CHECK(s.waitIdle(1000) && s.remaining() == 0, "an empty song is fine");
}

// Stands in for the real voices: slow, counted, and one at a time.
struct FakeSingers final : Singers {
    std::atomic<int> sung{0}, abandoned{0};
    std::string name_ = "Fake";
    int ms;
    explicit FakeSingers(int m) : ms(m) {}
    void keepTakesIn(const std::filesystem::path&) override {}
    std::uint64_t id() const override { return 42; }
    const std::string& name() const override { return name_; }
    int count(int) const override { return 3; }
    std::string runsOn() const override { return "test"; }
    std::vector<float> sing(const std::vector<SungNote>& n, int, int, const Performance&, double sr, const std::atomic<bool>& stop) override {
        for (int i = 0; i < ms; ++i) {
            if (stop) { ++abandoned; return {}; }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ++sung;
        return std::vector<float>(static_cast<size_t>((kPreroll + n.back().start + n.back().duration + kRelease) * sr), 0.1f);
    }
};

static void rehearsal(const Lexicon& lex) {
    const auto fake = std::make_shared<FakeSingers>(60);
    auto j = song(json::array({note(0, 1, 67), note(3, 1, 69)}));
    j["parts"]["S"]["section_size"] = 3;
    const auto planOf = [&](const json& x) { return planScore(scoreFromJson(x), lex, 48000, nullptr, fake); };
    Player p;
    {
        RenderService s(p, 4);
        s.setPlan(planOf(j));
        bool early = false;
        for (int i = 0; i < 5000 && !early; ++i) {
            const auto ph = s.phrases();
            early = ph[0].heard && ph[1].heard && !ph[0].ready && !ph[1].ready;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        CHECK(early, "the whole song can be heard before any phrase is finished");
        CHECK(s.waitIdle(30000) && s.phrases()[1].ready, "then the section joins in");
        CHECK(fake->sung == 8, "one lead each, then three singers each");
    }
    fake->ms = 100000;                                          // a take that would never end
    RenderService s(p, 2);
    s.setPlan(planOf(j));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    s.setPlan({});
    for (int i = 0; i < 5000 && fake->abandoned < 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(fake->abandoned == 2, "an edit abandons the takes it replaces");
    s.setPlan(planOf(j));                                       // and closing does not wait for one either
}

// A voice file comes from outside, so a wrong one must be refused politely.
static void voiceFiles() {
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "asaph-voice-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto file = dir / "x.asaphvoices", runtime = dir / "runtime";
    std::ofstream(runtime) << "not a library";
    const auto write = [&](const std::string& magic, std::uint32_t format, std::uint32_t length, const std::string& text) {
        std::ofstream f(file, std::ios::binary);
        f << magic;
        f.write(reinterpret_cast<const char*>(&format), 4);
        f.write(reinterpret_cast<const char*>(&length), 4);
        f << text << std::string(200, '\0');
    };
    std::string why;
    const auto refused = [&] { why.clear(); return Singers::open(file, runtime, why) == nullptr && !why.empty(); };
    CHECK(refused() && Singers::openFolder(dir / "none", why) == nullptr, "no voices installed");
    json j = {{"id", "t"}, {"name", "Test"}, {"sample_rate", 44100}, {"hop", 512}, {"mel_bins", 128}, {"hidden", 384},
              {"depth", 0.6}, {"steps", 20}, {"melody_noise", 64}, {"phonemes", {{"SP", 1}, {"AH", 2}}}, {"gain", {1.0}},
              {"parts", {{"S", {0}}}}, {"blobs", {{"words", {{"offset", 0}, {"size", 64}, {"hash", "0"}}}}}};
    const auto with = [&](const char* at, json v) {
        auto bad = j;
        bad[json::json_pointer(at)] = std::move(v);
        const auto t = bad.dump();
        write("ASAPHVOX", 1, static_cast<std::uint32_t>(t.size()), t);
    };
    write("NOTVOICE", 1, 2, "{}");
    CHECK(refused(), "wrong kind of file");
    write("ASAPHVOX", 9, 2, "{}");
    CHECK(refused(), "a newer format");
    write("ASAPHVOX", 1, 0xffffffffu, "{}");
    CHECK(refused(), "an impossible length");
    write("ASAPHVOX", 1, 2, "{]");
    CHECK(refused(), "broken index");
    with("/parts/S/0", 7);
    CHECK(refused(), "a singer who is not there");
    with("/blobs/words/size", 1e15);
    CHECK(refused(), "a part bigger than the file");
    with("/blobs/words/offset", 18446744073709551600ULL);
    CHECK(refused(), "an offset that wraps around");
    with("/hop", 0);
    CHECK(refused(), "a hop of nothing");
    with("/name", "Test");
    const auto singers = Singers::open(file, runtime, why);
    fs::create_directories(dir / "both");
#ifdef _WIN32
    std::ofstream(dir / "both" / "onnxruntime.dll") << "x";
#else
    std::ofstream(dir / "both" / "libonnxruntime.so") << "x";
#endif
    fs::copy_file(file, dir / "both" / "Voices.asaphvoices");
    with("/name", "Newer");
    fs::copy_file(file, dir / "both" / "Voices 2.asaphvoices");
    const auto newest = Singers::openFolder(dir / "both", why);
    CHECK(newest && newest->name() == "Newer", "the newest voices win");
    CHECK(singers && singers->count(kSoprano) == 1 && singers->count(kBass) == 0 && singers->runsOn().empty(), "a sound index opens");
    if (!singers) return;
    // The voices cannot run, so the song is sung by the placeholder and the reason is kept.
    Lexicon lex;
    Player p;
    {
        RenderService s(p, 2);
        s.setPlan(planScore(scoreFromJson(song(json::array({note(0, 1, 67)}))), lex, 48000, nullptr, singers));
        CHECK(s.waitIdle(30000) && !s.trouble().empty(), "falls back when the voices fail");
        Plan plan;
        CHECK(!s.audio(plan)[0]->left.empty(), "and still sings");
    }
    CHECK(planScore(scoreFromJson(song(json::array({note(0, 1, 67)}))), lex, 48000).phrases[0].key !=
          planScore(scoreFromJson(song(json::array({note(0, 1, 67)}))), lex, 48000, nullptr, singers).phrases[0].key, "voices change the key");
    fs::remove_all(dir);
}

static void mixer() {
    auto j = song(json::array({note(0, 1, 67)}), "", true);
    j["crowd"]["blend"] = 0.5;
    CHECK(busGains(scoreFromJson(j))[kSoprano] == 1.f, "unity without a mixer");
    j["mixer"] = {{"A", {{"level", 1}, {"solo", true}}}, {"M", {{"level", 0.5}}}};
    auto g = busGains(scoreFromJson(j));
    CHECK(g[kSoprano] == 0 && g[kAlto] == 1 && g[kCongregation] == 0 && g[kMix] == 0.25f, "solo and master");
    j["mixer"] = {{"S", {{"level", 1}, {"mute", true}}}};
    j["crowd"]["blend"] = 1;
    g = busGains(scoreFromJson(j));
    CHECK(g[kSoprano] == 0 && g[kAlto] == 0 && g[kCongregation] == 1, "mute and blend");
}

static void requests(const Lexicon& lex) {
    auto j = song(json::array({note(0, 1, 67), note(1, 1, 69), note(2, 1, 71)}), "amazing");
    auto r = runCommand({{"cmd", "autovoice"}, {"score", j}, {"from", 1}, {"to", 2}}, lex);
    CHECK(r["A"].size() == 1 && r["T"].size() == 1 && r["A"][0]["start"] == 1.0, "Auto-Voice on a region");
    CHECK(runCommand({{"cmd", "syllables"}, {"score", j}}, lex)["parts"]["S"][2]["index"] == 2, "syllables");
    CHECK(runCommand({{"cmd", "chord"}, {"symbol", "Gm7"}}, lex).contains("ok"), "good chord");
    CHECK(runCommand({{"cmd", "chord"}, {"symbol", "<script>"}}, lex).contains("error"), "bad chord");
    CHECK(runCommand({{"cmd", 5}}, lex).contains("error") && runCommand(json::array(), lex).contains("error"), "junk request");
}

int main() {
    std::ifstream f(ASAPH_LEXICON, std::ios::binary);
    const std::string dict{std::istreambuf_iterator<char>(f), {}};
    Lexicon lex;
    lex.load(dict);
    CHECK(lex.size() > 100000, "dictionary loaded");
    lyrics(lex);
    untrustedInput();
    planning(lex);
    singing(lex);
    tempo(lex);
    audioThread();
    service(lex);
    requests(lex);
    rehearsal(lex);
    voiceFiles();
    mixer();
    std::printf(failures ? "engine-core: %d failure(s)\n" : "engine-core: all tests passed\n", failures);
    return failures ? 1 : 0;
}
