#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui
{
// The Snack Pack palette.
namespace colours
{
inline const juce::Colour royal { 0xff2563a8 };
inline const juce::Colour royalHi { 0xff3274bd };
inline const juce::Colour royalLo { 0xff1d5193 };
inline const juce::Colour navy { 0xff1e2a5a };
inline const juce::Colour navyDeep { 0xff131b3d };
inline const juce::Colour ink { 0xff0b1029 };
inline const juce::Colour red { 0xffe1262d };
inline const juce::Colour redHi { 0xffff4a50 };
inline const juce::Colour white { 0xfff1f1f1 };
inline const juce::Colour muted { 0xff9fb0d6 };
inline const juce::Colour bass { 0xffff8a5c };
inline const juce::Colour mid { 0xfff1f1f1 };
inline const juce::Colour treble { 0xff7fd4ff };
} // namespace colours

// Embedded fonts: Luckiest Guy for titles, Fredoka for everything else.
struct Fonts
{
    static juce::Font title (float height);
    static juce::Font body (float height);
    static juce::Font bold (float height);
};

class SnackLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SnackLookAndFeel();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Font getPopupMenuFont() override;
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip, const juce::Rectangle<float>& body) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;
    void drawTooltip (juce::Graphics&, const juce::String& text, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
};
} // namespace sv::gui
