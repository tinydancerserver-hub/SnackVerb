#include "PluginEditor.h"

using snackverb::gui::Faceplate;

SnackVerbEditor::SnackVerbEditor (SnackVerbProcessor& p) : AudioProcessorEditor (p), snackProcessor (p), faceplate (p)
{
    // Read before any resize below overwrites the stored value.
    const auto saved = static_cast<float> (static_cast<double> (p.getValueTreeState().state.getProperty (scaleProperty, 1.0)));

    setLookAndFeel (&lookAndFeel);
    setOpaque (true);
    addAndMakeVisible (faceplate);

    faceplate.getScale = [this] { return scale; };
    faceplate.onScaleChosen = [this] (float s) { setUiScale (s); };

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (Faceplate::width * minScale), juce::roundToInt (Faceplate::height * minScale),
                     juce::roundToInt (Faceplate::width * maxScale), juce::roundToInt (Faceplate::height * maxScale));
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (static_cast<double> (Faceplate::width) / Faceplate::height);

    setUiScale (saved);
}

SnackVerbEditor::~SnackVerbEditor() { setLookAndFeel (nullptr); }

void SnackVerbEditor::setUiScale (float newScale)
{
    const auto s = juce::jlimit (minScale, maxScale, newScale);
    setSize (juce::roundToInt (Faceplate::width * s), juce::roundToInt (Faceplate::height * s));
}

void SnackVerbEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff080b1c)); }

void SnackVerbEditor::resized()
{
    scale = juce::jlimit (minScale, maxScale, static_cast<float> (getWidth()) / Faceplate::width);
    faceplate.setTransform (juce::AffineTransform::scale (scale));
    faceplate.setTopLeftPosition (0, 0);
    snackProcessor.getValueTreeState().state.setProperty (scaleProperty, scale, nullptr);
    if (auto* resizer = getChildComponent (getNumChildComponents() - 1); resizer != nullptr && resizer != &faceplate)
        resizer->toFront (false);
}
