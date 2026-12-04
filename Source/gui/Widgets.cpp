#include "Widgets.h"

#include "dsp/Flavours.h"

namespace sv::gui
{
DragSlider::DragSlider() : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    setScrollWheelEnabled (true);
    setPopupDisplayEnabled (true, true, nullptr, 1500);
}

void DragSlider::mouseDown (const juce::MouseEvent& e)
{
    last = e.position;
    juce::Slider::mouseDown (e); // starts the host gesture and shows the bubble
}

void DragSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || e.mods.isPopupMenu())
        return;
    // Relative dragging: Shift can be pressed or released mid-drag without a jump.
    const float delta = (e.position.x - last.x) - (e.position.y - last.y);
    last = e.position;
    const float pixels = e.mods.isShiftDown() ? finePixelsForFullRange : pixelsForFullRange;
    const double proportion = juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()) + double (delta / pixels));
    setValue (proportionOfLengthToValue (proportion), juce::sendNotificationSync);
}

//==============================================================================
Knob::Knob (APVTS& state, const juce::String& paramId, const juce::String& labelText, const juce::String& tooltip)
    : label (labelText)
{
    addAndMakeVisible (slider);
    attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, slider);
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, double (p->convertFrom0to1 (p->getDefaultValue())));
    slider.setTooltip (tooltip);
    slider.onValueChange = [this] { repaint(); };
    slider.setTitle (labelText);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (18);
    r.removeFromBottom (18);
    const int side = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (side, side));
}

void Knob::paint (juce::Graphics& g)
{
    const bool on = isEnabled();
    g.setColour (on ? colours::white : colours::muted.withAlpha (0.6f));
    g.setFont (Fonts::bold (14.0f));
    g.drawText (label.toUpperCase(), getLocalBounds().removeFromTop (18), juce::Justification::centred);
    g.setColour (on ? colours::muted : colours::muted.withAlpha (0.4f));
    g.setFont (Fonts::body (13.5f));
    g.drawText (slider.getTextFromValue (slider.getValue()), getLocalBounds().removeFromBottom (18), juce::Justification::centred);
}

//==============================================================================
void Panel::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setGradientFill (juce::ColourGradient (colours::royal.withAlpha (0.55f), r.getX(), r.getY(), colours::navy.withAlpha (0.75f),
                                             r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (colours::white.withAlpha (0.1f));
    g.drawRoundedRectangle (r, 10.0f, 1.0f);

    // Screws.
    for (auto p : { r.getTopLeft() + juce::Point (9.0f, 9.0f), r.getTopRight() + juce::Point (-9.0f, 9.0f),
                    r.getBottomLeft() + juce::Point (9.0f, -9.0f), r.getBottomRight() + juce::Point (-9.0f, -9.0f) })
    {
        g.setColour (colours::ink.withAlpha (0.7f));
        g.fillEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f);
        g.setColour (colours::muted.withAlpha (0.6f));
        g.drawLine (p.x - 2.0f, p.y - 1.2f, p.x + 2.0f, p.y + 1.2f, 1.0f);
    }

    g.setColour (colours::white);
    g.setFont (Fonts::title (19.0f));
    g.drawText (title, getLocalBounds().reduced (22, 6).removeFromTop (22), juce::Justification::centredLeft);
}

//==============================================================================
ToggleChip::ToggleChip (APVTS& state, const juce::String& paramId, const juce::String& label, const juce::String& tooltip)
    : juce::TextButton (label)
{
    setClickingTogglesState (true);
    setTooltip (tooltip);
    attachment = std::make_unique<APVTS::ButtonAttachment> (state, paramId, *this);
}

//==============================================================================
ChoiceButtons::ChoiceButtons (APVTS& state, const juce::String& paramId, const juce::StringArray& labels,
                              const juce::StringArray& tooltips)
{
    auto* param = state.getParameter (paramId);
    jassert (param != nullptr);
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setTooltip (tooltips[i]);
        b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < labels.size() - 1 ? juce::Button::ConnectedOnRight : 0));
        b->onClick = [this, i] {
            attachment->setValueAsCompleteGesture (float (i));
        };
        addAndMakeVisible (b);
    }
    attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { select (juce::roundToInt (v)); });
    attachment->sendInitialUpdate();
}

void ChoiceButtons::select (int index)
{
    selected = index;
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == index, juce::dontSendNotification);
}

void ChoiceButtons::resized()
{
    auto r = getLocalBounds();
    const int w = r.getWidth() / juce::jmax (1, buttons.size());
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds (i == buttons.size() - 1 ? r : r.removeFromLeft (w));
}

//==============================================================================
ChoiceBox::ChoiceBox (APVTS& state, const juce::String& paramId, const juce::String& tooltip)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
        addItemList (p->choices, 1);
    setTooltip (tooltip);
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, *this);
}

//==============================================================================
class FlavourSelector::FlavourButton final : public juce::Button
{
public:
    explicit FlavourButton (int flavourIndex)
        : juce::Button (juce::String (dsp::flavourInfo[size_t (flavourIndex)].name.data(), dsp::flavourInfo[size_t (flavourIndex)].name.size())),
          index (flavourIndex)
    {
        const auto& info = dsp::flavourInfo[size_t (index)];
        setTooltip (juce::String (info.name.data(), info.name.size()) + ": " + juce::String (info.description.data(), info.description.size()));
        setTitle (juce::String (info.name.data(), info.name.size()) + ", " + juce::String (info.kind.data(), info.kind.size()));
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto& info = dsp::flavourInfo[size_t (index)];
        auto r = getLocalBounds().toFloat().reduced (3.0f);
        const bool on = getToggleState();

        if (on)
        {
            g.setColour (colours::red.withAlpha (0.35f));
            g.fillRoundedRectangle (r.expanded (3.0f), 14.0f);
        }
        g.setColour (colours::ink.withAlpha (0.6f));
        g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 12.0f);

        auto base = on ? colours::red : colours::royal;
        if (down)
            base = base.darker (0.2f);
        else if (over)
            base = base.brighter (0.12f);
        g.setGradientFill (juce::ColourGradient (base.brighter (0.15f), r.getX(), r.getY(), base.darker (0.25f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (colours::white.withAlpha (on ? 0.45f : 0.14f));
        g.drawRoundedRectangle (r, 12.0f, 1.2f);

        auto textArea = r.reduced (8.0f, 6.0f);
        g.setColour (colours::white);
        g.setFont (Fonts::title (25.0f));
        g.drawText (juce::String (info.name.data(), info.name.size()).toUpperCase(), textArea.removeFromTop (textArea.getHeight() * 0.6f),
                    juce::Justification::centredBottom);
        g.setColour (colours::white.withAlpha (on ? 0.95f : 0.7f));
        g.setFont (Fonts::body (14.0f));
        g.drawText (juce::String (info.kind.data(), info.kind.size()), textArea, juce::Justification::centredTop);
    }

private:
    int index;
};

FlavourSelector::FlavourSelector (APVTS& state)
{
    auto* param = state.getParameter ("flavour");
    jassert (param != nullptr);
    for (int i = 0; i < dsp::numFlavours; ++i)
    {
        auto* b = buttons.add (new FlavourButton (i));
        b->onClick = [this, i] { attachment->setValueAsCompleteGesture (float (i)); };
        addAndMakeVisible (b);
    }
    attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v) { select (juce::roundToInt (v)); });
    attachment->sendInitialUpdate();
}

FlavourSelector::~FlavourSelector() = default;

void FlavourSelector::select (int index)
{
    selected = index;
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == index, juce::dontSendNotification);
    repaint();
}

void FlavourSelector::resized()
{
    auto r = getLocalBounds();
    const int gap = 10;
    const int w = (r.getWidth() - gap * (buttons.size() - 1)) / juce::jmax (1, buttons.size());
    for (int i = 0; i < buttons.size(); ++i)
    {
        buttons[i]->setBounds (r.removeFromLeft (w));
        r.removeFromLeft (gap);
    }
}
} // namespace sv::gui
