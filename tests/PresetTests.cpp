#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace p = snackverb::params;

namespace
{
float plain (SnackVerbProcessor& proc, const char* id) { return proc.getValueTreeState().getRawParameterValue (id)->load(); }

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
    snackverb::PresetManager& presets = proc.getPresetManager();

    Fixture()
    {
        REQUIRE (tempDir.getFile().createDirectory().wasOk());
        presets.setUserDirectory (tempDir.getFile());
    }
    ~Fixture() { tempDir.getFile().deleteRecursively(); }
};

juce::StringArray names (const juce::Array<snackverb::PresetInfo>& list)
{
    juce::StringArray result;
    for (const auto& info : list)
        result.add (info.name);
    return result;
}
} // namespace

TEST_CASE ("Factory presets are compiled in and ordered", "[presets]")
{
    Fixture f;
    const auto factory = f.presets.getFactoryPresets();
    REQUIRE (factory.size() >= 10);
    CHECK (factory.getFirst().name == "Hall");
    const auto list = names (factory);
    for (auto* required : { "Hall", "Room", "Plate", "Reverse Swell", "Reverse Hit" })
        CHECK (list.contains (required));
    for (const auto& info : factory)
    {
        CHECK (info.isFactory);
        CHECK (info.category.isNotEmpty());
    }
}

TEST_CASE ("Loading a factory preset sets every parameter", "[presets]")
{
    Fixture f;
    setParam (f.proc, p::mix, 99.0f);
    REQUIRE (f.presets.loadFactoryPreset ("Reverse Hit"));
    CHECK (f.presets.getCurrentPresetName() == "Reverse Hit");
    CHECK (plain (f.proc, p::reverseMode) == 2.0f);
    CHECK_THAT (plain (f.proc, p::mix), Catch::Matchers::WithinAbs (50.0, 0.05));
    CHECK_THAT (plain (f.proc, p::lowCut), Catch::Matchers::WithinAbs (200.0, 0.5));

    REQUIRE (f.presets.loadFactoryPreset ("Eco Hall"));
    CHECK (plain (f.proc, p::quality) == 0.0f);
    CHECK (plain (f.proc, p::reverseMode) == 0.0f);
    CHECK_FALSE (f.presets.loadFactoryPreset ("No Such Preset"));
}

TEST_CASE ("Every factory preset processes cleanly", "[presets]")
{
    Fixture f;
    juce::MidiBuffer midi;
    juce::Random rng (3);
    for (const auto& info : f.presets.getFactoryPresets())
    {
        INFO (info.name);
        REQUIRE (f.presets.loadPreset (info));
        f.proc.prepareToPlay (48000.0, 256);
        juce::AudioBuffer<float> buffer (2, 256);
        for (int block = 0; block < 200; ++block)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i)
                    buffer.setSample (ch, i, block < 20 ? rng.nextFloat() - 0.5f : 0.0f);
            f.proc.processBlock (buffer, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i)
                    REQUIRE (std::isfinite (buffer.getSample (ch, i)));
        }
        f.proc.releaseResources();
    }
}

TEST_CASE ("User presets save, list, load, overwrite and delete", "[presets]")
{
    Fixture f;
    CHECK (f.presets.getUserPresets().isEmpty());

    setParam (f.proc, p::decay, 7.25f);
    setParam (f.proc, p::reverseMode, 1.0f);
    setParam (f.proc, p::width, 140.0f);
    REQUIRE (f.presets.saveUserPreset ("My Big Swell").wasOk());
    CHECK (f.presets.getCurrentPresetName() == "My Big Swell");
    CHECK (f.tempDir.getFile().getChildFile ("My Big Swell.xml").existsAsFile());
    CHECK (f.presets.userPresetExists ("My Big Swell"));

    REQUIRE (f.presets.loadFactoryPreset ("Room"));
    REQUIRE (f.presets.loadUserPreset ("My Big Swell"));
    CHECK_THAT (plain (f.proc, p::decay), Catch::Matchers::WithinAbs (7.25, 0.01));
    CHECK (plain (f.proc, p::reverseMode) == 1.0f);
    CHECK_THAT (plain (f.proc, p::width), Catch::Matchers::WithinAbs (140.0, 0.05));

    // Saving under the same name overwrites rather than duplicating.
    setParam (f.proc, p::decay, 2.0f);
    REQUIRE (f.presets.saveUserPreset ("My Big Swell").wasOk());
    REQUIRE (f.presets.getUserPresets().size() == 1);
    REQUIRE (f.presets.loadUserPreset ("My Big Swell"));
    CHECK_THAT (plain (f.proc, p::decay), Catch::Matchers::WithinAbs (2.0, 0.01));

    REQUIRE (f.presets.deleteUserPreset ("My Big Swell"));
    CHECK (f.presets.getUserPresets().isEmpty());
    CHECK_FALSE (f.presets.deleteUserPreset ("My Big Swell"));
}

TEST_CASE ("Preset names are sanitised and empty names rejected", "[presets]")
{
    Fixture f;
    CHECK (f.presets.saveUserPreset ("   ").failed());
    REQUIRE (f.presets.saveUserPreset ("Drums: Big/Wide?").wasOk());
    const auto user = f.presets.getUserPresets();
    REQUIRE (user.size() == 1);
    CHECK (user[0].name == "Drums: Big/Wide?");
    CHECK (user[0].file.getParentDirectory() == f.tempDir.getFile());
    CHECK (f.presets.loadUserPreset ("Drums: Big/Wide?"));
}

TEST_CASE ("User listing ignores the installer's Factory folder and foreign XML", "[presets]")
{
    Fixture f;
    auto factoryDir = f.tempDir.getFile().getChildFile (snackverb::PresetManager::factorySubfolder);
    REQUIRE (factoryDir.createDirectory().wasOk());
    REQUIRE (f.presets.savePresetFile (factoryDir.getChildFile ("Hall.xml"), "Hall").wasOk());
    REQUIRE (f.tempDir.getFile().getChildFile ("notes.xml").replaceWithText ("<SomethingElse/>"));
    REQUIRE (f.tempDir.getFile().getChildFile ("broken.xml").replaceWithText ("this is not xml"));
    CHECK (f.presets.getUserPresets().isEmpty());
    // The installed copy is still loadable as a file (for a Load dialog).
    CHECK (f.presets.loadPresetFile (factoryDir.getChildFile ("Hall.xml")));
}

TEST_CASE ("Missing parameters in a preset fall back to defaults", "[presets]")
{
    Fixture f;
    setParam (f.proc, p::modulation, 90.0f);
    auto xml = juce::parseXML ("<SnackVerbPreset name=\"Partial\" version=\"1\"><Param id=\"mix\" value=\"64\"/></SnackVerbPreset>");
    REQUIRE (xml != nullptr);
    REQUIRE (f.presets.applyPresetXml (*xml));
    CHECK_THAT (plain (f.proc, p::mix), Catch::Matchers::WithinAbs (64.0, 0.05));
    CHECK_THAT (plain (f.proc, p::modulation), Catch::Matchers::WithinAbs (25.0, 0.05));
    CHECK_FALSE (f.presets.applyPresetXml (juce::XmlElement ("Nope")));
}

TEST_CASE ("Next and previous walk factory then user presets and wrap", "[presets]")
{
    Fixture f;
    REQUIRE (f.presets.saveUserPreset ("Zed").wasOk());
    const auto all = f.presets.getAllPresets();
    REQUIRE (all.getLast().name == "Zed");

    REQUIRE (f.presets.loadFactoryPreset (all[0].name));
    REQUIRE (f.presets.loadNext());
    CHECK (f.presets.getCurrentPresetName() == all[1].name);
    REQUIRE (f.presets.loadPrevious());
    REQUIRE (f.presets.loadPrevious());
    CHECK (f.presets.getCurrentPresetName() == "Zed");
    REQUIRE (f.presets.loadNext());
    CHECK (f.presets.getCurrentPresetName() == all[0].name);
}

TEST_CASE ("Current preset name survives a session save and restore", "[presets][state]")
{
    Fixture f;
    REQUIRE (f.presets.loadFactoryPreset ("Plate"));
    juce::MemoryBlock state;
    f.proc.getStateInformation (state);

    SnackVerbProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (restored.getPresetManager().getCurrentPresetName() == "Plate");
}
