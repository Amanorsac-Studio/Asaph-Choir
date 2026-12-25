#include "ensemble.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace asaph::dsp {

Rng::Rng(std::uint64_t seed) : state_(seed) {
    // splitmix64 scramble so nearby seeds diverge immediately
    state_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    state_ = z ^ (z >> 31);
    if (state_ == 0) state_ = 0x1234567890ABCDEFULL;
}

std::uint64_t Rng::next() {
    std::uint64_t x = state_;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return state_ = x;
}

double Rng::uniform(double lo, double hi) {
    const double u = static_cast<double>(next() >> 11) / 9007199254740992.0; // 2^53
    return lo + u * (hi - lo);
}

std::vector<CloneParams> makeCloneParams(std::uint64_t partSeed, int count) {
    std::vector<CloneParams> out;
    out.reserve(static_cast<size_t>(std::max(0, count)));
    Rng rng(partSeed);
    for (int i = 0; i < count; ++i) {
        CloneParams p;
        p.detuneCents = rng.uniform(5.0, 18.0);
        p.driftHz = rng.uniform(0.15, 0.5);
        p.driftPhase = rng.uniform(0.0, 6.283185307179586);
        p.onsetMs = rng.uniform(-40.0, 40.0);
        p.formantShift = rng.uniform(-0.03, 0.03);
        p.vibratoRateJitter = rng.uniform(-0.6, 0.6);
        p.pan = -1.0 + 2.0 * (i + 0.5) / count;    // seats spread across the width
        p.gainDb = rng.uniform(-1.5, 0.0);
        out.push_back(p);
    }
    return out;
}

namespace {

constexpr double kTwoPi = 6.283185307179586;

void fft(std::vector<std::complex<float>>& a, bool inverse) {
    const size_t n = a.size();
    static thread_local std::vector<std::complex<float>> tw;
    if (tw.size() != n / 2) {
        tw.resize(n / 2);
        for (size_t i = 0; i < n / 2; ++i)
            tw[i] = std::polar(1.0f, static_cast<float>(-kTwoPi * static_cast<double>(i) / static_cast<double>(n)));
    }
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const size_t step = n / len, half = len / 2;
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < half; ++k) {
                const auto w = inverse ? std::conj(tw[k * step]) : tw[k * step];
                const auto x = a[i + k + half];
                const std::complex<float> v{x.real() * w.real() - x.imag() * w.imag(),
                                            x.real() * w.imag() + x.imag() * w.real()};
                a[i + k + half] = a[i + k] - v;
                a[i + k] += v;
            }
    }
}

} // namespace

double Wander::offsetSamples(double i, double sr) const {
    const double t = i / sr, ln = 0.6931471805599453 / 1200.0;
    const double w = kTwoPi * hz, w2 = w * 1.618, v = kTwoPi * vibHz;
    return sr * ln * (cents * (0.65 / w * std::sin(w * t + phase) + 0.35 / w2 * std::sin(w2 * t + 2.1 * phase))
                      + (vibCents != 0 ? vibCents / v * std::sin(v * t + vibPhase) : 0.0));
}

void addWandering(const std::vector<float>& in, const Wander& w, double delay,
                  double gl, double gr, StereoBuffer& out, double sr) {
    constexpr size_t kBlock = 64;
    const size_t n = out.left.size();
    const auto last = static_cast<double>(in.size()) - 2.0;
    if (last <= 0) return;
    const auto l = static_cast<float>(gl), r = static_cast<float>(gr);
    double pos = w.offsetSamples(0, sr) - delay;
    for (size_t i = 0; i < n; i += kBlock) {
        const size_t e = std::min(n, i + kBlock);
        const double next = static_cast<double>(e) + w.offsetSamples(static_cast<double>(e), sr) - delay;
        const double inc = (next - pos) / static_cast<double>(e - i);
        if (pos >= 0 && next < last) {
            double p = pos;
            for (size_t k = i; k < e; ++k, p += inc) {
                const auto j = static_cast<size_t>(p);
                const float f = static_cast<float>(p - static_cast<double>(j));
                const float v = in[j] + (in[j + 1] - in[j]) * f;
                out.left[k] += v * l;
                out.right[k] += v * r;
            }
        }
        pos = next;
    }
}

std::vector<float> shiftFormants(const std::vector<float>& in, double shift, double sr) {
    if (std::abs(shift) < 1e-4 || in.empty()) return in;
    constexpr size_t N = 2048, H = N / 4;
    static const std::vector<float> win = [] {
        std::vector<float> w(N);
        for (size_t i = 0; i < N; ++i)
            w[i] = static_cast<float>(std::sqrt(0.5 - 0.5 * std::cos(kTwoPi * static_cast<double>(i) / N)));
        return w;
    }();
    // The envelope window must span at least one harmonic of a high soprano.
    const auto half = static_cast<size_t>(std::max(4.0, 230.0 / (sr / N)));
    const double ratio = 1.0 / (1.0 + shift);
    std::vector<float> out(in.size() + 2 * N, 0.0f);
    std::vector<std::complex<float>> z(N);
    std::vector<double> sum(N / 2 + 2), env(N / 2 + 1);
    const auto at = [&](long i) { return i >= 0 && i < static_cast<long>(in.size()) ? in[static_cast<size_t>(i)] : 0.0f; };
    // Two overlapping frames share one complex FFT: the gain is real and even.
    for (long start = -static_cast<long>(N); start < static_cast<long>(in.size()); start += 2 * static_cast<long>(H)) {
        for (size_t i = 0; i < N; ++i)
            z[i] = {at(start + static_cast<long>(i)) * win[i], at(start + static_cast<long>(H + i)) * win[i]};
        fft(z, false);
        sum[0] = 0;
        for (size_t k = 0; k <= N / 2; ++k)
            sum[k + 1] = sum[k] + std::norm(z[k]) + std::norm(z[(N - k) % N]);
        for (size_t k = 0; k <= N / 2; ++k) {
            const size_t a = k > half ? k - half : 0, b = std::min(N / 2, k + half);
            env[k] = (sum[b + 1] - sum[a]) / static_cast<double>(b - a + 1);
        }
        for (size_t k = 0; k <= N / 2; ++k) sum[k + 1] = sum[k] + env[k];   // second pass: a
        for (size_t k = 0; k <= N / 2; ++k) {                              // triangle, not a box
            const size_t a = k > half ? k - half : 0, b = std::min(N / 2, k + half);
            env[k] = (sum[b + 1] - sum[a]) / static_cast<double>(b - a + 1) + 1e-12;
        }
        for (size_t k = 0; k <= N / 2; ++k) {
            const double src = std::min(static_cast<double>(k) * ratio, N / 2 - 1.0);
            const auto j = static_cast<size_t>(src);
            const double e = env[j] + (env[j + 1] - env[j]) * (src - static_cast<double>(j));
            const auto g = static_cast<float>(std::clamp(std::sqrt(e / env[k]), 0.25, 4.0));
            z[k] *= g;
            if (k && k < N / 2) z[N - k] *= g;
        }
        fft(z, true);
        const float norm = 1.0f / (2.0f * static_cast<float>(N));   // window overlap sums to 2
        for (size_t i = 0; i < N; ++i) {
            const long o = start + static_cast<long>(N + i);
            if (o < static_cast<long>(out.size())) out[static_cast<size_t>(o)] += z[i].real() * win[i] * norm;
            if (o + static_cast<long>(H) < static_cast<long>(out.size()))
                out[static_cast<size_t>(o) + H] += z[i].imag() * win[i] * norm;
        }
    }
    return {out.begin() + N, out.begin() + static_cast<long>(N + in.size())};
}

StereoBuffer stackSection(const std::vector<std::vector<float>>& voices,
                          const std::vector<CloneParams>& clones, double sr, double width) {
    StereoBuffer out;
    if (voices.empty() || voices[0].empty()) return out;
    const size_t n = voices[0].size();
    out.left.assign(n, 0.0f);
    out.right.assign(n, 0.0f);
    if (clones.empty()) return out;
    const double norm = 1.0 / std::sqrt(static_cast<double>(clones.size()));
    const bool solo = clones.size() == 1;                  // one singer: leave the take alone
    for (size_t i = 0; i < clones.size(); ++i) {
        const auto& c = clones[i];
        const auto shifted = shiftFormants(voices[i % voices.size()], solo ? 0.0 : c.formantShift, sr);
        const double g = std::pow(10.0, c.gainDb / 20.0) * norm, pan = c.pan * width;
        Wander w;
        if (!solo) w = {c.detuneCents, c.driftHz, c.driftPhase, 4.0, 5.3 + c.vibratoRateJitter, c.driftPhase * 1.7};
        addWandering(shifted, w, solo ? 0.0 : c.onsetMs / 1000.0 * sr,
                     g * std::sqrt((1.0 - pan) / 2.0), g * std::sqrt((1.0 + pan) / 2.0), out, sr);
    }
    return out;
}

StereoBuffer stackSection(const std::vector<float>& mono,
                          const std::vector<CloneParams>& clones, double sr) {
    return stackSection(std::vector<std::vector<float>>{mono}, clones, sr);
}

} // namespace asaph::dsp
