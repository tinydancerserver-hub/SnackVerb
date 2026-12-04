#include "TestHelpers.h"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace sv;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
struct TempFolder
{
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("SnackVerbTests-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
    TempFolder() { dir.createDirectory(); }
    ~TempFolder() { dir.deleteRecursively(); }
};
} // namespace

TEST_CASE ("Factory presets load and set every parameter", "[presets]")
{
    SnackVerbProcessor p;
    TempFolder tmp;
    auto& pm = p.getPresets();
    pm.setUserFolder (tmp.dir);

    const auto& presets = pm.getPresets();
    REQUIRE (presets.size() >= 15);

    juce::StringArray names;
    for (int i = 0; i < int (presets.size()); ++i)
    {
        const auto& preset = presets[size_t (i)];
        INFO (preset.name);
        CHECK (preset.factory);
        CHECK_FALSE (names.contains (preset.name, true));
        names.add (preset.name);
        CHECK (preset.values.size() == size_t (params::allIds().size()));

        REQUIRE (pm.load (i));
        CHECK (pm.getCurrentName() == preset.name);
        CHECK_FALSE (pm.isDirty());
        for (const auto& [id, value] : preset.values)
        {
            INFO (id);
            // Relative tolerance, plus an absolute one for values at zero: the
            // round trip through the 0-1 range isn't bit-exact on every platform.
            CHECK_THAT (test::getParam (p, id), WithinRel (value, 1.0e-3f) || WithinAbs (value, 1.0e-4f));
        }
    }
}

TEST_CASE ("Every factory preset plays without blowing up", "[presets]")
{
    SnackVerbProcessor p;
    p.prepareToPlay (48000.0, 256);
    for (int i = 0; i < int (p.getPresets().getPresets().size()); ++i)
    {
        p.getPresets().load (i);
        juce::AudioBuffer<float> buffer (2, 24000);
        juce::Random r (i);
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < 4800; ++s)
                buffer.setSample (ch, s, r.nextFloat() - 0.5f);
        for (int ch = 0; ch < 2; ++ch)
            buffer.clear (ch, 4800, 24000 - 4800);
        test::processInBlocks (p, buffer, 256);
        INFO (p.getPresets().getCurrentName());
        CHECK (test::allFinite (buffer));
        CHECK (buffer.getMagnitude (0, 24000) < 8.0f);
    }
}

TEST_CASE ("Save, reload, dirty flag and delete a user preset", "[presets]")
{
    SnackVerbProcessor p;
    TempFolder tmp;
    auto& pm = p.getPresets();
    pm.setUserFolder (tmp.dir);
    const auto factoryCount = pm.getPresets().size();

    test::setParam (p, params::id::decay, 6.5f);
    test::setParam (p, params::id::flavour, 4.0f);
    REQUIRE (pm.save ("My Lo-Fi", "FX").isEmpty());
    CHECK (pm.getPresets().size() == factoryCount + 1);
    CHECK (pm.getCurrentName() == "My Lo-Fi");
    CHECK_FALSE (pm.isDirty());
    CHECK (tmp.dir.getChildFile (juce::String ("My Lo-Fi") + PresetManager::fileExtension).existsAsFile());

    test::setParam (p, params::id::decay, 1.0f);
    CHECK (pm.isDirty());

    REQUIRE (pm.loadByName ("My Lo-Fi"));
    CHECK_THAT (test::getParam (p, params::id::decay), WithinRel (6.5f, 1.0e-3f));
    CHECK_FALSE (pm.isDirty());

    // Factory names are protected.
    CHECK (pm.save ("Vocal Plate", "User").isNotEmpty());
    CHECK (pm.save ("   ", "User").isNotEmpty());

    REQUIRE (pm.remove (pm.getCurrentIndex()));
    CHECK (pm.getPresets().size() == factoryCount);
    CHECK_FALSE (pm.remove (0)); // factory presets can't be deleted
}

TEST_CASE ("Mix Lock keeps the mix when changing presets", "[presets]")
{
    SnackVerbProcessor p;
    auto& pm = p.getPresets();
    test::setParam (p, params::id::mix, 100.0f);
    pm.setMixLock (true);
    pm.load (0);
    CHECK_THAT (test::getParam (p, params::id::mix), WithinRel (100.0f, 1.0e-4f));
    CHECK_FALSE (pm.isDirty());
    pm.setMixLock (false);
    pm.load (1);
    CHECK (test::getParam (p, params::id::mix) < 99.0f);
}

TEST_CASE ("Next and previous wrap around", "[presets]")
{
    SnackVerbProcessor p;
    auto& pm = p.getPresets();
    const int n = int (pm.getPresets().size());
    pm.load (n - 1);
    pm.step (1);
    CHECK (pm.getCurrentIndex() == 0);
    pm.step (-1);
    CHECK (pm.getCurrentIndex() == n - 1);
}

TEST_CASE ("A preset missing parameters loads them at their defaults", "[presets]")
{
    SnackVerbProcessor p;
    TempFolder tmp;
    auto& pm = p.getPresets();
    pm.setUserFolder (tmp.dir);
    test::setParam (p, params::id::duck, 60.0f);

    const auto file = tmp.dir.getChildFile ("Old.xml");
    file.replaceWithText (R"(<SnackVerbPreset name="Old One" category="User" version="1"><Param id="decay" value="4"/></SnackVerbPreset>)");
    REQUIRE (pm.import (file).isEmpty());
    CHECK (pm.getCurrentName() == "Old One");
    CHECK_THAT (test::getParam (p, params::id::decay), WithinRel (4.0f, 1.0e-3f));
    CHECK (test::getParam (p, params::id::duck) == 0.0f);

    const auto junk = tmp.dir.getChildFile ("junk.xml");
    junk.replaceWithText ("<NotAPreset/>");
    CHECK (pm.import (junk).isNotEmpty());
}

TEST_CASE ("A session remembers its preset and whether it was edited", "[presets][state]")
{
    SnackVerbProcessor a;
    a.getPresets().loadByName ("Concert Hall");
    test::setParam (a, params::id::decay, 9.0f);
    juce::MemoryBlock state;
    a.getStateInformation (state);

    SnackVerbProcessor b;
    b.setStateInformation (state.getData(), int (state.getSize()));
    CHECK (b.getPresets().getCurrentName() == "Concert Hall");
    CHECK (b.getPresets().isDirty());
    CHECK_THAT (test::getParam (b, params::id::decay), WithinRel (9.0f, 1.0e-3f));
}
