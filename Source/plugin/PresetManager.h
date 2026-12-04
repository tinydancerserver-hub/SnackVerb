#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace sv
{
// Factory presets (compiled in) and user presets (XML files in
// Documents/SnackVerb/Presets). Message thread only.
//
// A preset stores plain parameter values by ID. Loading one that lacks a
// parameter (say, one added in a later version) sets that parameter to its
// default, so old presets always load the same way.
class PresetManager
{
public:
    struct Preset
    {
        juce::String name, category;
        bool factory = false;
        juce::File file; // user presets only
        std::map<juce::String, float> values; // plain values by parameter ID
    };

    static constexpr const char* fileExtension = ".snackverb";

    explicit PresetManager (juce::AudioProcessorValueTreeState& state);

    // Mix Lock: loading a preset keeps the current Mix.
    void setMixLock (bool shouldLock) { mixLock = shouldLock; }
    bool isMixLocked() const { return mixLock; }

    const std::vector<Preset>& getPresets() const { return presets; }
    void refresh();

    bool load (int index);
    bool loadByName (const juce::String& name);
    void step (int delta); // next / previous, wrapping

    // Saves the current settings as a user preset (overwriting one of the
    // same name) and makes it current. Returns an error message, or empty.
    juce::String save (const juce::String& name, const juce::String& category);
    bool remove (int index);
    juce::String import (const juce::File& file);

    int getCurrentIndex() const { return currentIndex; }
    juce::String getCurrentName() const { return currentName; }
    bool isDirty() const;

    // Session restore: remember which preset the settings came from without
    // changing any parameter.
    void restoreCurrent (const juce::String& name);

    juce::File getUserFolder() const { return userFolder; }
    void setUserFolder (const juce::File& folder); // tests use a temp folder

    static juce::File defaultUserFolder();
    static std::optional<Preset> parse (const juce::XmlElement& xml);
    std::unique_ptr<juce::XmlElement> toXml (const juce::String& name, const juce::String& category) const;

private:
    std::map<juce::String, float> captureCurrent() const;
    void apply (const Preset& p);
    int indexOf (const juce::String& name) const;

    juce::AudioProcessorValueTreeState& apvts;
    juce::File userFolder;
    std::vector<Preset> factory;
    std::vector<Preset> presets;
    int currentIndex = -1;
    juce::String currentName;
    std::map<juce::String, float> loadedValues;
    bool mixLock = false;
};
} // namespace sv
