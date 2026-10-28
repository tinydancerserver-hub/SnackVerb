#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Colours, fonts and small drawing helpers shared by the editor. Values come
// from the approved browser mockup (mockup/src/index.css).
namespace snackverb::gui
{
namespace colours
{
inline const juce::Colour royal { 0xff2563a8 };
inline const juce::Colour royalHi { 0xff3274bd };
inline const juce::Colour royalLo { 0xff1d5193 };
inline const juce::Colour navy { 0xff1e2a5a };
inline const juce::Colour navyDeep { 0xff131b3d };
inline const juce::Colour panelTop { 0xff2a3a78 };
inline const juce::Colour red { 0xffe1262d };
inline const juce::Colour redHi { 0xffff4a50 };
inline const juce::Colour white { 0xfff1f1f1 };
inline const juce::Colour ink { 0xff0a0f24 };
inline const juce::Colour lcdTop { 0xff0b1433 };
inline const juce::Colour lcdBottom { 0xff050a1c };
inline const juce::Colour lcdText { 0xff9cc0ff };
inline const juce::Colour readout { 0xffbcd6ff };
inline const juce::Colour glow { 0xff4f8fe8 };
} // namespace colours

// Embedded typefaces (Luckiest Guy for display text, Fredoka for everything else).
class Fonts
{
public:
    Fonts();

    // `size` is the CSS font-size in px (em size), `tracking` the CSS letter-spacing in px.
    juce::Font display (float size, float tracking = 0.0f) const;
    juce::Font body (float size, bool semiBold = true, float tracking = 0.0f) const;

    static const Fonts& get();

private:
    juce::Typeface::Ptr luckiest, fredokaMedium, fredokaSemiBold;
};

void drawScrew (juce::Graphics& g, juce::Point<float> centre, bool light = false);
void drawPanel (juce::Graphics& g, juce::Rectangle<float> bounds, const juce::String& title);
void drawLcd (juce::Graphics& g, juce::Rectangle<float> bounds, float glowAlpha = 0.25f);
void drawLed (juce::Graphics& g, juce::Point<float> centre, bool on);
void drawGlowRect (juce::Graphics& g, juce::Rectangle<float> r, float corner, juce::Colour c, float spread, float alpha);
// Text with a 1px drop shadow, used for engraved panel labels.
void drawShadowedText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, const juce::Font& font,
                       juce::Justification just, juce::Colour colour, juce::Colour shadow, float dy = 1.0f);
} // namespace snackverb::gui
