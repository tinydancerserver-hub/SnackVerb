#include "PluginEditor.h"

namespace
{
constexpr int kHeaderHeight = 40;
const juce::Colour faceplate { 0xff2563a8 };
const juce::Colour navy { 0xff1e2a5a };
const juce::Colour signalRed { 0xffe1262d };
const juce::Colour offWhite { 0xfff1f1f1 };
} // namespace

SnackVerbEditor::SnackVerbEditor (SnackVerbProcessor& p)
    : AudioProcessorEditor (p), generic (p)
{
    addAndMakeVisible (generic);
    setResizable (true, true);
    setResizeLimits (420, 360, 1200, 1000);
    setSize (520, 560);
}

void SnackVerbEditor::paint (juce::Graphics& g)
{
    g.fillAll (navy);
    auto header = getLocalBounds().removeFromTop (kHeaderHeight);
    g.setColour (faceplate);
    g.fillRect (header);
    g.setColour (signalRed);
    g.fillRect (header.removeFromBottom (3));
    g.setColour (offWhite);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("SnackVerb", getLocalBounds().removeFromTop (kHeaderHeight).reduced (12, 0),
                juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("v" JucePlugin_VersionString " - placeholder editor", getLocalBounds().removeFromTop (kHeaderHeight).reduced (12, 0),
                juce::Justification::centredRight);
}

void SnackVerbEditor::resized()
{
    generic.setBounds (getLocalBounds().withTrimmedTop (kHeaderHeight));
}
