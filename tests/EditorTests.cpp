#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace p = snackverb::params;
using Catch::Matchers::WithinAbs;

namespace
{
void setParam (SnackVerbProcessor& proc, const char* id, float value)
{
    auto* param = proc.getValueTreeState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

struct Fixture
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::TemporaryFile tempDir;
    SnackVerbProcessor proc;

    Fixture()
    {
        REQUIRE (tempDir.getFile().createDirectory().wasOk());
        proc.getPresetManager().setUserDirectory (tempDir.getFile());
    }
    ~Fixture() { tempDir.getFile().deleteRecursively(); }
};
} // namespace

TEST_CASE ("Editor opens at 960 x 600 and scales between 100 and 200 %", "[editor]")
{
    Fixture f;
    {
        auto editor = std::unique_ptr<SnackVerbEditor> (dynamic_cast<SnackVerbEditor*> (f.proc.createEditor()));
        REQUIRE (editor != nullptr);
        CHECK (editor->getWidth() == 960);
        CHECK (editor->getHeight() == 600);

        editor->setUiScale (1.5f);
        CHECK (editor->getWidth() == 1440);
        CHECK (editor->getHeight() == 900);
        CHECK_THAT (editor->getUiScale(), WithinAbs (1.5, 1.0e-4));

        editor->setUiScale (3.0f);
        CHECK (editor->getWidth() == 1920);
        editor->setUiScale (0.5f);
        CHECK (editor->getWidth() == 960);
        editor->setUiScale (1.25f);
    }

    // The scale is stored in the plug-in state and restored by the next editor.
    auto editor = std::unique_ptr<juce::AudioProcessorEditor> (f.proc.createEditor());
    CHECK (editor->getWidth() == 1200);
    CHECK (editor->getHeight() == 750);
}

TEST_CASE ("Editor renders off-screen with the display idle", "[editor]")
{
    Fixture f;
    auto editor = std::unique_ptr<SnackVerbEditor> (dynamic_cast<SnackVerbEditor*> (f.proc.createEditor()));
    REQUIRE (editor != nullptr);
    auto& faceplate = editor->getFaceplate();

    // Not on screen, so the display timer must not run.
    CHECK_FALSE (faceplate.getScope().isAnimating());

    for (auto mode : { 0.0f, 1.0f, 2.0f })
    {
        setParam (f.proc, p::reverseMode, mode);
        faceplate.getScope().advance (0.5f);
        faceplate.refreshNow();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        CHECK (image.getWidth() == 960);
        // The faceplate is royal blue around the centre of the bottom edge.
        const auto px = image.getPixelAt (480, 590);
        CHECK (px.getBlue() > px.getRed());
    }

    faceplate.openSaveDialog();
    faceplate.closeDialog();
    faceplate.openLoadDialog();
    faceplate.closeDialog();
}

TEST_CASE ("Reverse mode is marked experimental in the parameter names", "[editor][parameters]")
{
    Fixture f;
    auto* mode = dynamic_cast<juce::AudioParameterChoice*> (f.proc.getValueTreeState().getParameter (p::reverseMode));
    REQUIRE (mode != nullptr);
    CHECK_THAT (mode->getName (64).toStdString(), Catch::Matchers::ContainsSubstring ("Experimental"));
    CHECK (mode->choices[0] == "Off");
    CHECK (mode->choices[1] == "Swell (Experimental)");
    CHECK (mode->choices[2] == "True Reverse (Experimental)");
}

TEST_CASE ("Parameter text round-trips the display units", "[parameters]")
{
    Fixture f;
    auto& state = f.proc.getValueTreeState();
    auto plainFromText = [&] (const char* id, const char* text) {
        auto* param = state.getParameter (id);
        return param->convertFrom0to1 (param->getValueForText (text));
    };
    CHECK_THAT (plainFromText (p::decay, "500 ms"), WithinAbs (0.5, 0.01));
    CHECK_THAT (plainFromText (p::decay, "3.2 s"), WithinAbs (3.2, 0.01));
    CHECK_THAT (plainFromText (p::highCut, "2.5 kHz"), WithinAbs (2500.0, 1.0));
    CHECK_THAT (plainFromText (p::lowCut, "150 Hz"), WithinAbs (150.0, 1.0));
    CHECK_THAT (plainFromText (p::preDelay, "1.2 s"), WithinAbs (250.0, 0.01));
    CHECK_THAT (plainFromText (p::preDelay, "40 ms"), WithinAbs (40.0, 0.1));
}

TEST_CASE ("Preset manager tracks edits since the last load or save", "[presets][editor]")
{
    Fixture f;
    auto& presets = f.proc.getPresetManager();
    REQUIRE (presets.loadFactoryPreset ("Hall"));
    CHECK (presets.isCurrentPresetFactory());
    CHECK_FALSE (presets.isCurrentPresetModified());

    setParam (f.proc, p::mix, 77.0f);
    CHECK (presets.isCurrentPresetModified());

    REQUIRE (presets.saveUserPreset ("Edited Hall").wasOk());
    CHECK_FALSE (presets.isCurrentPresetFactory());
    CHECK_FALSE (presets.isCurrentPresetModified());

    // Restoring a session counts as clean even though it differs from the file on disk.
    setParam (f.proc, p::size, 10.0f);
    juce::MemoryBlock block;
    f.proc.getStateInformation (block);
    SnackVerbProcessor other;
    other.setStateInformation (block.getData(), static_cast<int> (block.getSize()));
    CHECK (other.getPresetManager().getCurrentPresetName() == "Edited Hall");
    CHECK_FALSE (other.getPresetManager().isCurrentPresetModified());
}

TEST_CASE ("Wet peak meter reports output and resets when read", "[editor][processor]")
{
    Fixture f;
    setParam (f.proc, p::mix, 100.0f);
    f.proc.prepareToPlay (48000.0, 256);
    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    for (int block = 0; block < 40; ++block)
    {
        buffer.clear();
        if (block == 0)
        {
            buffer.setSample (0, 0, 1.0f);
            buffer.setSample (1, 0, 1.0f);
        }
        f.proc.processBlock (buffer, midi);
        peak = std::max (peak, f.proc.consumeWetPeak());
    }
    CHECK (peak > 1.0e-4f);
    CHECK (f.proc.consumeWetPeak() <= 0.0f);
    f.proc.releaseResources();
}
