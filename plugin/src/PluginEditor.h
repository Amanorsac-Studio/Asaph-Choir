// Hosts the React editor in a WebView and carries messages both ways.
// Page -> C++: event "asaph" {id, type, data}.  C++ -> page: event "asaph"
// {id, data} for replies, {type:"status"|"project", data} for pushes.
#pragma once
#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"

class AsaphEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit AsaphEditor(AsaphProcessor&);
    ~AsaphEditor() override { stopTimer(); }
    void resized() override { web_.setBounds(getLocalBounds()); }
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff1b1824)); }

private:
    static juce::WebBrowserComponent::Options options(AsaphEditor&);
    static std::optional<juce::WebBrowserComponent::Resource> resource(const juce::String& path);
    void receive(const juce::var&);
    void send(const nlohmann::json&);
    void exportStems(int id);
    void saveProject(int id, const std::string& text);
    void openProject(int id);
    void timerCallback() override;

    AsaphProcessor& processor_;
    int seenRevision_;
    int seenTempo_ = -1;
    bool ready_ = false;
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::ThreadPool files_{1};                         // disk writes, off the message thread
    juce::WebBrowserComponent web_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AsaphEditor)
};
