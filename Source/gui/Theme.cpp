#include "Theme.h"

#include <SnackAssets.h>

namespace snackverb::gui
{
Fonts::Fonts()
{
    luckiest = juce::Typeface::createSystemTypefaceFor (SnackAssets::LuckiestGuyRegular_ttf, SnackAssets::LuckiestGuyRegular_ttfSize);
    fredokaMedium = juce::Typeface::createSystemTypefaceFor (SnackAssets::FredokaMedium_ttf, SnackAssets::FredokaMedium_ttfSize);
    fredokaSemiBold = juce::Typeface::createSystemTypefaceFor (SnackAssets::FredokaSemiBold_ttf, SnackAssets::FredokaSemiBold_ttfSize);
}

const Fonts& Fonts::get()
{
    // The editor's LookAndFeel holds a SharedResourcePointer, which keeps this
    // instance alive while any GUI exists and frees it before JUCE shuts down.
    juce::SharedResourcePointer<Fonts> fonts;
    jassert (fonts.getReferenceCount() > 1);
    return *fonts;
}

namespace
{
juce::Font make (const juce::Typeface::Ptr& tf, float size, float tracking)
{
    juce::Font f { juce::FontOptions (tf).withPointHeight (size) };
    if (tracking > 0.0f)
        f.setExtraKerningFactor (tracking / size);
    return f;
}
} // namespace

juce::Font Fonts::display (float size, float tracking) const { return make (luckiest, size, tracking); }

juce::Font Fonts::body (float size, bool semiBold, float tracking) const
{
    return make (semiBold ? fredokaSemiBold : fredokaMedium, size, tracking);
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, bool light)
{
    const auto r = juce::Rectangle<float> (12.0f, 12.0f).withCentre (c);
    g.setColour (light ? juce::Colour (0xffe4e8f0) : juce::Colour (0xffb8bfcf));
    g.fillEllipse (r);
    g.setColour (colours::ink);
    g.drawEllipse (r, 1.0f);
    g.setColour (juce::Colour (0xff3b425a));
    g.drawLine ({ c.translated (-3.5f, -2.0f), c.translated (3.5f, 2.0f) }, 1.6f);
}

void drawGlowRect (juce::Graphics& g, juce::Rectangle<float> r, float corner, juce::Colour c, float spread, float alpha)
{
    constexpr int steps = 4;
    for (int i = steps; i > 0; --i)
    {
        const auto grow = spread * static_cast<float> (i) / steps;
        g.setColour (c.withAlpha (alpha / steps));
        g.fillRoundedRectangle (r.expanded (grow), corner + grow);
    }
}

void drawShadowedText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, const juce::Font& font,
                       juce::Justification just, juce::Colour colour, juce::Colour shadow, float dy)
{
    g.setFont (font);
    g.setColour (shadow);
    g.drawText (text, area.translated (0.0f, dy), just, false);
    g.setColour (colour);
    g.drawText (text, area, just, false);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> b, const juce::String& title)
{
    // Outer bevel: light line below, dark above.
    g.setColour (juce::Colours::white.withAlpha (0.15f));
    g.fillRoundedRectangle (b.translated (0.0f, 2.0f), 10.0f);
    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.fillRoundedRectangle (b.translated (0.0f, -1.0f), 10.0f);

    g.setGradientFill (juce::ColourGradient::vertical (colours::panelTop, b.getY(), colours::navy, b.getBottom()));
    g.fillRoundedRectangle (b, 10.0f);

    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawHorizontalLine (juce::roundToInt (b.getY()) + 1, b.getX() + 8.0f, b.getRight() - 8.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (b.getX() + 8.0f, b.getBottom() - 2.0f, b.getWidth() - 16.0f, 2.0f);

    for (auto p : { juce::Point<float> (b.getX() + 13.0f, b.getY() + 13.0f), juce::Point<float> (b.getRight() - 13.0f, b.getY() + 13.0f),
                    juce::Point<float> (b.getX() + 13.0f, b.getBottom() - 13.0f), juce::Point<float> (b.getRight() - 13.0f, b.getBottom() - 13.0f) })
        drawScrew (g, p);

    if (title.isNotEmpty())
    {
        const auto area = juce::Rectangle<float> (b.getX(), b.getY() + 4.0f, b.getWidth(), 22.0f);
        auto font = Fonts::get().display (17.0f, 2.0f);
        g.setFont (font);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawText (title, area.translated (0.0f, -1.0f), juce::Justification::centred, false);
        g.setColour (colours::white);
        g.drawText (title, area, juce::Justification::centred, false);
    }
}

void drawLcd (juce::Graphics& g, juce::Rectangle<float> b, float glowAlpha)
{
    g.setGradientFill (juce::ColourGradient::vertical (colours::lcdTop, b.getY(), colours::lcdBottom, b.getBottom()));
    g.fillRoundedRectangle (b, 6.0f);
    // Inner glow approximated with a few inset strokes.
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (colours::glow.withAlpha (glowAlpha * (0.5f - 0.1f * static_cast<float> (i))));
        g.drawRoundedRectangle (b.reduced (1.5f + 2.0f * static_cast<float> (i)), 5.0f, 2.0f);
    }
    g.setColour (colours::ink);
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
}

void drawLed (juce::Graphics& g, juce::Point<float> c, bool on)
{
    const auto r = juce::Rectangle<float> (7.0f, 7.0f).withCentre (c);
    if (on)
    {
        g.setColour (colours::red.withAlpha (0.35f));
        g.fillEllipse (r.expanded (4.0f));
        g.setColour (colours::redHi.withAlpha (0.6f));
        g.fillEllipse (r.expanded (1.5f));
        g.setColour (colours::redHi);
        g.fillEllipse (r);
    }
    else
    {
        g.setColour (juce::Colour (0xff4a1418));
        g.fillEllipse (r);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawEllipse (r.reduced (0.5f), 0.8f);
    }
}
} // namespace snackverb::gui
