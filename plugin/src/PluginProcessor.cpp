#include "PluginProcessor.h"

#include "BinaryData.h"
#include "PluginEditor.h"

SharedLexicon::SharedLexicon() {
    words.load({BinaryData::en_lexicon_txt, static_cast<size_t>(BinaryData::en_lexicon_txtSize)});
}

AsaphProcessor::BusesProperties AsaphProcessor::buses() {
    BusesProperties p;
    for (int b = 0; b < asaph::kNumBuses; ++b)
        p = p.withOutput(asaph::kBusNames[b], juce::AudioChannelSet::stereo(), b == asaph::kMix);
    return p;
}

AsaphProcessor::AsaphProcessor() : AudioProcessor(buses()) { startTimerHz(8); }

bool AsaphProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (const auto& set : l.outputBuses)
        if (!set.isDisabled() && set != juce::AudioChannelSet::stereo()) return false;
    return true;
}

void AsaphProcessor::prepareToPlay(double sampleRate, int) {
    const double before = rate_.exchange(sampleRate);
    if (before > 0) position_ = static_cast<juce::int64>(static_cast<double>(position_.load()) * sampleRate / before);
    player_.prepare(sampleRate);
    std::lock_guard l(projectLock_);
    if (!project_.empty() && renderedRate_ != sampleRate) apply(project_);
}

void AsaphProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    // A bounce runs faster than real time and must contain every phrase, so an
    // offline render (never a live one) is allowed to wait for the workers.
    if (isNonRealtime()) service_.waitIdle(120000);

    const double rate = rate_.load(std::memory_order_relaxed);
    bool playing = false, host = false;
    juce::int64 at = 0;
    if (auto* head = getPlayHead(); head != nullptr && wrapperType != wrapperType_Standalone) {
        if (const auto info = head->getPosition()) {
            const double bpm = info->getBpm().orFallback(0.0);
            hostTempo_.store(bpm, std::memory_order_relaxed);
            if (info->getIsPlaying()) {
                host = playing = true;
                if (const auto ppq = info->getPpqPosition(); ppq && bpm > 0) at = static_cast<juce::int64>(std::llround(*ppq * 60.0 / bpm * rate));
                else at = info->getTimeInSamples().orFallback(0);
            }
        }
    }
    hostPlaying_.store(host, std::memory_order_relaxed);
    if (!host) {
        if (const auto s = seek_.exchange(-1); s >= 0) position_ = s;
        playing = playing_.load();
        at = position_.load();
        if (playing) position_ = at + buffer.getNumSamples();
    }
    shown_.store(at, std::memory_order_relaxed);

    buffer.clear();                                     // before taking write pointers: JUCE tracks "is silent"
    asaph::Player::Outputs out{};
    for (int b = 0; b < juce::jmin(getBusCount(false), static_cast<int>(asaph::kNumBuses)); ++b) {
        if (getChannelCountOfBus(false, b) < 2) continue;
        for (int c = 0; c < 2; ++c) {
            const int ch = getChannelIndexInProcessBlockBuffer(false, b, c);
            if (ch < buffer.getNumChannels()) out[static_cast<size_t>(b)][static_cast<size_t>(c)] = buffer.getWritePointer(ch);
        }
    }
    player_.process(at, playing, out, buffer.getNumSamples());
}

std::string AsaphProcessor::apply(const std::string& json) {
    try {
        auto score = asaph::scoreFromJson(asaph::parseJson(json));
        if (const double t = hostTempo_; t >= 30 && t <= 240) score.tempo = t;  // the DAW is the clock
        const double rate = rate_;
        const auto gains = asaph::busGains(score);
        for (int b = 0; b < asaph::kNumBuses; ++b) player_.setGain(b, gains[static_cast<size_t>(b)]);
        service_.setPlan(asaph::planScore(score, lexicon_->words, rate), static_cast<double>(shown_.load()) / rate);
        renderedRate_ = rate;
        renderedTempo_ = score.tempo;
        return {};
    } catch (const std::exception& e) {
        return e.what();
    }
}

std::string AsaphProcessor::setProject(const std::string& json) {
    std::lock_guard l(projectLock_);
    auto error = apply(json);
    if (error.empty()) project_ = json;
    return error;
}

std::string AsaphProcessor::project() const { std::lock_guard l(projectLock_); return project_; }

void AsaphProcessor::timerCallback() {
    const double t = hostTempo_;
    if (t < 30 || t > 240) return;
    std::lock_guard l(projectLock_);
    if (!project_.empty() && std::abs(t - renderedTempo_) > 1e-4) apply(project_);
}

void AsaphProcessor::play(double from) {
    seek_ = static_cast<juce::int64>(juce::jmax(0.0, from) * rate_);
    playing_ = true;
}

AsaphProcessor::Transport AsaphProcessor::transport() const {
    const bool host = hostPlaying_;
    return {host || playing_, host, static_cast<double>(shown_.load()) / rate_, wrapperType == wrapperType_Standalone ? 0.0 : hostTempo_.load()};
}

void AsaphProcessor::getStateInformation(juce::MemoryBlock& dest) {
    const auto p = project();
    dest.replaceAll(p.data(), p.size());
}

void AsaphProcessor::setStateInformation(const void* data, int size) {
    if (data == nullptr || size <= 0 || static_cast<size_t>(size) > asaph::kMaxJsonBytes) return;
    if (setProject({static_cast<const char*>(data), static_cast<size_t>(size)}).empty()) ++projectRevision;
}

juce::AudioProcessorEditor* AsaphProcessor::createEditor() { return new AsaphEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AsaphProcessor(); }
