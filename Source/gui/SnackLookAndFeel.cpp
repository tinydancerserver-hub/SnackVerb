#include "SnackLookAndFeel.h"

namespace snackverb::gui
{
SnackLookAndFeel::SnackLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, colours::navyDeep);
    setColour (juce::PopupMenu::textColourId, colours::white);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::glow.withAlpha (0.25f));
    setColour (juce::PopupMenu::highlightedTextColourId, colours::white);
    setColour (juce::TextEditor::textColourId, colours::white);
    setColour (juce::TextEditor::highlightColourId, colours::royal);
    setColour (juce::TextEditor::highlightedTextColourId, colours::white);
    setColour (juce::CaretComponent::caretColourId, colours::redHi);
    setColour (juce::TooltipWindow::backgroundColourId, colours::white);
    setColour (juce::TooltipWindow::textColourId, colours::navy);
    setColour (juce::BubbleComponent::backgroundColourId, colours::white);
    setColour (juce::ScrollBar::thumbColourId, colours::glow.withAlpha (0.5f));
    setDefaultSansSerifTypeface (fonts->body (13.0f).getTypefacePtr());
}

void SnackLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto d = std::min (bounds.getWidth(), bounds.getHeight());
    const auto c = bounds.getCentre();
    const auto half = d * 0.5f;
    const auto ringR = half - 5.0f;
    const auto capR = half * 0.62f;
    const auto angle = start + pos * (end - start);

    auto polar = [c] (float r, float a) { return c + juce::Point<float> (r * std::sin (a), -r * std::cos (a)); };

    g.setColour (colours::white.withAlpha (0.5f));
    for (int i = 0; i <= 10; ++i)
    {
        const auto a = start + (end - start) * static_cast<float> (i) / 10.0f;
        g.drawLine ({ polar (half - 0.5f, a), polar (half - 2.5f, a) }, 1.2f);
    }

    const juce::PathStrokeType roundStroke (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path track;
    track.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, start, end, true);
    g.setColour (juce::Colour (0xff0d1430));
    g.strokePath (track, roundStroke);

    if (pos > 0.002f)
    {
        juce::Path value;
        value.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, start, angle, true);
        g.setColour (colours::red.withAlpha (0.35f));
        g.strokePath (value, juce::PathStrokeType (9.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colours::redHi);
        g.strokePath (value, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const auto cap = juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (cap.translated (0.0f, 2.0f));
    g.setColour (juce::Colour (0xffe2e4ea));
    g.fillEllipse (cap);
    g.setColour (colours::navyDeep);
    g.drawEllipse (cap, 1.5f);

    g.setColour (juce::Colour (0xffa3a8b8));
    for (int i = 0; i < 24; ++i)
    {
        const auto a = juce::MathConstants<float>::twoPi * static_cast<float> (i) / 24.0f;
        g.drawLine ({ polar (capR - 0.5f, a), polar (capR - 3.5f, a) }, 1.0f);
    }

    const auto face = cap.reduced (capR * 0.28f);
    g.setColour (colours::white);
    g.fillEllipse (face);
    g.setColour (juce::Colour (0xffc5c9d4));
    g.drawEllipse (face, 1.0f);

    g.setColour (colours::red);
    juce::Path pointer;
    pointer.startNewSubPath (polar (capR * 0.25f, angle));
    pointer.lineTo (polar (capR * 0.85f, angle));
    g.strokePath (pointer, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void SnackLookAndFeel::drawBubble (juce::Graphics& g, juce::BubbleComponent&, const juce::Point<float>&, const juce::Rectangle<float>& body)
{
    g.setColour (colours::navyDeep);
    g.fillRoundedRectangle (body.translated (0.0f, 3.0f), 5.0f);
    g.setColour (colours::white);
    g.fillRoundedRectangle (body, 5.0f);
}

juce::Font SnackLookAndFeel::getSliderPopupFont (juce::Slider&) { return fonts->body (12.0f); }
int SnackLookAndFeel::getSliderPopupPlacement (juce::Slider&) { return juce::BubbleComponent::above; }

namespace
{
constexpr float kTooltipMaxWidth = 280.0f;
constexpr float kTooltipLineHeight = 15.0f;

// Greedy word wrap measured with the same glyph metrics drawText uses.
juce::StringArray wrapTooltip (const juce::String& text, const juce::Font& font, float& widest)
{
    juce::StringArray lines;
    widest = 0.0f;
    for (const auto& paragraph : juce::StringArray::fromLines (text))
    {
        juce::String line;
        for (const auto& word : juce::StringArray::fromTokens (paragraph, " ", ""))
        {
            const auto candidate = line.isEmpty() ? word : line + " " + word;
            if (line.isNotEmpty() && juce::GlyphArrangement::getStringWidth (font, candidate) > kTooltipMaxWidth)
            {
                lines.add (line);
                line = word;
            }
            else
            {
                line = candidate;
            }
        }
        lines.add (line);
    }
    for (const auto& l : lines)
        widest = std::max (widest, juce::GlyphArrangement::getStringWidth (font, l));
    return lines;
}
} // namespace

void SnackLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto b = juce::Rectangle<int> (w, h).toFloat();
    g.setColour (colours::navyDeep);
    g.fillRoundedRectangle (b.withTrimmedTop (3.0f), 5.0f);
    g.setColour (colours::white);
    g.fillRoundedRectangle (b.withTrimmedBottom (3.0f), 5.0f);

    const auto font = fonts->body (12.0f);
    float widest = 0.0f;
    const auto lines = wrapTooltip (text, font, widest);
    g.setColour (colours::navy);
    g.setFont (font);
    auto y = 5.0f;
    for (const auto& line : lines)
    {
        g.drawText (line, juce::Rectangle<float> (10.0f, y, b.getWidth() - 14.0f, kTooltipLineHeight), juce::Justification::centredLeft, false);
        y += kTooltipLineHeight;
    }
}

juce::Rectangle<int> SnackLookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    float widest = 0.0f;
    const auto lines = wrapTooltip (text, fonts->body (12.0f), widest);
    const auto w = juce::roundToInt (std::ceil (widest)) + 22;
    const auto h = juce::roundToInt (static_cast<float> (lines.size()) * kTooltipLineHeight) + 13;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
        .constrainedWithin (parent);
}

void SnackLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    const auto b = juce::Rectangle<int> (w, h).toFloat();
    g.fillAll (colours::navyDeep);
    g.setColour (juce::Colour (0xff3a4a85));
    g.drawRect (b, 1.0f);
}

void SnackLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                          bool isHighlighted, bool isTicked, bool, const juce::String& text, const juce::String&,
                                          const juce::Drawable*, const juce::Colour*)
{
    auto r = area.toFloat().reduced (5.0f, 1.0f);
    if (isSeparator)
    {
        g.setColour (juce::Colour (0xff3a4a85));
        g.fillRect (r.withSizeKeepingCentre (r.getWidth(), 1.0f));
        return;
    }
    if (isTicked)
    {
        g.setColour (colours::royal);
        g.fillRoundedRectangle (r, 5.0f);
    }
    else if (isHighlighted && isActive)
    {
        g.setColour (colours::glow.withAlpha (0.25f));
        g.fillRoundedRectangle (r, 5.0f);
    }
    g.setColour (isActive ? colours::white : colours::white.withAlpha (0.55f));
    g.setFont (isActive ? fonts->body (13.0f, false) : fonts->body (12.0f, false));
    g.drawText (text, r.reduced (8.0f, 0.0f), juce::Justification::centredLeft, true);
}

void SnackLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name)
{
    g.setColour (colours::redHi);
    g.setFont (fonts->display (13.0f, 1.0f));
    g.drawText (name, area.toFloat().reduced (13.0f, 0.0f).withTrimmedTop (4.0f), juce::Justification::centredLeft, false);
}

juce::Font SnackLookAndFeel::getPopupMenuFont() { return fonts->body (13.0f, false); }

void SnackLookAndFeel::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int, int& w, int& h)
{
    if (isSeparator)
    {
        w = 50;
        h = 7;
        return;
    }
    w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (getPopupMenuFont(), text)) + 36;
    w = juce::jmax (w, 200);
    h = 28;
}

void SnackLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (colours::lcdBottom);
    g.fillRoundedRectangle (juce::Rectangle<int> (w, h).toFloat(), 6.0f);
}

void SnackLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& editor)
{
    g.setColour (editor.hasKeyboardFocus (true) ? colours::red : colours::ink);
    g.drawRoundedRectangle (juce::Rectangle<int> (w, h).toFloat().reduced (0.5f), 6.0f, 1.0f);
}

void SnackLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging)
{
    g.setColour (colours::white.withAlpha (over || dragging ? 0.8f : 0.4f));
    for (int i = 0; i < 3; ++i)
    {
        const auto off = 4.0f + 4.0f * static_cast<float> (i);
        g.drawLine (static_cast<float> (w) - off, static_cast<float> (h) - 2.0f, static_cast<float> (w) - 2.0f, static_cast<float> (h) - off, 1.2f);
    }
}
} // namespace snackverb::gui
