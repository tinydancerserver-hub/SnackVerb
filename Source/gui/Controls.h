#pragma once

#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace snackverb::gui
{
// Rotary slider with the mockup's drag feel: up/right increases, 220 px for the
// full range, Shift for fine control (2000 px). Double-click resets to default.
class FineSlider final : public juce::Slider
{
public:
    FineSlider();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    juce::Point<float> lastPos;
    double dragProportion = 0.0;
};

// Knob, engraved label and value readout, attached to one APVTS parameter.
class Knob final : public juce::Component
{
public:
    enum class Size { large, small, extraSmall };

    Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& label, Size);

    void paint (juce::Graphics&) override;
    void resized() override;
    void enablementChanged() override { setAlpha (isEnabled() ? 1.0f : 0.4f); }

    static int diameterFor (Size);
    static int heightFor (Size);
    static int widthFor (Size);
    juce::Slider& getSlider() noexcept { return slider; }
    // The value bubble shown while dragging is added to this component so it scales with the editor.
    void setPopupParent (juce::Component* parent) { slider.setPopupDisplayEnabled (true, false, parent); }

private:
    juce::String label;
    Size size;
    FineSlider slider;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

// White hardware push button ("SAVE", "LOAD", arrows); `primary` is the red variant.
class HwButton final : public juce::Button
{
public:
    enum class Icon { none, previous, next, close };
    explicit HwButton (const juce::String& text, bool primary = false, Icon icon = Icon::none);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool primary;
    Icon icon;
};

// Rounded selector button with an optional LED, as used for Quality, Reverse
// mode and the window divisions.
class LedButton final : public juce::Button
{
public:
    enum class Style { toggle, mode, sync };
    LedButton (const juce::String& text, Style);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Style style;
};

// A row of LedButtons bound to an AudioParameterChoice.
class ChoiceButtons final : public juce::Component
{
public:
    ChoiceButtons (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::StringArray& labels,
                   LedButton::Style, float gap);
    void resized() override;
    void paint (juce::Graphics&) override;
    int getSelectedIndex() const noexcept { return selected; }
    void setButtonTooltips (const juce::StringArray& tips);

private:
    void update (float value);

    LedButton::Style style;
    float gap;
    juce::OwnedArray<LedButton> buttons;
    juce::ParameterAttachment attachment;
    int selected = 0;
};

// The five window buttons (1/8, 1/4, 1/2, 1 Bar, MS) spanning two parameters:
// a division picks sync on + that division, MS turns sync off.
class WindowSelector final : public juce::Component
{
public:
    explicit WindowSelector (juce::AudioProcessorValueTreeState&);
    void resized() override;
    bool isMsMode() const noexcept { return ! sync; }
    void setButtonTooltip (const juce::String& tip);

private:
    void refresh();

    juce::OwnedArray<LedButton> buttons;
    juce::ParameterAttachment syncAttachment, divisionAttachment;
    bool sync = true;
    int division = 1;
};
} // namespace snackverb::gui
