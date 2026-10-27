#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

namespace p = snackverb::params;

namespace
{
struct JuceScope
{
    juce::ScopedJuceInitialiser_GUI init;
};

void setParam (SnackVerbProcessor& proc, const char* id, float plainValue)
{
    auto* param = proc.getValueTreeState().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

float getParam (SnackVerbProcessor& proc, const char* id)
{
    return proc.getValueTreeState().getRawParameterValue (id)->load();
}

const std::vector<const char*> allIds { p::mix, p::preDelay, p::size, p::decay, p::damping, p::lowCut, p::highCut,
                                        p::width, p::modulation, p::reverseMode, p::reverseSync, p::reverseDivision,
                                        p::reverseWindowMs, p::quality };
} // namespace

TEST_CASE ("All v1 parameters exist with sensible defaults", "[processor]")
{
    JuceScope juce;
    SnackVerbProcessor proc;
    for (auto* id : allIds)
        CHECK (proc.getValueTreeState().getParameter (id) != nullptr);
    CHECK (proc.getParameters().size() == static_cast<int> (allIds.size()));
    CHECK (getParam (proc, p::reverseMode) == 0.0f);
    CHECK (getParam (proc, p::quality) == 1.0f);
}

TEST_CASE ("State round-trips through get/setStateInformation", "[processor][state]")
{
    JuceScope juce;
    SnackVerbProcessor source;
    const std::vector<std::pair<const char*, float>> values {
        { p::mix, 72.0f },           { p::preDelay, 120.0f },  { p::size, 81.0f },     { p::decay, 7.5f },
        { p::damping, 12.0f },       { p::lowCut, 240.0f },    { p::highCut, 5400.0f }, { p::width, 135.0f },
        { p::modulation, 66.0f },    { p::reverseMode, 2.0f }, { p::reverseSync, 0.0f }, { p::reverseDivision, 3.0f },
        { p::reverseWindowMs, 750.0f }, { p::quality, 0.0f },
    };
    for (auto [id, v] : values)
        setParam (source, id, v);

    juce::MemoryBlock state;
    source.getStateInformation (state);
    REQUIRE (state.getSize() > 0);

    SnackVerbProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (auto [id, v] : values)
    {
        INFO (id);
        CHECK_THAT (getParam (restored, id), Catch::Matchers::WithinRel (v, 0.01f) || Catch::Matchers::WithinAbs (v, 0.01f));
    }
}

TEST_CASE ("Garbage state is ignored", "[processor][state]")
{
    JuceScope juce;
    SnackVerbProcessor proc;
    const auto before = getParam (proc, p::mix);
    const char junk[] = "definitely not a SnackVerb state";
    proc.setStateInformation (junk, sizeof (junk));
    CHECK (getParam (proc, p::mix) == before);
}

TEST_CASE ("Processor handles stereo, mono and oversized blocks without NaNs", "[processor]")
{
    JuceScope juce;
    SnackVerbProcessor proc;
    setParam (proc, p::mix, 100.0f);

    for (int channels : { 2, 1 })
    {
        INFO ("channels " << channels);
        const auto set = channels == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (set);
        layout.outputBuses.add (set);
        REQUIRE (proc.setBusesLayout (layout));

        proc.prepareToPlay (48000.0, 128);
        juce::MidiBuffer midi;
        // Hosts may send blocks larger than announced; the engine chunks internally.
        for (int blockSize : { 128, 64, 500, 1 })
        {
            juce::AudioBuffer<float> buffer (channels, blockSize);
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < blockSize; ++i)
                    buffer.setSample (ch, i, std::sin (0.01f * float (i)) * 0.5f);
            proc.processBlock (buffer, midi);
            for (int ch = 0; ch < channels; ++ch)
                for (int i = 0; i < blockSize; ++i)
                    REQUIRE (std::isfinite (buffer.getSample (ch, i)));
        }
        proc.releaseResources();
    }
}

TEST_CASE ("Reports zero latency and a tail while reverse is not implemented", "[processor]")
{
    JuceScope juce;
    SnackVerbProcessor proc;
    setParam (proc, p::decay, 10.0f);
    proc.prepareToPlay (48000.0, 128);
    CHECK (proc.getLatencySamples() == 0);
    CHECK (proc.getTailLengthSeconds() >= 10.0);
}
