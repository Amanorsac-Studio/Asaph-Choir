// engine-dsp tests: determinism (golden behavior), stereo imaging, crowd engine
// invariants, and parameter-range contracts matching PROJECT_BRIEF.md §5.5/§8.
#include "../src/ensemble/ensemble.h"
#include "../src/multitude/multitude.h"

#include <algorithm>
#include <cmath>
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

using namespace asaph::dsp;

static std::vector<float> testTone(size_t n, double freq, double sr) {
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i)
        out[i] = static_cast<float>(0.4 * std::sin(2.0 * 3.14159265 * freq * i / sr));
    return out;
}

static void testRngDeterminism() {
    Rng a(42), b(42), c(43);
    bool same = true, diff = false;
    for (int i = 0; i < 100; ++i) {
        const double x = a.uniform(0, 1), y = b.uniform(0, 1), z = c.uniform(0, 1);
        same = same && (x == y);
        diff = diff || (x != z);
        CHECK(x >= 0.0 && x < 1.0, "uniform in range");
    }
    CHECK(same, "same seed -> same stream");
    CHECK(diff, "different seed -> different stream");
}

static void testCloneParamRanges() {
    auto params = makeCloneParams(7, 16);
    CHECK(params.size() == 16, "clone count");
    for (const auto& p : params) {
        CHECK(p.detuneCents >= 5.0 && p.detuneCents <= 18.0, "wander is 5-18 cents");
        CHECK(std::abs(p.onsetMs) <= 40.0, "onset scatter within +/-40 ms");
        CHECK(std::abs(p.formantShift) <= 0.03, "formant within 3%");
        CHECK(p.pan >= -1.0 && p.pan <= 1.0, "pan in range");
        CHECK(p.gainDb <= 0.0 && p.gainDb >= -1.5, "gain trim range");
    }
    CHECK(params.front().pan < 0 && params.back().pan > 0, "seats spread L->R");
    auto again = makeCloneParams(7, 16);
    CHECK(again[3].detuneCents == params[3].detuneCents, "deterministic draws");
}

static void testStackSection() {
    const double sr = 48000;
    auto mono = testTone(static_cast<size_t>(sr / 2), 220.0, sr);
    auto st = stackSection(mono, makeCloneParams(11, 6), sr);
    CHECK(st.left.size() == mono.size(), "length preserved");
    double lp = 0, rp = 0, dd = 0;
    for (size_t i = 0; i < st.left.size(); ++i) {
        lp += st.left[i] * st.left[i];
        rp += st.right[i] * st.right[i];
        dd += std::abs(st.left[i] - st.right[i]);
    }
    CHECK(lp > 0 && rp > 0, "both channels carry signal");
    CHECK(dd > 1.0, "channels decorrelated by seating");
    CHECK(std::sqrt(lp / st.left.size()) < 1.0, "no blowup");
}

static void testSeedCount() {
    CHECK(seedCountFor(50) == 8, "min seeds");
    CHECK(seedCountFor(1000) == 16, "max seeds");
    CHECK(seedCountFor(2000) == 16, "clamped above");
    int prev = 0;
    for (int size : {50, 200, 500, 800, 1000}) {
        const int s = seedCountFor(size);
        CHECK(s >= prev, "monotonic in crowd size");
        prev = s;
    }
}

static void testCrowdParams() {
    MultitudeControls c;
    c.crowdSize = 500;
    c.sloppiness = 1.0;
    auto clones = makeCrowdParams(99, c);
    CHECK(clones.size() == 500, "crowd size honored");
    int muted = 0;
    for (const auto& p : clones) {
        CHECK(p.seedIndex >= 0 && p.seedIndex < seedCountFor(500), "seed index valid");
        CHECK(p.pitchDriftCents >= 0 && p.pitchDriftCents <= 70.0, "drift <= 70 cents");
        CHECK(p.onsetDelayMs >= 0 && p.onsetDelayMs <= 160.0, "onset <= 160 ms");
        CHECK(p.distance >= 0.0 && p.distance <= 1.0, "distance clamped");
        muted += p.muted ? 1 : 0;
    }
    CHECK(muted > 0 && muted < 200, "some (not most) clones drop words at max sloppiness");

    c.sloppiness = 0.0;
    auto tight = makeCrowdParams(99, c);
    const int mutedTight = static_cast<int>(
        std::count_if(tight.begin(), tight.end(), [](auto& p) { return p.muted; }));
    CHECK(mutedTight == 0, "no dropped words at zero sloppiness");
}

static void testDistanceCutoff() {
    CHECK(distanceCutoffHz(0.0) > 13000.0, "near = open");
    CHECK(distanceCutoffHz(1.0) < 2500.0, "far = washed");
    CHECK(distanceCutoffHz(0.3) > distanceCutoffHz(0.7), "monotonic");
}

static void testRenderCrowd() {
    const double sr = 48000;
    std::vector<std::vector<float>> seeds;
    for (int i = 0; i < 8; ++i)
        seeds.push_back(testTone(static_cast<size_t>(sr / 2), 200.0 + 10 * i, sr));
    MultitudeControls c;
    c.crowdSize = 100;
    auto crowd = renderCrowd(seeds, makeCrowdParams(5, c), sr);
    CHECK(crowd.left.size() == seeds[0].size(), "length matches seeds");
    double energy = 0;
    for (float s : crowd.left) energy += s * s;
    CHECK(energy > 0, "crowd produces signal");
    auto again = renderCrowd(seeds, makeCrowdParams(5, c), sr);
    CHECK(again.left == crowd.left, "crowd render is deterministic");
}

static double rms(const std::vector<float>& v) {
    double e = 0;
    for (float x : v) e += static_cast<double>(x) * x;
    return std::sqrt(e / static_cast<double>(std::max<size_t>(1, v.size())));
}

// Average pitch error in cents, from the total phase advance against `freq`.
static double centsOff(const std::vector<float>& x, double freq, double sr) {
    double re0 = 0, im0 = 0, total = 0, prev = 0;
    const auto win = static_cast<size_t>(sr / 10);
    size_t wins = 0;
    for (size_t w = 0; (w + 1) * win <= x.size(); ++w, ++wins) {
        re0 = im0 = 0;
        for (size_t i = w * win; i < (w + 1) * win; ++i) {
            const double p = 2 * 3.14159265358979 * freq * static_cast<double>(i) / sr;
            re0 += x[i] * std::cos(p);
            im0 -= x[i] * std::sin(p);
        }
        const double ph = std::atan2(im0, re0);
        if (w) total += std::remainder(ph - prev, 2 * 3.14159265358979);
        prev = ph;
    }
    const double hz = total / (2 * 3.14159265358979) / (static_cast<double>(wins - 1) * 0.1);
    return 1200 * std::log2((freq + hz) / freq);
}

static void testCrowdIsCentredOnPitch() {
    // Regression: every clone used to be tuned upward, so the crowd sang sharp.
    const double sr = 48000, f = 220;
    const auto seed = testTone(static_cast<size_t>(sr * 12), f, sr);
    MultitudeControls c;
    c.crowdSize = 60;
    c.sloppiness = 1;
    double sum = 0;
    int count = 0;
    for (auto p : makeCrowdParams(3, c)) {
        p.muted = false;
        p.seedIndex = 0;
        p.pan = 0;
        const auto one = renderCrowd({seed}, {p}, sr);
        const std::vector<float> mid(one.left.begin() + 24000, one.left.end() - 24000);
        sum += centsOff(mid, f, sr);
        ++count;
    }
    CHECK(std::abs(sum / count) < 1.5, "crowd averages " + std::to_string(sum / count) + " cents off");
}

static void testFormantShift() {
    // Harmonics of 200 Hz under a resonance at 1000 Hz: energy must move, pitch must not.
    const double sr = 48000;
    std::vector<float> x(48000);
    for (size_t i = 0; i < x.size(); ++i)
        for (int h = 1; h < 20; ++h)
            x[i] += static_cast<float>(0.1 * std::exp(-std::pow((h * 200 - 1000) / 400.0, 2))
                                       * std::sin(2 * 3.14159265358979 * 200 * h * static_cast<double>(i) / sr));
    const auto level = [&](const std::vector<float>& v, double hz) {
        double re = 0, im = 0;
        for (size_t i = 9600; i < 38400; ++i) {
            const double p = 2 * 3.14159265358979 * hz * static_cast<double>(i) / sr;
            re += v[i] * std::cos(p); im += v[i] * std::sin(p);
        }
        return std::hypot(re, im);
    };
    const auto up = shiftFormants(x, 0.06, sr), same = shiftFormants(x, 0.0, sr);
    CHECK(same == x, "zero shift is a bypass");
    CHECK(up.size() == x.size(), "formant shift keeps length");
    const double moved = level(up, 1400) / level(up, 600) / (level(x, 1400) / level(x, 600));
    CHECK(moved > 1.2, "resonance moves up, got " + std::to_string(moved));
    CHECK(level(up, 1000) > 20 * level(up, 1060), "pitch is unchanged");
    CHECK(rms(up) > 0.7 * rms(x) && rms(up) < 1.4 * rms(x), "level is kept");
}

static void testCrowdControlsDoSomething() {
    MultitudeControls c;
    c.crowdSize = 400;
    const auto layer = [&](double mix) {
        c.octaveMix = mix;
        const auto oct = seedOctaves(seedCountFor(c.crowdSize));
        int away = 0;
        for (const auto& p : makeCrowdParams(1, c)) away += oct[static_cast<size_t>(p.seedIndex)] != 0;
        return away;
    };
    CHECK(layer(0) == 0, "octave mix 0 = unison");
    CHECK(layer(1) > 200 && layer(0.5) > 80 && layer(0.5) < layer(1), "octave mix adds octave singers");

    const double sr = 48000;
    StereoBuffer imp;
    imp.left.assign(4800, 0.0f); imp.right.assign(4800, 0.0f);
    imp.left[0] = imp.right[0] = 1.0f;
    const auto tail = [&](double room) {
        auto b = imp;
        applyRoom(b, room, 0.5, sr);
        double e = 0;
        for (size_t i = 24000; i < b.left.size(); ++i) e += static_cast<double>(b.left[i]) * b.left[i];
        for (float v : b.left) CHECK(std::isfinite(v) && std::abs(v) < 4, "room is stable");
        return e;
    };
    CHECK(tail(1.0) > 10 * tail(0.2), "bigger room rings longer");

    StereoBuffer flat;
    flat.left.assign(96000, 1.0f); flat.right.assign(96000, 1.0f);
    const auto lead = testTone(96000, 220, sr);
    auto swelled = flat;
    applySwell(swelled, lead, 1.0, sr);
    CHECK(swelled.left[2400] < 0.4f && swelled.left[90000] > 0.9f, "swell grows into the phrase");
    auto none = flat;
    applySwell(none, lead, 0.0, sr);
    CHECK(none.left == flat.left, "swell 0 = off");
    CHECK(blendGains(0).crowd == 0 && blendGains(1).choir == 0 && blendGains(.5).choir == 1, "blend ends");
}

int main() {
    testCrowdIsCentredOnPitch();
    testFormantShift();
    testCrowdControlsDoSomething();
    testRngDeterminism();
    testCloneParamRanges();
    testStackSection();
    testSeedCount();
    testCrowdParams();
    testDistanceCutoff();
    testRenderCrowd();
    if (failures == 0) {
        std::printf("engine-dsp: all tests passed\n");
        return 0;
    }
    std::printf("engine-dsp: %d failure(s)\n", failures);
    return 1;
}
