#pragma once

#include "PluginProcessor.h"
#include "gui/Faceplate.h"
#include "gui/SnackLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Rack-style editor ported from the approved mockup. The faceplate is laid out
// at 960 x 600 and scaled 100-200 % (corner drag or right-click menu); the
// chosen scale is saved with the plug-in state.
class SnackVerbEditor final : public juce::AudioProcessorEditor
{
public:
    static constexpr float minScale = 1.0f, maxScale = 2.0f;
    static constexpr const char* scaleProperty = "uiScale";

    explicit SnackVerbEditor (SnackVerbProcessor&);
    ~SnackVerbEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    float getUiScale() const noexcept { return scale; }
    void setUiScale (float newScale);
    snackverb::gui::Faceplate& getFaceplate() noexcept { return faceplate; }

private:
    SnackVerbProcessor& snackProcessor;
    snackverb::gui::SnackLookAndFeel lookAndFeel;
    snackverb::gui::Faceplate faceplate;
    float scale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SnackVerbEditor)
};
