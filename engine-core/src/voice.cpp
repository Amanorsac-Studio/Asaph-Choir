#include "voice.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

#include "ensemble/ensemble.h"
#include "g2p.h"

namespace asaph {
namespace {

using std::numbers::pi;
constexpr int kF = 5;

struct Sound {                    // acoustic target of one phoneme
    const char* name;
    double f[3];                  // F1..F3, Hz
    double voice;                 // voicing level
    double breath;                // noise through the vocal tract
    double hiss, hissHz, hissBw;  // consonant noise
    double seconds;               // consonant length
    char kind;                    // v vowel, s sonorant, f fricative, p stop
};

constexpr Sound kSounds[] = {
    {"AA", {730, 1090, 2440}, 1, 0, 0, 0, 0, 0, 'v'}, {"AE", {660, 1720, 2410}, 1, 0, 0, 0, 0, 0, 'v'},
    {"AH", {640, 1190, 2390}, 1, 0, 0, 0, 0, 0, 'v'}, {"AO", {570, 840, 2410}, 1, 0, 0, 0, 0, 0, 'v'},
    {"EH", {530, 1840, 2480}, 1, 0, 0, 0, 0, 0, 'v'}, {"ER", {490, 1350, 1690}, 1, 0, 0, 0, 0, 0, 'v'},
    {"IH", {390, 1990, 2550}, 1, 0, 0, 0, 0, 0, 'v'}, {"IY", {290, 2250, 2950}, 1, 0, 0, 0, 0, 0, 'v'},
    {"UH", {440, 1020, 2240}, 1, 0, 0, 0, 0, 0, 'v'}, {"UW", {310, 870, 2240}, 1, 0, 0, 0, 0, 0, 'v'},
    {"IX", {310, 2150, 2800}, 1, 0, 0, 0, 0, 0, 'v'}, {"UX", {330, 950, 2300}, 1, 0, 0, 0, 0, 0, 'v'},
    {"EE", {400, 2100, 2700}, 1, 0, 0, 0, 0, 0, 'v'}, {"OO", {430, 900, 2350}, 1, 0, 0, 0, 0, 0, 'v'},
    {"EY", {460, 1950, 2550}, 1, 0, 0, 0, 0, 0, 'v'}, {"AY", {730, 1150, 2440}, 1, 0, 0, 0, 0, 0, 'v'},
    {"AW", {720, 1150, 2440}, 1, 0, 0, 0, 0, 0, 'v'}, {"OW", {480, 960, 2400}, 1, 0, 0, 0, 0, 0, 'v'},
    {"OY", {550, 860, 2400}, 1, 0, 0, 0, 0, 0, 'v'},
    {"M", {270, 1000, 2200}, .45, 0, 0, 0, 0, .075, 's'}, {"N", {270, 1600, 2500}, .45, 0, 0, 0, 0, .07, 's'},
    {"NG", {270, 2050, 2700}, .45, 0, 0, 0, 0, .08, 's'}, {"L", {360, 1100, 2700}, .6, 0, 0, 0, 0, .07, 's'},
    {"R", {360, 1150, 1600}, .6, 0, 0, 0, 0, .075, 's'}, {"W", {300, 700, 2200}, .6, 0, 0, 0, 0, .07, 's'},
    {"Y", {270, 2250, 3000}, .6, 0, 0, 0, 0, .06, 's'}, {"NY", {270, 2200, 2900}, .5, 0, 0, 0, 0, .09, 's'},
    {"NW", {280, 750, 2200}, .5, 0, 0, 0, 0, .09, 's'},
    {"HH", {500, 1500, 2500}, 0, .8, 0, 0, 0, .06, 'f'}, {"HW", {320, 800, 2200}, 0, .7, .1, 1800, 1500, .08, 'f'},
    {"S", {350, 1700, 2600}, 0, 0, .55, 7200, 3500, .1, 'f'}, {"SH", {350, 1800, 2500}, 0, 0, .6, 3400, 2200, .1, 'f'},
    {"HY", {300, 2200, 2900}, 0, .2, .5, 3900, 2000, .09, 'f'},
    {"F", {350, 1100, 2300}, 0, .1, .22, 6000, 6000, .08, 'f'}, {"TH", {350, 1400, 2600}, 0, .1, .2, 6500, 5000, .075, 'f'},
    {"Z", {300, 1700, 2600}, .4, 0, .3, 7000, 3500, .075, 'f'}, {"ZH", {300, 1800, 2500}, .4, 0, .33, 3400, 2200, .08, 'f'},
    {"V", {300, 1100, 2300}, .45, 0, .1, 5500, 5000, .06, 'f'}, {"DH", {300, 1400, 2600}, .45, 0, .09, 5500, 5000, .05, 'f'},
    {"P", {300, 850, 2200}, 0, .5, .3, 1200, 1800, .085, 'p'}, {"T", {300, 1750, 2700}, 0, .4, .65, 5200, 3500, .085, 'p'},
    {"K", {300, 1900, 2400}, 0, .5, .5, 2300, 1400, .09, 'p'}, {"CH", {300, 1800, 2500}, 0, .1, .65, 3500, 2200, .12, 'p'},
    {"KY", {300, 2200, 2900}, 0, .2, .6, 3800, 2000, .12, 'p'}, {"TW", {300, 1500, 2300}, 0, .3, .55, 3000, 2000, .12, 'p'},
    {"KW", {300, 800, 2200}, 0, .5, .45, 1500, 1200, .1, 'p'},
    {"B", {250, 850, 2200}, .12, 0, .16, 900, 1200, .06, 'p'}, {"D", {250, 1750, 2700}, .12, 0, .28, 4600, 3500, .06, 'p'},
    {"G", {250, 1900, 2400}, .12, 0, .24, 2200, 1400, .065, 'p'}, {"JH", {250, 1800, 2500}, .12, 0, .4, 3400, 2200, .09, 'p'},
    {"GY", {250, 2200, 2900}, .12, 0, .38, 3700, 2000, .09, 'p'}, {"DW", {250, 1400, 2300}, .12, 0, .3, 2600, 1800, .09, 'p'},
};

const Sound& soundOf(std::string_view p) {
    for (const auto& s : kSounds) if (p == s.name) return s;
    return kSounds[2];            // AH for anything unlabelled
}

const double* glideTarget(std::string_view p) {
    static constexpr double toI[3] = {320, 2150, 2800}, toU[3] = {330, 900, 2300};
    if (p == "AY" || p == "EY" || p == "OY") return toI;
    if (p == "AW" || p == "OW") return toU;
    return nullptr;
}

struct Frame { double f[3], voice, breath, hiss, hissHz, hissBw, pitch, level; };

struct Segment { double from, to; Frame target; };

Frame frameOf(const Sound& s, double pitch, double level) {
    return {{s.f[0], s.f[1], s.f[2]}, s.voice, s.breath, s.hiss, s.hissHz, s.hissBw, pitch, level};
}

// Centred moving average: turns stepped targets into smooth transitions.
template <typename Get>
void smooth(std::vector<Frame>& fr, Get get, int half) {
    if (half < 1 || fr.empty()) return;
    std::vector<double> sum(fr.size() + 1, 0);
    for (size_t i = 0; i < fr.size(); ++i) sum[i + 1] = sum[i] + get(fr[i]);
    const auto n = static_cast<long>(fr.size());
    for (long i = 0; i < n; ++i) {
        const long a = std::max(0L, i - half), b = std::min(n, i + half + 1);
        get(fr[static_cast<size_t>(i)]) = (sum[static_cast<size_t>(b)] - sum[static_cast<size_t>(a)])
                                          / static_cast<double>(b - a);
    }
}

struct Resonator {                // Klatt two-pole, unity gain at DC
    double a = 1, b = 0, c = 0, y1 = 0, y2 = 0;
    void set(double hz, double bw, double sr) {
        const double r = std::exp(-pi * bw / sr);
        c = -r * r;
        b = 2 * r * std::cos(2 * pi * std::min(hz, sr * 0.45) / sr);
        a = 1 - b - c;
    }
    double run(double x) { const double y = a * x + b * y1 + c * y2; y2 = y1; y1 = y; return y; }
};

struct BandPass {                 // constant-peak biquad
    double b0 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void set(double hz, double bw, double sr) {
        hz = std::clamp(hz, 100.0, sr * 0.42);
        const double w = 2 * pi * hz / sr, al = std::sin(w) * std::clamp(bw / hz, 0.05, 4.0) / 2, a0 = 1 + al;
        b0 = al / a0; a1 = -2 * std::cos(w) / a0; a2 = (1 - al) / a0;
    }
    double run(double x) {
        const double y = b0 * (x - x2) - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};

std::vector<Segment> buildSegments(const std::vector<SungNote>& notes, double slop) {
    // Split each note into onset / vowels / coda. A held syllable keeps its
    // final consonants until its last note.
    struct Syl { std::vector<const Sound*> onset, coda; std::vector<std::string> vowels; };
    std::vector<Syl> syl(notes.size());
    for (size_t i = 0; i < notes.size(); ++i) {
        size_t lastVowel = 0; bool any = false;
        const auto& ph = notes[i].phonemes;
        for (size_t k = 0; k < ph.size(); ++k) if (isVowel(ph[k])) { lastVowel = k; any = true; }
        if (!any) { syl[i].vowels = {i && notes[i].melisma ? syl[i - 1].vowels.back() : "AH"}; }
        for (size_t k = 0; k < ph.size(); ++k) {
            if (isVowel(ph[k])) syl[i].vowels.push_back(ph[k]);
            else if (syl[i].vowels.empty() || !any) syl[i].onset.push_back(&soundOf(ph[k]));
            else if (k > lastVowel) syl[i].coda.push_back(&soundOf(ph[k]));
        }
        if (notes[i].melisma && i && syl[i].coda.empty()) std::swap(syl[i].coda, syl[i - 1].coda);
    }

    const double consonantLevel = 1.0 - 0.45 * slop;
    std::vector<Segment> out;
    for (size_t i = 0; i < notes.size(); ++i) {
        const auto& n = notes[i];
        const double level = 0.25 + 0.75 * n.velocity;
        const double end = n.start + n.duration;
        const bool joined = i + 1 < notes.size() && notes[i + 1].start < end + 0.02;

        auto place = [&](const std::vector<const Sound*>& cs, double finish, double room, double pitch) {
            double total = 0;
            for (auto* c : cs) total += c->seconds;
            const double k = total > room && total > 0 ? room / total : 1.0;
            double t = finish - total * k;
            for (auto* c : cs) {
                const double len = c->seconds * k;
                Frame f = frameOf(*c, pitch, level);
                f.hiss *= consonantLevel;
                if (c->kind == 'p') {         // closure, then burst
                    Frame closed = f;
                    closed.hiss = closed.breath = 0;
                    out.push_back({t, t + len * 0.55, closed});
                    f.voice = 0;
                    out.push_back({t + len * 0.55, t + len, f});
                } else {
                    out.push_back({t, t + len, f});
                }
                t += len;
            }
            return finish - total * k;
        };

        // Onset consonants land before the beat so the vowel is on time.
        const double before = i ? std::min(0.2, notes[i - 1].duration * 0.4) : 0.2;
        place(syl[i].onset, n.start, before, n.pitch);

        double nextOnset = 0;
        if (joined) {
            for (auto* c : syl[i + 1].onset) nextOnset += c->seconds;
            nextOnset = std::min({nextOnset, 0.2, n.duration * 0.4});
        }
        // Into a rest, the vowel fills the note and the final consonant lands on the release.
        const double vowelLimit = joined ? end - nextOnset : end + 0.06;
        double codaLen = 0;
        for (auto* c : syl[i].coda) codaLen += c->seconds;
        const double codaStart = joined
            ? place(syl[i].coda, vowelLimit, (vowelLimit - n.start) * 0.4, n.pitch)
            : place(syl[i].coda, vowelLimit + std::min(codaLen, 0.2), 0.2, n.pitch);

        const double each = (codaStart - n.start) / static_cast<double>(syl[i].vowels.size());
        for (size_t v = 0; v < syl[i].vowels.size(); ++v) {
            const double from = n.start + each * static_cast<double>(v), to = from + each;
            const auto& name = syl[i].vowels[v];
            const Frame f = frameOf(soundOf(name), n.pitch, level);
            const bool heldOn = joined && notes[i + 1].melisma && v + 1 == syl[i].vowels.size();
            if (const double* g = glideTarget(name); g && !heldOn) {
                const double split = to - std::min(0.16, each * 0.4);
                Frame h = f;
                std::copy(g, g + 3, h.f);
                out.push_back({from, split, f});
                out.push_back({split, to, h});
            } else {
                out.push_back({from, to, f});
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.from < b.from; });
    return out;
}

} // namespace

std::vector<float> renderVoice(const std::vector<SungNote>& notes, const VoiceSettings& vs, double sr) {
    if (notes.empty()) return {};
    const double lastEnd = notes.back().start + notes.back().duration;
    const auto total = static_cast<size_t>((kPreroll + lastEnd + kRelease) * sr);
    dsp::Rng rng(vs.seed);
    const double slop = vs.sloppiness;

    // ---- control tracks, one frame per ~1 ms -------------------------------
    const int hop = std::max(16, static_cast<int>(sr / 1000));
    const double dt = hop / sr;
    std::vector<Frame> fr(total / static_cast<size_t>(hop) + 2);
    const auto segs = buildSegments(notes, slop);
    size_t s = 0;
    for (size_t i = 0; i < fr.size(); ++i) {
        const double t = static_cast<double>(i) * dt - kPreroll;
        while (s + 1 < segs.size() && t >= segs[s + 1].from) ++s;
        fr[i] = segs[s].target;
        if (t < segs[s].from || t >= segs[s].to) fr[i].voice = fr[i].breath = fr[i].hiss = 0;
    }
    const auto ms = [&](double x) { return static_cast<int>(x / 1000.0 / dt / 2); };
    for (int k = 0; k < 3; ++k) smooth(fr, [k](Frame& f) -> double& { return f.f[k]; }, ms(55));
    smooth(fr, [](Frame& f) -> double& { return f.voice; }, ms(28));
    smooth(fr, [](Frame& f) -> double& { return f.voice; }, ms(18));
    smooth(fr, [](Frame& f) -> double& { return f.breath; }, ms(20));
    smooth(fr, [](Frame& f) -> double& { return f.hiss; }, ms(9));
    for (size_t i = 0; i < fr.size(); ++i)                  // the last note eases off instead of stopping dead
        fr[i].level *= 1 - 0.75 * std::clamp((static_cast<double>(i) * dt - kPreroll - lastEnd + 0.18) / 0.24, 0.0, 1.0);
    smooth(fr, [](Frame& f) -> double& { return f.level; }, ms(120));
    const double glide = 60 + 90 * slop;
    smooth(fr, [](Frame& f) -> double& { return f.pitch; }, ms(glide));
    smooth(fr, [](Frame& f) -> double& { return f.pitch; }, ms(glide * 0.6));

    // Vibrato grows in on held notes; every singer scoops into a phrase a little.
    const double scoop = 0.25 + slop * rng.uniform(0.3, 0.8), settle = 0.05 + slop * rng.uniform(0.03, 0.1);
    const double vibDepth = 0.42 * vs.vibrato * (1 - 0.7 * slop);
    const double vibPhase = rng.uniform(0, 2 * pi), dp1 = rng.uniform(0, 2 * pi), dp2 = rng.uniform(0, 2 * pi);
    const double driftDepth = 0.05 + 0.12 * slop;
    size_t ni = 0;
    for (size_t i = 0; i < fr.size(); ++i) {
        const double t = static_cast<double>(i) * dt - kPreroll;
        while (ni + 1 < notes.size() && t >= notes[ni + 1].start) ++ni;
        const double into = t - notes[ni].start;
        const double grow = notes[ni].duration > 0.35 ? std::clamp((into - 0.22) / 0.35, 0.0, 1.0) : 0.0;
        const double rate = vs.vibratoRate * (1 + 0.04 * std::sin(0.9 * t + dp1));
        fr[i].pitch += vibDepth * grow * std::sin(2 * pi * rate * t + vibPhase)
                     + driftDepth * (std::sin(2 * pi * 0.31 * t + dp1) + 0.6 * std::sin(2 * pi * 0.83 * t + dp2))
                     - scoop * std::exp(-std::max(0.0, t + 0.05) / settle);
    }

    // ---- synthesis ----------------------------------------------------------
    std::array<Resonator, kF> tract;
    BandPass hissBand, hissBand2, air;
    air.set(9000, 6000, sr);
    std::vector<float> out(total);
    double phase = rng.uniform(0, 1), tilt = 0, tilt2 = 0, energy = 0, weight = 0;
    const double k = vs.formantScale;
    const double cutoff = 1500.0 * std::pow(4.0, vs.brightness) * (1 - 0.3 * slop);
    const double tiltA = 1 - std::exp(-2 * pi * cutoff / sr);
    const double breathAmt = 0.015 + 0.09 * vs.breathiness * (1 + slop);
    const double f4 = 3500 * std::sqrt(k), f5 = 4500 * std::sqrt(k);
    Frame c = fr[0];
    const auto incOf = [&](const Frame& f) { return std::exp2((f.pitch - 69) / 12) * 440 / sr; };
    double inc = incOf(fr[0]), incStep = 0;
    for (size_t i = 0; i < total; ++i) {
        if (i % static_cast<size_t>(hop) == 0) {
            const size_t fi = i / static_cast<size_t>(hop);
            c = fr[fi];
            inc = incOf(c);
            incStep = (incOf(fr[std::min(fi + 1, fr.size() - 1)]) - inc) / hop;
            const double f0 = 440 * std::pow(2.0, (c.pitch - 69) / 12);
            // Singers raise the jaw resonance to keep up with a high note.
            const double f1 = std::max(c.f[0] * k, f0 * 1.04);
            const double f2 = std::max(c.f[1] * k, f1 + 250), f3 = std::max(c.f[2] * k, f2 + 300);
            tract[0].set(f1, 80 + 0.04 * f0, sr);
            tract[1].set(f2, 100, sr);
            tract[2].set(f3, 140, sr);
            tract[3].set(std::max(f4, f3 + 300), 220, sr);
            tract[4].set(std::max(f5, f3 + 1100), 300, sr);
            hissBand.set(c.hissHz > 0 ? c.hissHz : 5000, c.hissBw > 0 ? c.hissBw : 4000, sr);
            hissBand2.set(c.hissHz > 0 ? c.hissHz : 5000, c.hissBw > 0 ? c.hissBw : 4000, sr);
        }
        inc += incStep;
        phase += inc;
        if (phase >= 1) phase -= 1;
        double saw = 2 * phase - 1;                         // band-limited sawtooth
        if (phase < inc) { const double x = phase / inc; saw -= x + x - x * x - 1; }
        else if (phase > 1 - inc) { const double x = (phase - 1) / inc; saw -= x * x + x + x + 1; }
        tilt += tiltA * (-saw - tilt);
        tilt2 += tiltA * (tilt - tilt2);
        const double glottis = 0.55 * tilt + 0.45 * tilt2;
        const double white = rng.uniform(-1, 1);
        const double puff = 0.4 + 0.6 * (1 - phase);        // breath pulses with the voice
        double x = glottis * c.voice + white * (c.breath * 0.2 + c.voice * breathAmt * puff);
        for (auto& r : tract) x = r.run(x);
        x += air.run(white) * c.voice * breathAmt * 0.35;
        x += hissBand2.run(hissBand.run(white)) * c.hiss * 1.1;
        out[i] = static_cast<float>(x * c.level);
        if (c.voice > 0.9) { energy += x * x; weight += 1; }
    }
    const double rms = weight > 0 ? std::sqrt(energy / weight) : 0;
    const double g = rms > 1e-9 ? 0.12 / rms : 0;
    for (auto& v : out) v = static_cast<float>(v * g);
    return out;
}

} // namespace asaph
