#include "Theme.h"

#include <SnackVerbData.h>

namespace sv::gui
{
namespace
{
juce::Typeface::Ptr load (const char* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor (data, size_t (size));
}

struct Typefaces
{
    juce::Typeface::Ptr title = load (SnackVerbData::LuckiestGuyRegular_ttf, SnackVerbData::LuckiestGuyRegular_ttfSize);
    juce::Typeface::Ptr body = load (SnackVerbData::FredokaMedium_ttf, SnackVerbData::FredokaMedium_ttfSize);
    juce::Typeface::Ptr bold = load (SnackVerbData::FredokaSemiBold_ttf, SnackVerbData::FredokaSemiBold_ttfSize);
};

const Typefaces& typefaces()
{
    static const Typefaces t;
    return t;
}

juce::Font make (const juce::Typeface::Ptr& tf, float height)
{
    return juce::Font (juce::FontOptions (tf).withHeight (height));
}
} // namespace

juce::Font Fonts::title (float h) { return make (typefaces().title, h); }
juce::Font Fonts::body (float h) { return make (typefaces().body, h); }
juce::Font Fonts::bold (float h) { return make (typefaces().bold, h); }

//==============================================================================
SnackLookAndFeel::SnackLookAndFeel()
{
    using namespace colours;
    setColour (juce::ResizableWindow::backgroundColourId, navyDeep);
    setColour (juce::TextButton::buttonColourId, royal);
    setColour (juce::TextButton::buttonOnColourId, red);
    setColour (juce::TextButton::textColourOffId, white);
    setColour (juce::TextButton::textColourOnId, white);
    setColour (juce::Slider::textBoxTextColourId, white);
    setColour (juce::Label::textColourId, white);
    setColour (juce::PopupMenu::backgroundColourId, navy);
    setColour (juce::PopupMenu::textColourId, white);
    setColour (juce::PopupMenu::headerTextColourId, muted);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, red);
    setColour (juce::PopupMenu::highlightedTextColourId, white);
    setColour (juce::TextEditor::backgroundColourId, ink);
    setColour (juce::TextEditor::textColourId, white);
    setColour (juce::TextEditor::outlineColourId, royal);
    setColour (juce::TextEditor::focusedOutlineColourId, redHi);
    setColour (juce::TextEditor::highlightColourId, red.withAlpha (0.5f));
    setColour (juce::CaretComponent::caretColourId, white);
    setColour (juce::AlertWindow::backgroundColourId, navy);
    setColour (juce::AlertWindow::textColourId, white);
    setColour (juce::AlertWindow::outlineColourId, royal);
    setColour (juce::ListBox::backgroundColourId, ink);
    setColour (juce::ListBox::textColourId, white);
    setColour (juce::ScrollBar::thumbColourId, royal);
    setColour (juce::ComboBox::backgroundColourId, ink);
    setColour (juce::ComboBox::textColourId, white);
    setColour (juce::ComboBox::outlineColourId, royal);
    setColour (juce::ComboBox::arrowColourId, white);
    setColour (juce::TooltipWindow::backgroundColourId, ink);
    setColour (juce::TooltipWindow::textColourId, white);
    setColour (juce::TooltipWindow::outlineColourId, royal);
    setColour (juce::BubbleComponent::backgroundColourId, ink);
    setColour (juce::BubbleComponent::outlineColourId, red);
}

juce::Typeface::Ptr SnackLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    // Anything that asks for the default font (alerts, text editors) gets Fredoka.
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return f.isBold() ? typefaces().bold : typefaces().body;
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void SnackLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                         juce::Slider& slider)
{
    using namespace colours;
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const bool enabled = slider.isEnabled();
    const auto accent = enabled ? red : muted.withAlpha (0.5f);

    // Track and value arc.
    const float arcR = radius - 3.0f, thick = juce::jmax (3.0f, radius * 0.13f);
    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (ink.withAlpha (0.9f));
    g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Bipolar parameters (Bass) draw from the centre.
    const bool bipolar = slider.getProperties()["bipolar"];
    const float from = bipolar ? (start + end) * 0.5f : start;
    juce::Path value;
    value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
    g.setColour (accent.withAlpha (0.35f));
    g.strokePath (value, juce::PathStrokeType (thick * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (value, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Body.
    const float bodyR = arcR - thick * 1.4f;
    juce::ColourGradient body (royalHi, c.x - bodyR * 0.6f, c.y - bodyR * 0.8f, navy, c.x + bodyR * 0.5f, c.y + bodyR, true);
    g.setGradientFill (body);
    g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour (ink.withAlpha (0.8f));
    g.drawEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.5f);

    // Pointer.
    const auto tip = c.getPointOnCircumference (bodyR * 0.82f, angle);
    const auto tail = c.getPointOnCircumference (bodyR * 0.25f, angle);
    g.setColour (enabled ? white : muted);
    g.drawLine ({ tail, tip }, juce::jmax (2.0f, radius * 0.08f));
}

void SnackLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const float corner = juce::jmin (8.0f, r.getHeight() * 0.3f);
    auto colour = b.getToggleState() ? colours::red : base;
    if (! b.isEnabled())
        colour = colour.withMultipliedSaturation (0.3f).withMultipliedBrightness (0.7f);
    else if (down)
        colour = colour.darker (0.2f);
    else if (over)
        colour = colour.brighter (0.12f);

    g.setColour (colours::ink.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), corner);
    g.setGradientFill (juce::ColourGradient (colour.brighter (0.1f), r.getX(), r.getY(), colour.darker (0.15f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);
    g.setColour (colours::white.withAlpha (b.getToggleState() ? 0.35f : 0.12f));
    g.drawRoundedRectangle (r, corner, 1.0f);
}

juce::Font SnackLookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return Fonts::bold (juce::jmin (16.0f, float (h) * 0.5f)); }

void SnackLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                     .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 2), juce::Justification::centred, 1);
}

void SnackLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (colours::navy);
    g.setColour (colours::royal);
    g.drawRect (0, 0, w, h, 1);
}

juce::Font SnackLookAndFeel::getPopupMenuFont() { return Fonts::body (16.0f); }

void SnackLookAndFeel::drawBubble (juce::Graphics& g, juce::BubbleComponent&, const juce::Point<float>&, const juce::Rectangle<float>& body)
{
    g.setColour (colours::ink);
    g.fillRoundedRectangle (body, 6.0f);
    g.setColour (colours::red);
    g.drawRoundedRectangle (body.reduced (0.5f), 6.0f, 1.5f);
}

juce::Font SnackLookAndFeel::getSliderPopupFont (juce::Slider&) { return Fonts::bold (15.0f); }

void SnackLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto r = juce::Rectangle<int> (w, h).toFloat();
    g.setColour (colours::ink);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (colours::royal);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    g.setColour (colours::white);
    g.setFont (Fonts::body (14.0f));
    g.drawFittedText (text, juce::Rectangle<int> (w, h).reduced (10, 6), juce::Justification::centredLeft, 6);
}

juce::Rectangle<int> SnackLookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s;
    s.append (text, Fonts::body (14.0f));
    juce::TextLayout layout;
    layout.createLayoutWithBalancedLineLengths (s, 280.0f);
    const int w = int (layout.getWidth()) + 22, h = int (layout.getHeight()) + 14;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
        .constrainedWithin (parent);
}

juce::Font SnackLookAndFeel::getAlertWindowTitleFont() { return Fonts::title (22.0f); }
juce::Font SnackLookAndFeel::getAlertWindowMessageFont() { return Fonts::body (16.0f); }
juce::Font SnackLookAndFeel::getAlertWindowFont() { return Fonts::body (15.0f); }

void SnackLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path arrow;
    const float ax = float (w) - 12.0f, ay = float (h) * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 1.0f : 0.4f));
    g.fillPath (arrow);
}

juce::Font SnackLookAndFeel::getComboBoxFont (juce::ComboBox&) { return Fonts::body (14.0f); }
} // namespace sv::gui
