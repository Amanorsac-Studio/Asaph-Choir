#include "PluginProcessor.h"

namespace asaph::plugin {

namespace {

juce::AudioProcessor::BusesProperties makeBuses() {
    // Multi-out (§2.4): Mix + S/A/T/B/Congregation stems.
    return juce::AudioProcessor::BusesProperties()
        .withOutput("Mix", juce::AudioChannelSet::stereo(), true)
        .withOutput("Soprano", juce::AudioChannelSet::stereo(), false)
        .withOutput("Alto", juce::AudioChannelSet::stereo(), false)
        .withOutput("Tenor", juce::AudioChannelSet::stereo(), false)
        .withOutput("Bass", juce::AudioChannelSet::stereo(), false)
        .withOutput("Congregation", juce::AudioChannelSet::stereo(), false);
}

} // namespace

AsaphChoirProcessor::AsaphChoirProcessor() : juce::AudioProcessor(makeBuses()) {}

void AsaphChoirProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/) {
    sampleRate_ = sampleRate;
    // Preallocate the playback table here (message/prepare thread) so the
    // audio thread never allocates.
}

bool AsaphChoirProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    for (int i = 0; i < layouts.outputBuses.size(); ++i) {
        const auto& set = layouts.outputBuses.getReference(i);
        if (!set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void AsaphChoirProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                       juce::MidiBuffer& /*midi*/) {
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    // Phase 3/4 implementation plan (kept out of this scaffold commit):
    //  1. Drain publishFifo_ into the preallocated playback table (pointer swaps).
    //  2. Read host position via getPlayHead()->getPosition().
    //  3. For each active phrase overlapping this block, copy its samples to the
    //     phrase's bus at the sample-accurate offset, with 10–30 ms crossfades
    //     at phrase boundaries (§5.1).
    //  4. Not-yet-rendered regions stay silent; UI shows the rendering badge.
}

void AsaphChoirProcessor::getStateInformation(juce::MemoryBlock& dest) {
    const auto json = projectState_.toJson();
    dest.replaceAll(json.toRawUTF8(), json.getNumBytesAsUTF8());
}

void AsaphChoirProcessor::setStateInformation(const void* data, int sizeInBytes) {
    projectState_.fromJson(juce::String::fromUTF8(
        static_cast<const char*>(data), sizeInBytes));
}

juce::AudioProcessorEditor* AsaphChoirProcessor::createEditor() {
    // Phase 3: juce::WebBrowserComponent hosting ui/ (React) via the JSON bridge.
    return new juce::GenericAudioProcessorEditor(*this);
}

} // namespace asaph::plugin

// JUCE plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new asaph::plugin::AsaphChoirProcessor();
}
