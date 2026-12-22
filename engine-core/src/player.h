// Real-time playback of rendered phrases. process() runs on the audio thread:
// no allocation, no locks, no I/O. New timelines arrive through one atomic
// pointer; replaced ones go back through a ring and are freed by the publisher.
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "renderer.h"

namespace asaph {

struct Clip {
    std::int64_t start = 0;                                     // timeline sample of audio[0]
    int bus = kSoprano;
    std::shared_ptr<const dsp::StereoBuffer> audio;
    std::int64_t end() const { return start + static_cast<std::int64_t>(audio->left.size()); }
};

struct Timeline {
    std::vector<Clip> clips;
    TempoMap tempo;                                             // travels with the audio that was made for it
    double rate = 48000;
    std::int64_t sampleAt(double beat) const noexcept { return std::llround(tempo.seconds(beat) * rate); }
    double beatAt(std::int64_t sample) const noexcept { return tempo.beats(static_cast<double>(sample) / rate); }
};

class Player {
public:
    ~Player();

    // --- any one non-audio thread at a time ---
    void publish(std::unique_ptr<Timeline>);
    void collect();                                             // frees retired timelines
    void setGain(int bus, float gain) { gain_[static_cast<size_t>(bus)].store(gain); }
    void prepare(double sampleRate);

    // --- audio thread ---
    // out[bus][0..1]; a null channel pointer means that bus is not connected.
    using Outputs = std::array<std::array<float*, 2>, kNumBuses>;
    struct Where { std::int64_t position; double beat; };
    // With `beat` (the DAW's own position) `position` is ignored. Returns where
    // this block starts, which moves when a new tempo arrives: the beat is kept.
    Where process(std::int64_t position, bool playing, const Outputs&, int samples, const double* beat = nullptr) noexcept;

    float peak(int bus) { return peak_[static_cast<size_t>(bus)].exchange(0.0f); }

private:
    bool take() noexcept;
    void render(const Timeline&, std::int64_t pos, int offset, int n, const Outputs&, float from, float to) noexcept;

    std::atomic<Timeline*> pending_{nullptr};
    Timeline* current_ = nullptr;                               // audio thread only
    Timeline* fading_ = nullptr;
    int fadeLeft_ = 0, fadeLen_ = 960;
    std::int64_t expected_ = -1, fadePos_ = 0;                  // fading_ keeps its own position
    float transport_ = 0;
    std::array<Timeline*, 16> retired_{};
    std::atomic<unsigned> retireWrite_{0}, retireRead_{0};
    std::array<std::atomic<float>, kNumBuses> gain_{1.f, 1.f, 1.f, 1.f, 1.f, 1.f};
    std::array<float, kNumBuses> smooth_{1.f, 1.f, 1.f, 1.f, 1.f, 1.f};
    std::array<std::atomic<float>, kNumBuses> peak_{};
};

} // namespace asaph
