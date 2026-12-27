#include "TestHelpers.h"
#include "gui/PluginEditor.h"

#include <catch2/catch_approx.hpp>

using namespace sv;

TEST_CASE ("The editor opens at every zoom and renders", "[editor]")
{
    SnackVerbProcessor p;
    p.prepareToPlay (48000.0, 256);
    for (float scale : { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f })
    {
        p.setEditorScale (scale);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        REQUIRE (editor != nullptr);
        INFO ("scale " << scale);
        CHECK (editor->getWidth() == juce::roundToInt (SnackVerbEditor::baseWidth * scale));
        CHECK (editor->getHeight() == juce::roundToInt (SnackVerbEditor::baseHeight * scale));
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        CHECK (image.getWidth() == editor->getWidth());
        p.editorBeingDeleted (editor.get());
    }
}

TEST_CASE ("Editor zoom is saved with the session", "[editor][state]")
{
    SnackVerbProcessor p;
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
        dynamic_cast<SnackVerbEditor&> (*editor).setScale (1.25f);
        p.editorBeingDeleted (editor.get());
    }
    juce::MemoryBlock state;
    p.getStateInformation (state);
    SnackVerbProcessor q;
    q.setStateInformation (state.getData(), int (state.getSize()));
    CHECK (q.getEditorScale() == 1.25f);
}

TEST_CASE ("The logo links to the Snack Pack website", "[editor]")
{
    SnackVerbProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    auto& e = dynamic_cast<SnackVerbEditor&> (*editor);
    auto& logo = e.getLogo();
    CHECK (logo.getURL().toString (true) == "https://www.snackpackdjs.com");
    // It's on top where the logo is drawn, and stays clear of the name.
    CHECK (e.getContent().getComponentAt (55, 38) == &logo);
    CHECK (e.getContent().getComponentAt (120, 38) == &e.getContent());
    // The DAW's space bar must not open the website.
    CHECK_FALSE (logo.getWantsKeyboardFocus());
    CHECK_FALSE (logo.getMouseClickGrabsKeyboardFocus());
    p.editorBeingDeleted (editor.get());
}

TEST_CASE ("The right-click menu has the version and the website", "[editor]")
{
    SnackVerbProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    const auto menu = dynamic_cast<SnackVerbEditor&> (*editor).createZoomMenu();
    bool version = false, website = false;
    int zooms = 0;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
    {
        const auto& item = it.getItem();
        version = version || item.text.contains (SNACKVERB_VERSION);
        website = website || (item.itemID == SnackVerbEditor::websiteItemId && item.isEnabled && item.text.contains ("www.snackpackdjs.com"));
        zooms += item.itemID >= 75 ? 1 : 0;
    }
    CHECK (version);
    CHECK (website);
    CHECK (zooms == 5);
    p.editorBeingDeleted (editor.get());
}

TEST_CASE ("The display doesn't run its timer while hidden", "[editor][cpu]")
{
    SnackVerbProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    // Not on the desktop, so not showing: no repaint timer.
    CHECK (dynamic_cast<SnackVerbEditor&> (*editor).getDisplay().getTimerRate() == 0);
    p.editorBeingDeleted (editor.get());
}

TEST_CASE ("Preset browser search filters the list", "[editor][presets]")
{
    SnackVerbProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    auto& e = dynamic_cast<SnackVerbEditor&> (*editor);
    e.openPresetBrowser();
    auto* browser = e.getPresetBrowser();
    REQUIRE (browser != nullptr);
    const int all = browser->getNumVisible();
    CHECK (all == int (p.getPresets().getPresets().size()));

    browser->search.setText ("plate", false);
    browser->rebuild(); // TextEditor change callbacks are asynchronous
    CHECK (browser->getNumVisible() >= 2);
    CHECK (browser->getNumVisible() < all);

    browser->search.setText ("drums room", false);
    browser->rebuild(); // every word must match
    CHECK (browser->getNumVisible() >= 1);

    browser->search.setText ("zzzz", false);
    browser->rebuild(); // TextEditor change callbacks are asynchronous
    CHECK (browser->getNumVisible() == 0);
    p.editorBeingDeleted (editor.get());
}

// Hidden (run with "[screenshot]"): saves the editor at 100 % as a PNG, for
// checking the layout by eye. Set SNACKVERB_SCREENSHOT to the output path.
TEST_CASE ("Editor screenshot", "[.][screenshot]")
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("SNACKVERB_SCREENSHOT", "snackverb-editor.png");
    SnackVerbProcessor p;
    p.prepareToPlay (48000.0, 256);
    p.setEditorScale (1.0f);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    REQUIRE (editor != nullptr);
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
    juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (path));
    file.deleteFile();
    juce::FileOutputStream out (file);
    REQUIRE (out.openedOk());
    CHECK (juce::PNGImageFormat().writeImageToStream (image, out));

    // And the EQ view, with two cuts on, next to it (name-eq.png).
    namespace id = params::id;
    test::setParam (p, id::cutOn[0], 1.0f);
    test::setParam (p, id::cutOn[2], 1.0f);
    test::setParam (p, id::cutDepth[2], -24.0f);
    auto& display = dynamic_cast<SnackVerbEditor&> (*editor).getDisplay();
    display.setMode (gui::Display::Mode::eq);
    const auto eq = editor->createComponentSnapshot (editor->getLocalBounds());
    juce::File eqFile (file.getSiblingFile (file.getFileNameWithoutExtension() + "-eq.png"));
    eqFile.deleteFile();
    juce::FileOutputStream eqOut (eqFile);
    REQUIRE (eqOut.openedOk());
    CHECK (juce::PNGImageFormat().writeImageToStream (eq, eqOut));

    // And the PULSE view, on, dipping level and tone (name-pulse.png).
    test::setParam (p, id::pulseOn, 1.0f);
    test::setParam (p, id::pulseTarget, 2.0f);
    display.setMode (gui::Display::Mode::pulse);
    const auto pulse = editor->createComponentSnapshot (editor->getLocalBounds());
    juce::File pulseFile (file.getSiblingFile (file.getFileNameWithoutExtension() + "-pulse.png"));
    pulseFile.deleteFile();
    juce::FileOutputStream pulseOut (pulseFile);
    REQUIRE (pulseOut.openedOk());
    CHECK (juce::PNGImageFormat().writeImageToStream (pulse, pulseOut));
    p.editorBeingDeleted (editor.get());
}

TEST_CASE ("Dragging the display's handles sets the parameters", "[editor][display]")
{
    using T = gui::Display::Target;
    namespace id = params::id;
    SnackVerbProcessor p;
    p.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    auto& d = dynamic_cast<SnackVerbEditor&> (*editor).getDisplay();
    REQUIRE (d.getMode() == gui::Display::Mode::decay);

    SECTION ("each handle is found where it's drawn")
    {
        for (auto t : { T::preDelay, T::decay })
        {
            const auto pos = d.handlePosition (t);
            REQUIRE (pos);
            CHECK (d.targetAt (*pos) == t);
        }
        CHECK_FALSE (d.handlePosition (T::time)); // Shape is off
        CHECK_FALSE (d.handlePosition (T::cut1)); // not in this view
    }

    SECTION ("decay: drag right for longer, double-click to reset")
    {
        const float before = test::getParam (p, id::decay);
        REQUIRE (d.beginDrag (T::decay));
        d.dragBy ({ 40.0f, 0.0f });
        d.endDrag();
        CHECK (test::getParam (p, id::decay) > before + 0.1f);
        d.activate (T::decay);
        CHECK (test::getParam (p, id::decay) == Catch::Approx (2.5f));
    }

    SECTION ("pre-delay with Sync on snaps to note lengths")
    {
        test::setParam (p, id::preDelaySync, 1.0f);
        const float ms = test::getParam (p, id::preDelay);
        REQUIRE (d.beginDrag (T::preDelay));
        d.dragBy ({ 300.0f, 0.0f });
        d.endDrag();
        CHECK (test::getParam (p, id::preDelayNote) == 9.0f); // the longest, 1/4
        CHECK (test::getParam (p, id::preDelay) == ms);       // the free time is untouched
    }

    SECTION ("reverse time: drag left for a longer note")
    {
        test::setParam (p, id::shape, 2.0f);
        test::setParam (p, id::shapeSync, 1.0f);
        test::setParam (p, id::shapeNote, 2.0f); // 1/4
        REQUIRE (d.beginDrag (T::time));
        d.dragBy ({ -400.0f, 0.0f });
        d.endDrag();
        CHECK (test::getParam (p, id::shapeNote) > 2.0f);
    }

    SECTION ("EQ: drag a cut to switch it on, double-click it off, scroll for width")
    {
        d.setMode (gui::Display::Mode::eq);
        CHECK_FALSE (d.handlePosition (T::decay));
        REQUIRE (test::getParam (p, id::cutOn[0]) == 0.0f);
        const auto pos = d.handlePosition (T::cut1);
        REQUIRE (pos);
        CHECK (d.targetAt (*pos) == T::cut1);

        REQUIRE (d.beginDrag (T::cut1));
        d.dragBy ({ 30.0f, 20.0f }); // up in frequency, deeper
        d.endDrag();
        CHECK (test::getParam (p, id::cutOn[0]) == 1.0f);
        CHECK (test::getParam (p, id::cutFreq[0]) > 220.0f);
        CHECK (test::getParam (p, id::cutDepth[0]) < -18.0f);

        d.activate (T::cut1);
        CHECK (test::getParam (p, id::cutOn[0]) == 0.0f);

        const float q = test::getParam (p, id::cutQ[1]);
        d.nudgeWidth (T::cut2, 1.0f);
        CHECK (test::getParam (p, id::cutQ[1]) > q);

        REQUIRE (d.beginDrag (T::lowCut));
        d.dragBy ({ 25.0f, 0.0f });
        d.endDrag();
        CHECK (test::getParam (p, id::lowCut) > 80.0f);
    }

    SECTION ("PULSE: drag the dip to switch Pulse on, set depth and offset; double-click resets")
    {
        d.setMode (gui::Display::Mode::pulse);
        CHECK_FALSE (d.handlePosition (T::decay));
        CHECK_FALSE (d.handlePosition (T::cut1));
        REQUIRE (test::getParam (p, id::pulseOn) == 0.0f);
        const auto pos = d.handlePosition (T::pulseDip);
        REQUIRE (pos);
        CHECK (d.targetAt (*pos) == T::pulseDip);

        // 1/4 note Pump over a bar: a beat is a quarter of the plot. Find the
        // plot's width from where the dip lands after a known offset.
        REQUIRE (d.beginDrag (T::pulseDip));
        d.dragBy ({ 0.0f, 15.0f }); // down: deeper
        d.endDrag();
        CHECK (test::getParam (p, id::pulseOn) == 1.0f);
        CHECK (test::getParam (p, id::pulseDepth) > 70.0f);
        CHECK (test::getParam (p, id::pulseOffset) == Catch::Approx (0.0f).margin (1.0f));

        test::setParam (p, id::pulseOffset, 90.0f);
        const auto quarterBeat = d.handlePosition (T::pulseDip)->x - pos->x;
        REQUIRE (quarterBeat > 10.0f);
        test::setParam (p, id::pulseOffset, 0.0f);

        REQUIRE (d.beginDrag (T::pulseDip));
        d.dragBy ({ 2.0f * quarterBeat, 0.0f }); // half a beat later
        d.endDrag();
        CHECK (test::getParam (p, id::pulseOffset) == Catch::Approx (180.0f).margin (2.0f));

        d.activate (T::pulseDip);
        CHECK (test::getParam (p, id::pulseDepth) == Catch::Approx (70.0f));
        CHECK (test::getParam (p, id::pulseOffset) == Catch::Approx (0.0f));
    }

    p.editorBeingDeleted (editor.get());
}
