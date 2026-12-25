// The real choir: trained singers from a voice file (voicelab/export/make_voice_pack.py),
// run by ONNX Runtime on the graphics card when there is one, otherwise on the processor.
// Offline only. Without a voice file or the runtime, the app keeps its placeholder singer.
#pragma once
#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "voice.h"

namespace asaph {

struct Performance {
    double breathiness = 0.3, vibrato = 0.5, brightness = 0.5;   // the part's knobs, 0..1
    int octave = 0;                                              // congregation: sing an octave away
    double sloppiness = 0;
    std::uint64_t seed = 1;                                      // same seed, same take
};

class Singers {
public:
    // Reads the voice file's index only; the models load on first use. Null, with the reason in
    // plain words, when something is missing or damaged.
    static std::shared_ptr<Singers> open(const std::filesystem::path& voiceFile,
                                         const std::filesystem::path& runtimeLibrary, std::string& whyNot);
    // The voice file and the runtime sit in one folder.
    static std::shared_ptr<Singers> openFolder(const std::filesystem::path& folder, std::string& whyNot);
    virtual ~Singers() = default;

    // Finished performances are kept here (up to 2 GB, oldest dropped first) and never sung twice.
    virtual void keepTakesIn(const std::filesystem::path& folder) = 0;

    virtual std::uint64_t id() const = 0;                        // changes with the voices, for caches
    virtual const std::string& name() const = 0;
    virtual int count(int bus) const = 0;                        // people who can sing this part
    // "graphics card", "processor", or empty until the models have loaded.
    virtual std::string runsOn() const = 0;

    // Like renderVoice(): mono, sample 0 is kPreroll before the phrase. One phrase at a time; other
    // callers wait. Empty when `stop` was raised. Throws std::runtime_error when the models fail.
    virtual std::vector<float> sing(const std::vector<SungNote>&, int bus, int who, const Performance&,
                                    double sampleRate, const std::atomic<bool>& stop) = 0;
};

} // namespace asaph
