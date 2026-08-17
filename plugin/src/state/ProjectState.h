// Project model + serialization (PROJECT_BRIEF.md §2.5). The JSON here is the
// same score schema as voicelab/asaphlab/score.py — one format everywhere.
#pragma once

#include <juce_core/juce_core.h>

namespace asaph::plugin {

class ProjectState {
public:
    juce::String toJson() const;
    bool fromJson(const juce::String& json);   // false on parse/validate failure

    juce::var score() const { return score_; }
    void setScore(juce::var newScore);

private:
    juce::var score_;
    juce::CriticalSection lock_;               // message-thread + render workers only
};

} // namespace asaph::plugin
