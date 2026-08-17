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
        CHECK(std::abs(p.detuneCents) <= 18.0, "detune within +/-18 cents");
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

int main() {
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
