// Asaph Choir plugin. The audio thread only copies rendered phrases out of
// asaph::Player; all rendering happens on RenderService's background threads.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include "commands.h"
#include "service.h"

struct SharedLexicon {                                  // one dictionary for all instances
    SharedLexicon();
    asaph::Lexicon words;
};

struct SharedSingers {                                  // one set of voices for all instances; loads on first use
    SharedSingers();
    std::shared_ptr<asaph::Singers> choir;              // null: the practice voice sings
    std::string whyNot;
};

class AsaphProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    AsaphProcessor();
    ~AsaphProcessor() override { stopTimer(); }

    void prepareToPlay(double sampleRate, int) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Asaph Choir"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // --- editor side (message thread) ---
    // Empty on success, otherwise a message to show; a bad project changes nothing.
    std::string setProject(const std::string& json);
    std::string project() const;
    std::atomic<int> projectRevision{0};                // bumped when the host loads a session
    asaph::RenderService& service() { return service_; }
    asaph::Player& player() { return player_; }
    const asaph::Lexicon& lexicon() const { return lexicon_->words; }
    const SharedSingers& singers() const { return *singers_; }
    void play(double fromBeat);
    void stop() { playing_ = false; }

    struct Transport { bool playing, host; double seconds, beat, tempo; };
    Transport transport() const;
    std::vector<asaph::TempoPoint> hostTempos() const;  // what the DAW's tempo track is known to do
    std::atomic<int> tempoRevision{0};

private:
    static BusesProperties buses();
    void timerCallback() override;
    std::string applyLocked(const std::string& json);
    void followTempoLocked();

    juce::SharedResourcePointer<SharedLexicon> lexicon_;
    juce::SharedResourcePointer<SharedSingers> singers_;
    asaph::Player player_;
    asaph::RenderService service_{player_};
    mutable std::mutex projectLock_;                    // never taken by processBlock
    std::string project_;
    double renderedRate_ = 0;
    asaph::TempoMap plannedTempo_;                      // what the current plan was made for
    asaph::TempoFollower follower_;                     // guarded by projectLock_

    // What the DAW said about each block, on its way off the audio thread.
    struct Heard { double beat, bpm, seconds; bool playing; };
    std::array<Heard, 4096> heard_{};
    juce::AbstractFifo heardFifo_{4096};

    std::atomic<double> rate_{48000}, hostTempo_{0};
    std::atomic<bool> playing_{false}, hostPlaying_{false};
    std::atomic<juce::int64> position_{0};              // samples, internal transport
    std::atomic<double> seek_{-1}, shownSeconds_{0}, shownBeat_{0};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AsaphProcessor)
};
