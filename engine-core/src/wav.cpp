#include "wav.h"

#include <algorithm>
#include <cmath>

namespace asaph {

std::string encodeWav(const dsp::StereoBuffer& b, double sampleRate) {
    const auto n = static_cast<std::uint32_t>(b.left.size());
    std::string s;
    s.reserve(44 + n * 6u);
    const auto put = [&](std::uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) s.push_back(static_cast<char>(v >> (8 * i))); };
    const auto rate = static_cast<std::uint32_t>(std::lround(sampleRate));
    s += "RIFF"; put(36 + n * 6, 4); s += "WAVEfmt "; put(16, 4); put(1, 2); put(2, 2);
    put(rate, 4); put(rate * 6, 4); put(6, 2); put(24, 2); s += "data"; put(n * 6, 4);
    for (size_t i = 0; i < n; ++i)
        for (float v : {b.left[i], b.right[i]})
            put(static_cast<std::uint32_t>(std::lround(std::clamp(v, -1.f, 1.f) * 8388607.0f)), 3);
    return s;
}

std::vector<dsp::StereoBuffer> mixdown(const Plan& plan, const std::vector<RenderService::Audio>& audio,
                                       const std::array<float, kNumBuses>& gains) {
    size_t length = 0;
    const auto startOf = [](const PhraseJob& p) { return std::llround((p.startSeconds - kPreroll) * p.sampleRate); };
    for (size_t i = 0; i < audio.size(); ++i)
        if (audio[i]) length = std::max(length, static_cast<size_t>(std::max(0LL, startOf(plan.phrases[i]) + static_cast<long long>(audio[i]->left.size()))));
    std::vector<dsp::StereoBuffer> out(kNumBuses);
    for (auto& b : out) { b.left.assign(length, 0.f); b.right.assign(length, 0.f); }
    for (size_t i = 0; i < audio.size(); ++i) {
        if (!audio[i]) continue;
        const long long at = startOf(plan.phrases[i]);
        const auto bus = static_cast<size_t>(plan.phrases[i].bus);
        for (size_t k = static_cast<size_t>(std::max(0LL, -at)); k < audio[i]->left.size(); ++k) {
            const auto t = static_cast<size_t>(at + static_cast<long long>(k));
            const float l = audio[i]->left[k] * gains[bus], r = audio[i]->right[k] * gains[bus];
            out[bus].left[t] += l; out[bus].right[t] += r;
            out[kMix].left[t] += l * gains[kMix]; out[kMix].right[t] += r * gains[kMix];
        }
    }
    float peak = 0;
    for (size_t i = 0; i < length; ++i) peak = std::max({peak, std::abs(out[kMix].left[i]), std::abs(out[kMix].right[i])});
    if (peak > 0.98f)
        for (auto* ch : {&out[kMix].left, &out[kMix].right}) for (float& v : *ch) v *= 0.98f / peak;
    return out;
}

} // namespace asaph
