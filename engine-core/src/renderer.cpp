#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "multitude/multitude.h"

namespace asaph {
namespace {

class Hash {                                                    // FNV-1a
public:
    void bytes(const void* p, size_t n) {
        for (size_t i = 0; i < n; ++i) h_ = (h_ ^ static_cast<const unsigned char*>(p)[i]) * 1099511628211ULL;
    }
    void num(double v) { const auto q = std::llround(v * 1e6); bytes(&q, sizeof q); }
    void text(const std::string& s) { num(static_cast<double>(s.size())); bytes(s.data(), s.size()); }
    std::uint64_t value() const { return h_; }
private:
    std::uint64_t h_ = 14695981039346656037ULL;
};

// With `beats` (start, length per note) the hash ignores the tempo.
std::uint64_t hashOf(const PhraseJob& j, const std::vector<double>* beats = nullptr) {
    Hash h;
    for (double v : {double(kEngineVersion), double(j.bus), j.sampleRate, double(j.settings.sectionSize),
                     j.settings.breathiness, j.settings.vibrato, j.settings.brightness, j.settings.spread}) h.num(v);
    for (size_t i = 0; i < j.notes.size(); ++i) {
        const auto& n = j.notes[i];
        for (double v : {beats ? (*beats)[2 * i] : n.start, beats ? (*beats)[2 * i + 1] : n.duration, n.pitch, n.velocity, double(n.melisma)}) h.num(v);
        for (const auto& p : n.phonemes) h.text(p);
    }
    if (j.singers) { const auto id = j.singers->id(); h.bytes(&id, sizeof id); }
    if (j.bus == kCongregation)
        for (double v : {double(j.crowd.size), j.crowd.distance, j.crowd.room, j.crowd.sloppiness,
                         j.crowd.octaveMix, j.crowd.swell}) h.num(v);
    return h.value();
}

constexpr double kTract[kNumBuses] = {1, 1.17, 1.11, 1.0, 0.93, 1.05};
constexpr double kMaxPhraseBeats = 20;                          // in beats, so a new tempo never regroups the notes

} // namespace

Plan planScore(const Score& s, const Lexicon& lex, double sampleRate, const TempoMap* hostTempo, std::shared_ptr<Singers> singers) {
    Plan plan;
    plan.sampleRate = sampleRate;
    plan.tempo = hostTempo ? *hostTempo : tempoMap(s);
    for (int b = 0; b < 4; ++b) {
        const auto it = s.parts.find(kPartNames[b]);
        if (it == s.parts.end() || it->second.notes.empty()) continue;
        const Part& part = it->second;
        std::vector<bool> held;
        for (const auto& n : part.notes) held.push_back(n.melisma);
        const auto words = distribute(lex, part.lyric, held, s.language);
        if (words.extraSyllables) plan.extraSyllables[it->first] = words.extraSyllables;

        Part settings = part;
        settings.notes.clear();
        settings.lyric.clear();
        PhraseJob job;
        std::vector<double> beats;                              // of the notes in `job`
        const auto flush = [&] {
            if (job.notes.empty()) return;
            job.key = hashOf(job);
            job.shape = hashOf(job, &beats);
            plan.seconds = std::max(plan.seconds, job.endSeconds);
            plan.phrases.push_back(job);
            if (job.bus == kSoprano && s.crowd.on) {            // the crowd follows the melody
                PhraseJob c = job;
                c.bus = kCongregation;
                c.crowd = s.crowd;
                c.settings = {};
                c.key = hashOf(c);
                c.shape = hashOf(c, &beats);
                plan.phrases.push_back(std::move(c));
            }
            job.notes.clear();
            beats.clear();
        };
        for (size_t i = 0; i < part.notes.size(); ++i) {
            const auto& n = part.notes[i];
            const double at = plan.tempo.seconds(n.start), len = plan.tempo.seconds(n.start + n.duration) - at;
            if (!job.notes.empty()) {
                const auto& prev = part.notes[i - 1];
                const bool rest = n.start > prev.start + prev.duration + 0.01;
                if (rest || prev.breath || n.start + n.duration - beats[0] > kMaxPhraseBeats) flush();
            }
            if (job.notes.empty()) {
                job = {};
                job.bus = b + 1;
                job.settings = settings;
                job.sampleRate = sampleRate;
                job.singers = singers;
                job.startSeconds = at;
            }
            SungNote sung{at - job.startSeconds, len, double(n.pitch), n.velocity, words.notes[i].melisma,
                          n.phonemes.empty() ? words.notes[i].phonemes : n.phonemes};
            if (n.breath && len > 0.4) sung.duration -= 0.15;   // time to breathe
            job.notes.push_back(std::move(sung));
            beats.insert(beats.end(), {n.start, n.duration});
            job.endSeconds = at + len;
        }
        flush();
    }
    std::stable_sort(plan.phrases.begin(), plan.phrases.end(),
                     [](const auto& a, const auto& b) { return a.startSeconds < b.startSeconds; });
    return plan;
}

namespace {
// The crowd from real people: three women on the melody, two men an octave down, shared out among
// the seats. The crowd stage gives every seat its own pitch, timing and place.
std::vector<std::vector<float>> crowdOfSingers(const PhraseJob& j, const std::vector<int>& octaves, double sloppiness,
                                               std::uint64_t seed, const std::atomic<bool>& stop) {
    struct Person { int bus, who, octave; };
    static constexpr Person kWomen[] = {{kSoprano, 1, 0}, {kAlto, 0, 0}, {kSoprano, 0, 0}}, kMen[] = {{kTenor, 0, -1}, {kTenor, 1, -1}};
    std::vector<std::vector<float>> women, men, out;
    double top = 0;
    for (const auto& n : j.notes) top = std::max(top, n.pitch);
    const auto sing = [&](const Person& p) {
        Performance how{0.5, 0.35, 0.45, top >= 60 ? p.octave : 0, sloppiness, seed + static_cast<std::uint64_t>(p.bus * 10 + p.who)};
        return stop ? std::vector<float>{} : j.singers->sing(j.notes, p.bus, p.who, how, j.sampleRate, stop);
    };
    for (const auto& p : kWomen) women.push_back(sing(p));
    for (const auto& p : kMen) men.push_back(sing(p));
    size_t w = 0, m = 0;
    for (int o : octaves) out.push_back(o < 0 ? men[m++ % men.size()] : women[w++ % women.size()]);
    return out;
}
} // namespace

dsp::StereoBuffer renderPhrase(const PhraseJob& j, const std::atomic<bool>& stop) {
    const auto partSeed = static_cast<std::uint64_t>(j.bus) * 1000;
    if (j.bus != kCongregation) {
        // At most three full renders per part; the rest of the section are clones.
        const int distinct = std::min(3, j.settings.sectionSize);
        std::vector<std::vector<float>> voices;
        const bool real = j.singers && j.singers->count(j.bus) > 0;
        for (int v = 0; v < distinct; ++v) {
            if (real) {
                Performance how{j.settings.breathiness, j.settings.vibrato, j.settings.brightness, 0, 0,
                                partSeed + static_cast<std::uint64_t>(v) + 1};
                voices.push_back(j.singers->sing(j.notes, j.bus, v, how, j.sampleRate, stop));
                if (stop) return {};
                continue;
            }
            VoiceSettings vs;
            vs.formantScale = kTract[j.bus] * (1.0 + 0.035 * (v == 1 ? 1 : v == 2 ? -1 : 0));
            vs.breathiness = j.settings.breathiness;
            vs.vibrato = j.settings.vibrato * (v == 1 ? 0.8 : 1.0);
            vs.brightness = std::clamp(j.settings.brightness + (v == 2 ? -0.08 : v == 1 ? 0.06 : 0), 0.0, 1.0);
            vs.vibratoRate = 5.2 + 0.35 * (v == 1) - 0.3 * (v == 2);
            vs.seed = partSeed + static_cast<std::uint64_t>(v) + 1;
            voices.push_back(renderVoice(j.notes, vs, j.sampleRate));
        }
        return dsp::stackSection(voices, dsp::makeCloneParams(partSeed + 77, j.settings.sectionSize),
                                 j.sampleRate, j.settings.spread);
    }

    dsp::MultitudeControls c{j.crowd.size, j.crowd.distance, j.crowd.room, j.crowd.sloppiness,
                             j.crowd.octaveMix, j.crowd.swell, j.crowd.blend};
    const auto octaves = dsp::seedOctaves(dsp::seedCountFor(c.crowdSize));
    const auto clones = dsp::makeCrowdParams(partSeed, c);
    std::vector<bool> used(octaves.size());
    for (const auto& p : clones) used[static_cast<size_t>(p.seedIndex)] = true;
    std::vector<std::vector<float>> seeds(octaves.size());
    dsp::Rng rng(partSeed + 5);
    const bool real = j.singers && j.singers->count(kSoprano) && j.singers->count(kAlto) && j.singers->count(kTenor);
    if (real) seeds = crowdOfSingers(j, octaves, c.sloppiness, partSeed + 100, stop);
    if (stop) return {};
    for (size_t i = 0; i < seeds.size() && !real; ++i) {
        VoiceSettings vs;
        const int oct = octaves[i];
        vs.formantScale = (oct < 0 ? 0.98 : 1.1) * rng.uniform(0.94, 1.06);
        vs.breathiness = rng.uniform(0.5, 0.9);
        vs.vibrato = rng.uniform(0.0, 0.35);
        vs.brightness = rng.uniform(0.25, 0.6);
        vs.vibratoRate = rng.uniform(4.6, 6.0);
        vs.sloppiness = c.sloppiness * rng.uniform(0.6, 1.0);
        vs.seed = partSeed + 100 + i;
        if (!used[i]) continue;
        auto notes = j.notes;
        for (auto& n : notes) {                                 // nobody is asked to sing out of reach
            const double p = n.pitch + 12 * oct;
            if (p >= 40 && p <= 81) n.pitch = p;
        }
        seeds[i] = renderVoice(notes, vs, j.sampleRate);
    }
    auto crowd = dsp::renderCrowd(seeds, clones, j.sampleRate);
    dsp::applySwell(crowd, renderVoice(j.notes, {}, j.sampleRate), c.swell, j.sampleRate);
    dsp::applyRoom(crowd, c.room, c.distance, j.sampleRate);
    return crowd;
}

std::array<float, kNumBuses> busGains(const Score& s) {
    static const char* const strip[kNumBuses] = {"M", "S", "A", "T", "B", "C"};
    bool solo = false;
    for (int b = 1; b < kNumBuses; ++b)
        if (const auto it = s.mixer.find(strip[b]); it != s.mixer.end()) solo |= it->second.solo;
    const auto blend = dsp::blendGains(s.crowd.on ? s.crowd.blend : 0.0);
    std::array<float, kNumBuses> out{};
    for (int b = 0; b < kNumBuses; ++b) {
        const auto it = s.mixer.find(strip[b]);
        const Strip c = it == s.mixer.end() ? Strip{1.0} : it->second;
        const bool heard = !c.mute && (b == kMix || !solo || c.solo);
        const double side = b == kMix ? 1.0 : b == kCongregation ? blend.crowd : blend.choir;
        out[static_cast<size_t>(b)] = heard ? static_cast<float>(c.level * c.level * side) : 0.f; // square-law fader
    }
    return out;
}

float softLimit(float x) {
    const float a = std::abs(x);
    if (a <= 0.8f) return x;
    return std::copysign(0.8f + 0.2f * std::tanh((a - 0.8f) / 0.2f), x);
}

} // namespace asaph
