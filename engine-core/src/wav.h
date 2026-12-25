#pragma once
#include <string>
#include "service.h"

namespace asaph {
// 24-bit PCM stereo WAV bytes.
std::string encodeWav(const dsp::StereoBuffer&, double sampleRate);
// Six full-length buffers indexed by Bus, all starting at beat 0. `gains` are
// the mixer levels; the mix is lowered as a whole if it would clip.
std::vector<dsp::StereoBuffer> mixdown(const Plan&, const std::vector<RenderService::Audio>&,
                                       const std::array<float, kNumBuses>& gains);
} // namespace asaph
