#pragma once

#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Placeholder until the rack-style GUI lands (milestone 4): JUCE's generic
// editor exposes every parameter so the plug-in is usable in a host today.
class SnackVerbEditor final : public juce::AudioProcessorEditor
{
public:
    explicit SnackVerbEditor (SnackVerbProcessor&);

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::GenericAudioProcessorEditor generic;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SnackVerbEditor)
};
