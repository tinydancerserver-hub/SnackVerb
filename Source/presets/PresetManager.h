#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace snackverb
{
struct PresetInfo
{
    juce::String name;
    juce::String category;
    bool isFactory = false;
    juce::File file; // empty for factory presets
};

// Factory presets are compiled into the plug-in (Presets/Factory/*.xml via
// BinaryData). User presets are XML files in Documents/SnackVerb/Presets.
// All methods are for the message thread; loading notifies the host of each
// parameter change. The current preset name is stored in the plug-in state.
class PresetManager
{
public:
    static constexpr const char* fileExtension = ".xml";
    static constexpr const char* rootTag = "SnackVerbPreset";
    static constexpr const char* factorySubfolder = "Factory";
    static constexpr int formatVersion = 1;

    explicit PresetManager (juce::AudioProcessorValueTreeState& state,
                            juce::File userPresetDirectory = defaultUserDirectory());

    static juce::File defaultUserDirectory();
    const juce::File& getUserDirectory() const noexcept { return userDirectory; }
    void setUserDirectory (const juce::File& dir) { userDirectory = dir; }

    juce::Array<PresetInfo> getFactoryPresets() const;
    // Sorted by name. Skips the Factory subfolder the installer fills, since
    // those presets are already compiled in.
    juce::Array<PresetInfo> getUserPresets() const;
    // Factory presets first, then user presets: the order used by next/previous.
    juce::Array<PresetInfo> getAllPresets() const;

    bool loadFactoryPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);
    bool loadPresetFile (const juce::File& file);
    bool loadPreset (const PresetInfo& preset);
    bool loadNext();
    bool loadPrevious();

    // Saves the current parameters as a user preset; overwrites a preset of the same name.
    juce::Result saveUserPreset (const juce::String& name);
    juce::Result savePresetFile (const juce::File& file, const juce::String& name);
    bool deleteUserPreset (const juce::String& name);
    bool userPresetExists (const juce::String& name) const;

    juce::String getCurrentPresetName() const;
    bool isCurrentPresetFactory() const;
    // True when any parameter differs from the preset as it was loaded or saved.
    bool isCurrentPresetModified() const;
    // Treats the current parameter values as the unmodified preset (after a session restore).
    void markCurrentAsClean();

    std::unique_ptr<juce::XmlElement> createPresetXml (const juce::String& name) const;
    bool applyPresetXml (const juce::XmlElement& xml);

private:
    juce::File userPresetFile (const juce::String& name) const;
    bool loadByIndexOffset (int offset);
    void setCurrentPreset (const juce::String& name, bool isFactory);

    std::vector<float> cleanValues;

    juce::AudioProcessorValueTreeState& apvts;
    juce::File userDirectory;
};
} // namespace snackverb
