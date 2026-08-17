#include "ProjectState.h"

namespace asaph::plugin {

juce::String ProjectState::toJson() const {
    const juce::ScopedLock sl(lock_);
    if (score_.isVoid()) {
        // Minimal empty project matching the score schema (version 1).
        auto* obj = new juce::DynamicObject();
        obj->setProperty("version", 1);
        auto* key = new juce::DynamicObject();
        key->setProperty("tonic", "C");
        key->setProperty("mode", "major");
        obj->setProperty("key", juce::var(key));
        obj->setProperty("tempo_bpm", 72);
        obj->setProperty("chords", juce::var(juce::Array<juce::var>()));
        obj->setProperty("parts", juce::var(new juce::DynamicObject()));
        return juce::JSON::toString(juce::var(obj));
    }
    return juce::JSON::toString(score_);
}

bool ProjectState::fromJson(const juce::String& json) {
    auto parsed = juce::JSON::parse(json);
    if (!parsed.isObject() || static_cast<int>(parsed["version"]) != 1)
        return false;
    const juce::ScopedLock sl(lock_);
    score_ = parsed;
    return true;
}

void ProjectState::setScore(juce::var newScore) {
    const juce::ScopedLock sl(lock_);
    score_ = std::move(newScore);
}

} // namespace asaph::plugin
