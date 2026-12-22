// engine-core tests: lyrics parity with Python, untrusted input, phrase
// planning and caching, sung pitch, and the audio-thread rules.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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
    for (const auto& p : plan(song(lots)).phrases) CHECK(p.endSeconds - p.startSeconds <= 16.01, "long runs are split");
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
    audioThread();
    service(lex);
    requests(lex);
    mixer();
    std::printf(failures ? "engine-core: %d failure(s)\n" : "engine-core: all tests passed\n", failures);
    return failures ? 1 : 0;
}
