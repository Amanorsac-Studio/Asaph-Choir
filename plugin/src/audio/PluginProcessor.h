// Asaph Choir plugin processor — playback-only audio path (PROJECT_BRIEF.md §5.1).
//
// LAW (working agreement §3.4): processBlock does no allocation, no locks,
// no file I/O, no logging. It only copies from pre-rendered buffers published
// by the render service through lock-free structures.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "../state/ProjectState.h"

namespace asaph::plugin {

// A phrase buffer published by the render service. Immutable once published;
// the audio thread only ever reads `samples` between [startSample, endSample).
struct PublishedPhrase {
    juce::int64 startSample = 0;                 // project-timeline position
    juce::AudioBuffer<float> samples;            // stereo, pre-rendered
    int busIndex = 0;                            // S/A/T/B/Congregation
};

class AsaphChoirProcessor : public juce::AudioProcessor {
public:
    AsaphChoirProcessor();

    // juce::AudioProcessor
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Asaph Choir"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    // Full project JSON in the state chunk (§2.5); cache rebuilt on demand.
    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    ProjectState& projectState() { return projectState_; }

private:
    ProjectState projectState_;

    // Lock-free handoff: render workers push, audio thread drains into its own
    // (audio-thread-owned, preallocated) playback table.
    juce::AbstractFifo publishFifo_{64};
    std::array<PublishedPhrase*, 64> publishSlots_{};

    double sampleRate_ = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AsaphChoirProcessor)
};

} // namespace asaph::plugin
