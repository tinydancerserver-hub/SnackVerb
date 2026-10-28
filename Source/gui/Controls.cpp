#include "Controls.h"

#include "Parameters.h"

namespace snackverb::gui
{
FineSlider::FineSlider() : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    setScrollWheelEnabled (true);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void FineSlider::mouseDown (const juce::MouseEvent& e)
{
    // Starts the host gesture (and handles double-click reset) without the
    // default drag maths, which is replaced below.
    juce::Slider::mouseDown (e);
    lastPos = e.position;
    dragProportion = valueToProportionOfLength (getValue());
}

void FineSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || e.mods.isPopupMenu())
        return;
    const auto range = e.mods.isShiftDown() ? 2000.0 : 220.0;
    const auto delta = static_cast<double> ((lastPos.y - e.position.y) + (e.position.x - lastPos.x)) / range;
    lastPos = e.position;
    dragProportion = juce::jlimit (0.0, 1.0, dragProportion + delta);
    setValue (proportionOfLengthToValue (dragProportion), juce::sendNotificationSync);
}

Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text, Size s)
    : label (text), size (s), attachment (state, paramId, slider)
{
    addAndMakeVisible (slider);
    slider.setPopupDisplayEnabled (true, false, nullptr);
    if (auto* param = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
}

int Knob::diameterFor (Size s)
{
    switch (s)
    {
        case Size::large: return 104;
        case Size::small: return 62;
        case Size::extraSmall: return 48;
    }
    return 62;
}

int Knob::heightFor (Size s)
{
    const auto labelSize = s == Size::large ? 15 : s == Size::small ? 13 : 11;
    const auto valueSize = s == Size::extraSmall ? 10 : 11;
    return diameterFor (s) + 2 + labelSize + 4 + 3 + valueSize + 6;
}

int Knob::widthFor (Size s) { return juce::jmax (diameterFor (s), s == Size::extraSmall ? 52 : 64); }

void Knob::resized()
{
    const auto d = diameterFor (size);
    slider.setBounds (getLocalBounds().withHeight (d).withSizeKeepingCentre (d, d).withY (0));
}

void Knob::paint (juce::Graphics& g)
{
    const auto& fonts = Fonts::get();
    const auto d = static_cast<float> (diameterFor (size));
    const auto labelSize = size == Size::large ? 15.0f : size == Size::small ? 13.0f : 11.0f;
    const auto labelArea = juce::Rectangle<float> (0.0f, d + 2.0f, static_cast<float> (getWidth()), labelSize + 4.0f);
    drawShadowedText (g, label, labelArea, fonts.display (labelSize, 1.0f), juce::Justification::centred, colours::white,
                      colours::navyDeep, 2.0f);

    const auto valueSize = size == Size::extraSmall ? 10.0f : 11.0f;
    const auto w = size == Size::extraSmall ? 52.0f : 64.0f;
    const auto readout = juce::Rectangle<float> (w, valueSize + 6.0f)
                             .withCentre ({ static_cast<float> (getWidth()) * 0.5f, labelArea.getBottom() + 3.0f + (valueSize + 6.0f) * 0.5f });
    g.setColour (juce::Colour (0xb3050a1c));
    g.fillRoundedRectangle (readout, 4.0f);
    g.setColour (colours::readout);
    g.setFont (fonts.body (valueSize, false));
    g.drawText (slider.getTextFromValue (slider.getValue()), readout, juce::Justification::centred, false);
}

HwButton::HwButton (const juce::String& buttonText, bool isPrimary, Icon i) : juce::Button (buttonText), primary (isPrimary), icon (i)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void HwButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto b = getLocalBounds().toFloat().withTrimmedBottom (2.0f).reduced (0.5f);
    const auto alpha = isEnabled() ? 1.0f : 0.5f;
    if (! down)
    {
        g.setColour ((primary ? juce::Colour (0xff7a1014) : colours::ink).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (b.translated (0.0f, 2.0f), 6.0f);
        if (primary)
            drawGlowRect (g, b, 6.0f, colours::red, 6.0f, 0.25f * alpha);
    }
    else
    {
        b = b.translated (0.0f, 2.0f);
    }

    const auto top = primary ? colours::redHi : (highlighted ? juce::Colours::white : juce::Colour (0xfff7f7f7));
    const auto bottom = primary ? colours::red : (highlighted ? juce::Colour (0xffe3e6ee) : juce::Colour (0xffd6d9e2));
    g.setGradientFill (juce::ColourGradient::vertical (top.withMultipliedAlpha (alpha), b.getY(), bottom.withMultipliedAlpha (alpha), b.getBottom()));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (colours::ink.withMultipliedAlpha (alpha));
    g.drawRoundedRectangle (b, 6.0f, 1.0f);
    if (! primary)
    {
        g.setColour (juce::Colours::white.withMultipliedAlpha (alpha));
        g.drawHorizontalLine (juce::roundToInt (b.getY() + 1.0f), b.getX() + 4.0f, b.getRight() - 4.0f);
    }

    const auto ink = (primary ? colours::white : colours::navy).withMultipliedAlpha (alpha);
    g.setColour (ink);
    const auto c = b.getCentre();
    if (icon == Icon::previous || icon == Icon::next)
    {
        juce::Path tri;
        const auto dir = icon == Icon::next ? 1.0f : -1.0f;
        tri.addTriangle (c.x + 4.0f * dir, c.y, c.x - 3.5f * dir, c.y - 5.0f, c.x - 3.5f * dir, c.y + 5.0f);
        g.fillPath (tri);
    }
    else if (icon == Icon::close)
    {
        g.drawLine ({ c.translated (-4.0f, -4.0f), c.translated (4.0f, 4.0f) }, 1.8f);
        g.drawLine ({ c.translated (-4.0f, 4.0f), c.translated (4.0f, -4.0f) }, 1.8f);
    }
    else
    {
        g.setFont (Fonts::get().body (12.0f, true, 0.8f));
        g.drawText (getButtonText().toUpperCase(), b, juce::Justification::centred, false);
    }
}

LedButton::LedButton (const juce::String& buttonText, Style s) : juce::Button (buttonText), style (s)
{
    setClickingTogglesState (false);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void LedButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto b = getLocalBounds().toFloat();
    const auto on = getToggleState();
    if (on)
    {
        drawGlowRect (g, b, 5.0f, colours::red, 5.0f, 0.3f);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff3a4f9e), b.getY(), juce::Colour (0xff2b3c80), b.getBottom()));
        g.fillRoundedRectangle (b, 5.0f);
        g.setColour (juce::Colour (0xccff5a60));
        g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, 1.0f);
    }
    else
    {
        g.setColour (style == Style::sync ? juce::Colour (0xff1a2452) : juce::Colour (0xff24326b));
        g.fillRoundedRectangle (b, 5.0f);
        if (highlighted)
        {
            g.setColour (colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (b, 5.0f);
        }
    }

    const auto fontSize = style == Style::sync ? 11.0f : 12.0f;
    const auto font = Fonts::get().body (fontSize, true, 0.6f);
    const auto caption = getButtonText().toUpperCase();
    const auto textW = juce::GlyphArrangement::getStringWidth (font, caption);
    const bool withLed = style != Style::sync;
    const auto contentW = textW + (withLed ? 13.0f : 0.0f);
    auto x = b.getCentreX() - contentW * 0.5f;
    if (withLed)
    {
        drawLed (g, { x + 3.5f, b.getCentreY() }, on);
        x += 13.0f;
    }
    g.setFont (font);
    g.setColour (on ? colours::white : colours::white.withAlpha (0.65f));
    g.drawText (caption, juce::Rectangle<float> (x, b.getY(), textW + 2.0f, b.getHeight()), juce::Justification::centredLeft, false);
}

ChoiceButtons::ChoiceButtons (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::StringArray& labels,
                              LedButton::Style s, float g)
    : style (s), gap (g), attachment (*state.getParameter (paramId), [this] (float v) { update (v); }, state.undoManager)
{
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new LedButton (labels[i], style));
        b->onClick = [this, i] { attachment.setValueAsCompleteGesture (static_cast<float> (i)); };
        addAndMakeVisible (b);
    }
    attachment.sendInitialUpdate();
}

void ChoiceButtons::update (float value)
{
    selected = juce::roundToInt (value);
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == selected, juce::dontSendNotification);
}

void ChoiceButtons::setButtonTooltips (const juce::StringArray& tips)
{
    for (int i = 0; i < buttons.size() && i < tips.size(); ++i)
        buttons[i]->setTooltip (tips[i]);
}

void ChoiceButtons::paint (juce::Graphics& g)
{
    // Recessed tray behind the buttons.
    const auto b = getLocalBounds().toFloat();
    g.setColour (style == LedButton::Style::toggle ? colours::navy : colours::navyDeep);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawHorizontalLine (1, b.getX() + 6.0f, b.getRight() - 6.0f);
}

void ChoiceButtons::resized()
{
    const auto pad = style == LedButton::Style::toggle ? 3.0f : 4.0f;
    const auto inner = getLocalBounds().toFloat().reduced (pad);
    const auto n = static_cast<float> (buttons.size());
    const auto w = (inner.getWidth() - gap * (n - 1.0f)) / n;
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds (juce::Rectangle<float> (inner.getX() + static_cast<float> (i) * (w + gap), inner.getY(), w, inner.getHeight()).toNearestInt());
}

WindowSelector::WindowSelector (juce::AudioProcessorValueTreeState& state)
    : syncAttachment (*state.getParameter (params::reverseSync), [this] (float v) { sync = v >= 0.5f; refresh(); }, state.undoManager),
      divisionAttachment (*state.getParameter (params::reverseDivision), [this] (float v) { division = juce::roundToInt (v); refresh(); },
                          state.undoManager)
{
    const juce::StringArray labels { "1/8", "1/4", "1/2", "1 Bar", "MS" };
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new LedButton (labels[i], LedButton::Style::sync));
        b->onClick = [this, i] {
            if (i == 4)
            {
                syncAttachment.setValueAsCompleteGesture (0.0f);
                return;
            }
            divisionAttachment.setValueAsCompleteGesture (static_cast<float> (i));
            syncAttachment.setValueAsCompleteGesture (1.0f);
        };
        addAndMakeVisible (b);
    }
    syncAttachment.sendInitialUpdate();
    divisionAttachment.sendInitialUpdate();
}

void WindowSelector::setButtonTooltip (const juce::String& tip)
{
    for (auto* b : buttons)
        b->setTooltip (tip);
}

void WindowSelector::refresh()
{
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (sync ? i == division : i == 4, juce::dontSendNotification);
}

void WindowSelector::resized()
{
    const auto b = getLocalBounds().toFloat();
    constexpr float gap = 4.0f;
    const auto w = (b.getWidth() - gap * 4.0f) / 5.0f;
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds (juce::Rectangle<float> (static_cast<float> (i) * (w + gap), 0.0f, w, b.getHeight()).toNearestInt());
}
} // namespace snackverb::gui
