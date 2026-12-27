#include "PluginEditor.h"

#include <SnackVerbData.h>

namespace sv
{
namespace id = params::id;

SnackVerbEditor::SnackVerbEditor (SnackVerbProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    // Read the saved zoom first: setting the resize limits below resizes the
    // editor, and resized() records the current zoom in the processor.
    const float savedScale = p.getEditorScale();
    setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);
    addAndMakeVisible (content);

    content.addAndMakeVisible (logo);

    auto& s = p.getState();
    auto knob = [&] (const char* paramId, const char* label, const char* tip) {
        auto k = std::make_unique<gui::Knob> (s, paramId, label, tip);
        content.addAndMakeVisible (*k);
        return k;
    };

    presetBar = std::make_unique<gui::PresetBar> (p, [this] { openPresetBrowser(); });
    flavours = std::make_unique<gui::FlavourSelector> (s);
    display = std::make_unique<gui::Display> (p);
    content.addAndMakeVisible (*presetBar);
    content.addAndMakeVisible (*flavours);
    content.addAndMakeVisible (*display);

    for (auto* panel : { &mainPanel, &tonePanel, &motionPanel, &shapePanel })
        content.addAndMakeVisible (panel);

    mix = knob (id::mix, "Mix", "How much reverb you hear against the dry sound. 100 % is reverb only, for return tracks.");
    decay = knob (id::decay, "Decay", "How long the reverb takes to fade away by 60 dB (RT60).");
    size = knob (id::size, "Size", "How big the space is: spacing of reflections and density of the tail.");
    preDelay = knob (id::preDelay, "Pre-delay", "A gap before the reverb starts. Keeps vocals and drums clear of their reverb.");
    bass = knob (id::bass, "Bass", "Bass decay time, as a multiple of Decay. Above 1x the low end rings longer, warmer and bigger.");
    bass->setBipolar (true);
    treble = knob (id::treble, "Treble", "Treble decay time, as a multiple of Decay. Lower is darker, like soft furnishings.");
    lowCut = knob (id::lowCut, "Low Cut", "Removes low end from the reverb only. Keeps mixes clean.");
    highCut = knob (id::highCut, "High Cut", "Removes top end from the reverb only. Tames sibilance and fizz.");
    modulation = knob (id::modulation, "Mod", "Gentle movement in the tail: richer, more chorus-like. Turn down for pianos and guitars.");
    diffusion = knob (id::diffusion, "Diffusion", "How smooth the reverb is. Low values keep separate echoes for a grainier sound.");
    width = knob (id::width, "Width", "Stereo width of the reverb. 0 % is mono, 200 % extra wide.");
    duck = knob (id::duck, "Duck", "Ducks the reverb while you play and lets it bloom in the gaps. Keeps busy parts clear.");
    shapeTime = knob (id::shapeTime, "Time", "Swell: how long the reverb takes to rise after each hit. Reverse: the length of the reverse swell.");
    output = knob (id::output, "Output", "Output level.");

    preDelaySync = std::make_unique<gui::ToggleChip> (s, id::preDelaySync, "SYNC", "Sync the pre-delay to the host tempo");
    shapeSync = std::make_unique<gui::ToggleChip> (s, id::shapeSync, "SYNC", "Sync the swell or reverse time to the host tempo");
    freeze = std::make_unique<gui::ToggleChip> (s, id::freeze, "FREEZE", "Hold the reverb forever and stop new sound getting in. Play over the top of it.");
    preDelayNote = std::make_unique<gui::ChoiceBox> (s, id::preDelayNote, "Pre-delay as a note length");
    shapeNote = std::make_unique<gui::ChoiceBox> (s, id::shapeNote, "Swell or reverse time as a note length");
    shape = std::make_unique<gui::ChoiceButtons> (
        s, id::shape, juce::StringArray { "OFF", "SWELL", "REVERSE" },
        juce::StringArray { "Normal reverb", "The reverb fades in after each hit, like a reversed reverb with no delay",
                            "Real reverse reverb: the tail rises into each hit. Adds latency; your DAW compensates for it." });
    for (juce::Component* c : { (juce::Component*) preDelaySync.get(), (juce::Component*) shapeSync.get(), (juce::Component*) freeze.get(),
                                (juce::Component*) preDelayNote.get(), (juce::Component*) shapeNote.get(), (juce::Component*) shape.get(),
                                (juce::Component*) &shapeInfo })
        content.addAndMakeVisible (c);

    shapeInfo.setFont (gui::Fonts::body (13.0f));
    shapeInfo.setColour (juce::Label::textColourId, gui::colours::muted);
    shapeInfo.setJustificationType (juce::Justification::centred);
    shapeInfo.setMinimumHorizontalScale (0.8f);

    layout();

    setResizable (true, true);
    setResizeLimits (int (baseWidth * minScale), int (baseHeight * minScale), int (baseWidth * maxScale), int (baseHeight * maxScale));
    getConstrainer()->setFixedAspectRatio (double (baseWidth) / baseHeight);
    setScale (savedScale);

    timerCallback();
    startTimerHz (10);
}

SnackVerbEditor::~SnackVerbEditor()
{
    stopTimer();
    browser.reset();
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void SnackVerbEditor::setScale (float newScale)
{
    newScale = juce::jlimit (minScale, maxScale, newScale);
    setSize (juce::roundToInt (baseWidth * newScale), juce::roundToInt (baseHeight * newScale));
}

void SnackVerbEditor::resized()
{
    scale = juce::jlimit (minScale, maxScale, float (getWidth()) / float (baseWidth));
    content.setBounds (0, 0, baseWidth, baseHeight);
    content.setTransform (juce::AffineTransform::scale (scale));
    processor.setEditorScale (scale);
}

void SnackVerbEditor::layout()
{
    using R = juce::Rectangle<int>;
    logo.setBounds (12, 4, 86, 68);
    presetBar->setBounds (330, 21, 554, 34);
    flavours->setBounds (16, 78, 868, 66);
    display->setBounds (16, 152, 572, 226);

    // MAIN: 2 x 2 knobs, Freeze in the title bar.
    mainPanel.setBounds (600, 152, 284, 226);
    freeze->setBounds (mainPanel.getRight() - 96, mainPanel.getY() + 7, 84, 24);
    {
        auto r = mainPanel.getBounds().reduced (10).withTrimmedTop (28);
        auto top = r.removeFromTop (r.getHeight() / 2);
        mix->setBounds (top.removeFromLeft (top.getWidth() / 2));
        decay->setBounds (top);
        size->setBounds (r.removeFromLeft (r.getWidth() / 2));
        preDelay->setBounds (r);
        preDelayNote->setBounds (R (0, 0, 84, 24).withCentre (r.getCentre().translated (0, -2)));
        // Bottom right, beside the value: the title row is too narrow for
        // "PRE-DELAY" and the chip side by side.
        preDelaySync->setBounds (r.getRight() - 44, r.getBottom() - 19, 44, 20);
    }

    // TONE and MOTION: four knobs each.
    tonePanel.setBounds (16, 390, 300, 196);
    motionPanel.setBounds (328, 390, 300, 196);
    auto row = [] (juce::Rectangle<int> r, std::initializer_list<gui::Knob*> knobs) {
        r = r.reduced (10).withTrimmedTop (30);
        const int w = r.getWidth() / int (knobs.size());
        for (auto* k : knobs)
            k->setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, juce::jmin (r.getHeight(), 120)));
    };
    row (tonePanel.getBounds(), { bass.get(), treble.get(), lowCut.get(), highCut.get() });
    row (motionPanel.getBounds(), { modulation.get(), diffusion.get(), width.get(), duck.get() });

    // SHAPE: mode buttons, time knob with sync, output.
    shapePanel.setBounds (640, 390, 244, 196);
    {
        auto r = shapePanel.getBounds().reduced (12).withTrimmedTop (30);
        shape->setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        shapeInfo.setBounds (r.removeFromBottom (18));
        auto timeArea = r.removeFromLeft (r.getWidth() / 2);
        shapeTime->setBounds (timeArea);
        shapeNote->setBounds (R (0, 0, 92, 24).withCentre (timeArea.getCentre().translated (0, -2)));
        shapeSync->setBounds (timeArea.getRight() - 44, timeArea.getY() - 2, 44, 20);
        output->setBounds (r);
    }
}

void SnackVerbEditor::timerCallback()
{
    auto& s = processor.getState();
    const auto value = [&] (const char* paramId) { return s.getRawParameterValue (paramId)->load(); };

    const bool preSync = value (id::preDelaySync) >= 0.5f;
    preDelay->slider.setVisible (! preSync);
    preDelay->setInterceptsMouseClicks (! preSync, ! preSync);
    preDelayNote->setVisible (preSync);
    preDelay->setAlpha (preSync ? 0.0f : 1.0f);

    const int mode = juce::roundToInt (value (id::shape));
    const bool shapeOn = mode != 0;
    const bool shapeSynced = value (id::shapeSync) >= 0.5f;
    shapeTime->setEnabled (shapeOn);
    shapeSync->setEnabled (shapeOn);
    shapeNote->setEnabled (shapeOn);
    shapeTime->setAlpha (shapeSynced ? 0.0f : 1.0f);
    shapeTime->setInterceptsMouseClicks (! shapeSynced, ! shapeSynced);
    shapeNote->setVisible (shapeSynced);

    freeze->setEnabled (mode != 2);
    freeze->setTooltip (mode == 2 ? "Freeze isn't available in Reverse mode"
                                  : "Hold the reverb forever and stop new sound getting in. Play over the top of it.");

    juce::String info;
    if (mode == 0)
        info = "Pick Swell or Reverse";
    else if (mode == 1)
        info = "Fades in after each hit";
    else
    {
        const double rate = juce::jmax (1.0, processor.getCurrentSampleRate());
        const int ms = juce::roundToInt (1000.0 * processor.getReverseWindowSamples() / rate);
        info = "Latency " + juce::String (ms) + " ms" + (processor.isReverseReady() ? "" : juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 baking")));
    }
    shapeInfo.setText (info, juce::dontSendNotification);
}

void SnackVerbEditor::openPresetBrowser()
{
    browser = std::make_unique<gui::PresetBrowser> (processor, [this] {
        // Close after the current callback returns: the browser is mid-click.
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer (this)] {
            if (safe != nullptr)
                safe->closePresetBrowser();
        });
    });
    content.addAndMakeVisible (*browser);
    browser->setBounds (content.getLocalBounds());
    browser->search.grabKeyboardFocus();
}

void SnackVerbEditor::closePresetBrowser()
{
    browser.reset();
    presetBar->refresh();
}

juce::PopupMenu SnackVerbEditor::createZoomMenu() const
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Size");
    for (int percent : { 75, 100, 125, 150, 200 })
        menu.addItem (percent, juce::String (percent) + " %", true, juce::roundToInt (scale * 100.0f) == percent);
    menu.addSeparator();
    menu.addItem (1, "SnackVerb " SNACKVERB_VERSION " by The Snack Pack", false, false);
    menu.addItem (websiteItemId, "Visit www.snackpackdjs.com");
    return menu;
}

void SnackVerbEditor::showZoomMenu()
{
    createZoomMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&content), [safe = juce::Component::SafePointer (this)] (int result) {
        if (safe == nullptr)
            return;
        if (result == websiteItemId)
            safe->logo.getURL().launchInDefaultBrowser();
        else if (result >= 75)
            safe->setScale (float (result) / 100.0f);
    });
}

//==============================================================================
void SnackVerbEditor::Content::paint (juce::Graphics& g)
{
    using namespace gui::colours;
    const auto r = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (navy, r.getX(), r.getY(), navyDeep, r.getX(), r.getBottom(), false));
    g.fillAll();

    // Subtle brushed texture lines.
    g.setColour (white.withAlpha (0.025f));
    for (int y = 0; y < getHeight(); y += 3)
        g.drawHorizontalLine (y, 0.0f, r.getWidth());

    // Header: the name, beside the logo.
    g.setColour (white);
    g.setFont (gui::Fonts::title (34.0f));
    g.drawText ("SNACKVERB", juce::Rectangle<float> (106.0f, 16.0f, 220.0f, 42.0f), juce::Justification::centredLeft);
    g.setColour (red);
    g.fillRoundedRectangle (juce::Rectangle<float> (108.0f, 56.0f, 60.0f, 3.0f), 1.5f);
}

void SnackVerbEditor::Content::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        owner.showZoomMenu();
}

//==============================================================================
SnackVerbEditor::LogoLink::LogoLink (SnackVerbEditor& e)
    : HyperlinkButton ("The Snack Pack", juce::URL ("https://www.snackpackdjs.com")),
      owner (e),
      image (juce::ImageCache::getFromMemory (SnackVerbData::snackpacklogo_png, SnackVerbData::snackpacklogo_pngSize))
{
    setTooltip ("Visit www.snackpackdjs.com");
    // Never take the keyboard: the DAW's space bar must not open the website.
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
}

void SnackVerbEditor::LogoLink::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    // drawImage() takes its opacity from the current colour.
    g.setOpacity (down ? 0.7f : highlighted ? 0.85f : 1.0f);
    g.drawImage (image, getLocalBounds().toFloat(), juce::RectanglePlacement::centred);
}

// A juce::Button clicks with any mouse button, so keep right-clicks from it.
void SnackVerbEditor::LogoLink::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        owner.showZoomMenu();
    else
        HyperlinkButton::mouseDown (e);
}

void SnackVerbEditor::LogoLink::mouseDrag (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        HyperlinkButton::mouseDrag (e);
}

void SnackVerbEditor::LogoLink::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        HyperlinkButton::mouseUp (e);
}
} // namespace sv
