#include "TestHelpers.h"
#include "gui/PluginEditor.h"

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
    p.editorBeingDeleted (editor.get());
}
