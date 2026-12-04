#pragma once

#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sv::gui
{
using APVTS = juce::AudioProcessorValueTreeState;

// Rotary slider: drag up or right to increase (Shift for fine control),
// scroll wheel, double-click to reset, value bubble while dragging.
class DragSlider final : public juce::Slider
{
public:
    DragSlider();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    static constexpr float pixelsForFullRange = 220.0f;
    static constexpr float finePixelsForFullRange = 1600.0f;

private:
    juce::Point<float> last;
};

// A knob with its name above and value below, attached to a parameter.
class Knob final : public juce::Component
{
public:
    Knob (APVTS& state, const juce::String& paramId, const juce::String& label, const juce::String& tooltip);

    void resized() override;
    void paint (juce::Graphics&) override;
    void setBipolar (bool b) { slider.getProperties().set ("bipolar", b); }

    DragSlider slider;

private:
    juce::String label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// Titled section of the faceplate.
class Panel final : public juce::Component
{
public:
    explicit Panel (juce::String titleText) : title (std::move (titleText)) { setInterceptsMouseClicks (false, true); }
    void paint (juce::Graphics&) override;
    juce::Rectangle<int> content() const { return getLocalBounds().reduced (10).withTrimmedTop (24); }

private:
    juce::String title;
};

// On/off button attached to a bool parameter.
class ToggleChip final : public juce::TextButton
{
public:
    ToggleChip (APVTS& state, const juce::String& paramId, const juce::String& text, const juce::String& tooltip);

private:
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// A row of buttons, one per choice of a choice parameter.
class ChoiceButtons final : public juce::Component
{
public:
    ChoiceButtons (APVTS& state, const juce::String& paramId, const juce::StringArray& labels, const juce::StringArray& tooltips);
    void resized() override;
    int getSelected() const { return selected; }

private:
    void select (int index);

    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int selected = 0;
};

// Choice parameter as a drop-down.
class ChoiceBox final : public juce::ComboBox
{
public:
    ChoiceBox (APVTS& state, const juce::String& paramId, const juce::String& tooltip);

private:
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

// The five flavour buttons: snack name in big letters, what it is underneath.
class FlavourSelector final : public juce::Component
{
public:
    explicit FlavourSelector (APVTS& state);
    ~FlavourSelector() override;
    void resized() override;
    int getSelected() const { return selected; }

private:
    class FlavourButton;
    void select (int index);

    juce::OwnedArray<FlavourButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int selected = 1;
};
} // namespace sv::gui
