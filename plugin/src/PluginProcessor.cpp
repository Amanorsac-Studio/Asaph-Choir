#include "PluginProcessor.h"

#include "BinaryData.h"
#include "PluginEditor.h"

SharedLexicon::SharedLexicon() {
    words.load({BinaryData::en_lexicon_txt, static_cast<size_t>(BinaryData::en_lexicon_txtSize)});
}

#if JUCE_WINDOWS
static constexpr auto kLocalData = juce::File::windowsLocalAppData;   // not the roaming one: takes are big
#else
static constexpr auto kLocalData = juce::File::userApplicationDataDirectory;
#endif

SharedSingers::SharedSingers() {
    // The installer puts them beside the app, where only an administrator can change them: the
    // folder also holds a library this process will load.
   #if JUCE_WINDOWS
    const auto folder = juce::File::getSpecialLocation(juce::File::globalApplicationsDirectory)
                            .getChildFile("Aquarii Audio/Asaph Choir/Voices");
   #else
    const juce::File folder(juce::SystemStats::getEnvironmentVariable("ASAPH_VOICES", "/opt/asaph-choir/voices"));
   #endif
    const auto path = [](const juce::File& f) {
       #if JUCE_WINDOWS
        return std::filesystem::path(f.getFullPathName().toWideCharPointer());
       #else
        return std::filesystem::path(f.getFullPathName().toStdString());
       #endif
    };
    choir = asaph::Singers::openFolder(path(folder), whyNot);
    if (choir) choir->keepTakesIn(path(juce::File::getSpecialLocation(kLocalData).getChildFile("Aquarii Audio/Asaph Choir/Takes")));
}

AsaphProcessor::BusesProperties AsaphProcessor::buses() {
    BusesProperties p;
    for (int b = 0; b < asaph::kNumBuses; ++b)
        p = p.withOutput(asaph::kBusNames[b], juce::AudioChannelSet::stereo(), b == asaph::kMix);
    return p;
}

AsaphProcessor::AsaphProcessor() : AudioProcessor(buses()) { startTimerHz(20); }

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
    if (!project_.empty() && renderedRate_ != sampleRate) applyLocked(project_);
}

void AsaphProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    const double rate = rate_.load(std::memory_order_relaxed);
    bool playing = false, host = false;
    juce::int64 at = 0;
    double beat = 0;
    bool hasBeat = false;
    const double length = buffer.getNumSamples() / rate;
    if (auto* head = getPlayHead(); head != nullptr && wrapperType != wrapperType_Standalone) {
        if (const auto info = head->getPosition()) {
            const double bpm = info->getBpm().orFallback(0.0);
            hostTempo_.store(bpm, std::memory_order_relaxed);
            if (info->getIsPlaying()) {
                host = playing = true;
                if (const auto ppq = info->getPpqPosition(); ppq && bpm > 0) { beat = *ppq; hasBeat = true; }
                else at = info->getTimeInSamples().orFallback(0);
            }
            if (bpm > 0)
                if (const auto w = heardFifo_.write(1); w.blockSize1 > 0) heard_[static_cast<size_t>(w.startIndex1)] = {beat, bpm, length, hasBeat};
        }
    }
    hostPlaying_.store(host, std::memory_order_relaxed);
    if (!host) {
        if (const double s = seek_.exchange(-1); s >= 0) { beat = s; hasBeat = true; }
        playing = playing_.load();
        at = position_.load();
    }

    // A bounce runs faster than real time and must be right the first time, so an
    // offline render (never a live one) learns the tempo and waits for the singers.
    if (isNonRealtime()) {
        double from = static_cast<double>(at) / rate;
        {
            std::lock_guard l(projectLock_);
            followTempoLocked();
            if (hasBeat) from = plannedTempo_.seconds(beat);
        }
        service_.waitReady(from, from + 2 * length, 900000);
    }

    buffer.clear();                                     // before taking write pointers: JUCE tracks "is silent"
    asaph::Player::Outputs out{};
    for (int b = 0; b < juce::jmin(getBusCount(false), static_cast<int>(asaph::kNumBuses)); ++b) {
        if (getChannelCountOfBus(false, b) < 2) continue;
        for (int c = 0; c < 2; ++c) {
            const int ch = getChannelIndexInProcessBlockBuffer(false, b, c);
            if (ch < buffer.getNumChannels()) out[static_cast<size_t>(b)][static_cast<size_t>(c)] = buffer.getWritePointer(ch);
        }
    }
    const auto where = player_.process(at, playing, out, buffer.getNumSamples(), hasBeat ? &beat : nullptr);
    if (!host) position_ = where.position + (playing ? buffer.getNumSamples() : 0);
    shownSeconds_.store(static_cast<double>(where.position) / rate, std::memory_order_relaxed);
    shownBeat_.store(where.beat, std::memory_order_relaxed);
}

// Reads what the audio thread heard and plans again if the tempo track is not
// what the choir was rendered for.
void AsaphProcessor::followTempoLocked() {
    bool due = false;
    const auto before = follower_.map();
    const bool knew = follower_.known();
    heardFifo_.read(heardFifo_.getNumReady()).forEach([&](int i) {
        const auto& h = heard_[static_cast<size_t>(i)];
        due |= follower_.observe(h.beat, h.bpm, h.seconds, h.playing);
    });
    if (knew != follower_.known() || !(before == follower_.map())) ++tempoRevision;
    if (due && !project_.empty()) applyLocked(project_);
}

std::string AsaphProcessor::applyLocked(const std::string& json) {
    try {
        const auto score = asaph::scoreFromJson(asaph::parseJson(json));
        const double rate = rate_;
        const auto gains = asaph::busGains(score);
        for (int b = 0; b < asaph::kNumBuses; ++b) player_.setGain(b, gains[static_cast<size_t>(b)]);
        // In a DAW, the DAW is the clock.
        auto plan = asaph::planScore(score, lexicon_->words, rate, follower_.known() ? &follower_.map() : nullptr, singers_->choir);
        plannedTempo_ = plan.tempo;
        service_.setPlan(std::move(plan), plannedTempo_.seconds(shownBeat_));
        follower_.planned();
        renderedRate_ = rate;
        return {};
    } catch (const std::exception& e) {
        return e.what();
    }
}

std::string AsaphProcessor::setProject(const std::string& json) {
    std::lock_guard l(projectLock_);
    auto error = applyLocked(json);
    if (error.empty()) project_ = json;
    return error;
}

std::string AsaphProcessor::project() const { std::lock_guard l(projectLock_); return project_; }

void AsaphProcessor::timerCallback() {
    if (isNonRealtime()) return;                        // a bounce keeps its own time
    std::lock_guard l(projectLock_);
    followTempoLocked();
}

void AsaphProcessor::play(double from) {
    seek_ = juce::jlimit(0.0, 1e6, from);
    playing_ = true;
}

AsaphProcessor::Transport AsaphProcessor::transport() const {
    const bool host = hostPlaying_;
    return {host || playing_, host, shownSeconds_, shownBeat_, wrapperType == wrapperType_Standalone ? 0.0 : hostTempo_.load()};
}

void AsaphProcessor::getStateInformation(juce::MemoryBlock& dest) {
    auto p = project();
    if (const auto tempos = hostTempos(); !p.empty() && !tempos.empty()) {  // so a reopened song needs no relearning
        auto j = asaph::parseJson(p);
        j["host_tempo"] = asaph::temposToJson(tempos);
        p = j.dump();
    }
    dest.replaceAll(p.data(), p.size());
}

std::vector<asaph::TempoPoint> AsaphProcessor::hostTempos() const {
    std::lock_guard l(projectLock_);
    return follower_.known() ? follower_.map().points() : std::vector<asaph::TempoPoint>{};
}

void AsaphProcessor::setStateInformation(const void* data, int size) {
    if (data == nullptr || size <= 0 || static_cast<size_t>(size) > asaph::kMaxJsonBytes) return;
    try {
        auto j = asaph::parseJson({static_cast<const char*>(data), static_cast<size_t>(size)});
        std::vector<asaph::TempoPoint> tempos;
        if (j.is_object() && j.contains("host_tempo")) {
            tempos = asaph::temposFromJson(j["host_tempo"], asaph::TempoFollower::kMaxPoints, asaph::TempoFollower::kMinBpm, asaph::TempoFollower::kMaxBpm);
            j.erase("host_tempo");
        }
        asaph::scoreFromJson(j);                        // throws before anything has changed
        std::lock_guard l(projectLock_);
        if (!tempos.empty()) { follower_.load(std::move(tempos)); ++tempoRevision; }
        const auto text = j.dump();
        if (applyLocked(text).empty()) { project_ = text; ++projectRevision; }
    } catch (const std::exception&) {}                  // a damaged session changes nothing
}

juce::AudioProcessorEditor* AsaphProcessor::createEditor() { return new AsaphEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AsaphProcessor(); }
