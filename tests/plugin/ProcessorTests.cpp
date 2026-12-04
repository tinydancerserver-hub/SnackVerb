#include "TestHelpers.h"

#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace sv;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

TEST_CASE ("Every parameter exists with a sensible default", "[processor][params]")
{
    SnackVerbProcessor p;
    for (const auto& id : params::allIds())
    {
        INFO (id);
        auto* param = p.getState().getParameter (id);
        REQUIRE (param != nullptr);
        CHECK (param->getDefaultValue() >= 0.0f);
        CHECK (param->getDefaultValue() <= 1.0f);
    }
    CHECK (p.getParameters().size() == params::allIds().size());
    CHECK (test::getParam (p, params::id::flavour) == float (dsp::Flavour::chewy));
}

TEST_CASE ("Parameter text round-trips through the host's text entry", "[processor][params]")
{
    SnackVerbProcessor p;
    for (auto* param : p.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param);
        REQUIRE (ranged != nullptr);
        for (float v : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f })
        {
            const auto text = ranged->getText (v, 64);
            const float back = ranged->getValueForText (text);
            INFO (ranged->getParameterID() << " " << v << " -> '" << text << "' -> " << back);
            // Text is rounded for display, so compare the displayed text again.
            CHECK (ranged->getText (back, 64) == text);
        }
    }
}

TEST_CASE ("State round-trips, including preset name, Mix Lock and zoom", "[processor][state]")
{
    SnackVerbProcessor a;
    test::setParam (a, params::id::flavour, 3.0f);
    test::setParam (a, params::id::decay, 7.5f);
    test::setParam (a, params::id::shape, 1.0f);
    test::setParam (a, params::id::width, 160.0f);
    a.setMixLocked (true);
    a.setEditorScale (1.5f);

    juce::MemoryBlock state;
    a.getStateInformation (state);

    SnackVerbProcessor b;
    b.setStateInformation (state.getData(), int (state.getSize()));
    for (const auto& id : params::allIds())
    {
        INFO (id);
        CHECK_THAT (test::getParam (b, id), WithinRel (test::getParam (a, id), 1.0e-4f));
    }
    CHECK (b.isMixLocked());
    CHECK (b.getEditorScale() == 1.5f);
}

TEST_CASE ("A session without a parameter loads it at its default", "[processor][state]")
{
    SnackVerbProcessor a;
    test::setParam (a, params::id::duck, 80.0f);
    test::setParam (a, params::id::mix, 70.0f);
    auto tree = a.getState().copyState();
    tree.removeChild (tree.getChildWithProperty ("id", params::id::duck), nullptr);
    juce::MemoryBlock block;
    a.copyXmlToBinary (*tree.createXml(), block);

    SnackVerbProcessor b;
    test::setParam (b, params::id::duck, 50.0f); // must not survive the load
    b.setStateInformation (block.getData(), int (block.getSize()));
    CHECK (test::getParam (b, params::id::duck) == 0.0f);
    CHECK_THAT (test::getParam (b, params::id::mix), WithinRel (70.0f, 1.0e-4f));
}

TEST_CASE ("Garbage state is ignored", "[processor][state]")
{
    SnackVerbProcessor p;
    test::setParam (p, params::id::mix, 42.0f);
    const char junk[] = "definitely not a plug-in state";
    p.setStateInformation (junk, int (sizeof (junk)));
    CHECK_THAT (test::getParam (p, params::id::mix), WithinRel (42.0f, 1.0e-4f));
}

TEST_CASE ("Supports mono, stereo and mono-to-stereo", "[processor][layout]")
{
    SnackVerbProcessor p;
    using Set = juce::AudioChannelSet;
    auto layout = [] (Set in, Set out) {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.outputBuses.add (out);
        return l;
    };
    CHECK (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::stereo())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::mono(), Set::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::mono(), Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::mono())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::create5point1(), Set::create5point1())));
}

TEST_CASE ("Processes any block size, including bigger than announced", "[processor]")
{
    const int block = GENERATE (1, 17, 128, 1024, 3000);
    const double rate = GENERATE (44100.0, 96000.0);
    SnackVerbProcessor p;
    p.setPlayConfigDetails (2, 2, rate, 512);
    p.prepareToPlay (rate, 512);

    juce::AudioBuffer<float> buffer (2, int (rate));
    juce::Random r (1);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            buffer.setSample (ch, i, (r.nextFloat() * 2.0f - 1.0f) * 0.5f);

    test::processInBlocks (p, buffer, block);
    INFO ("block " << block << " rate " << rate);
    CHECK (test::allFinite (buffer));
    CHECK (buffer.getMagnitude (0, buffer.getNumSamples()) < 10.0f);
}

TEST_CASE ("Mono processing gives a sensible output", "[processor][layout]")
{
    SnackVerbProcessor p;
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::mono());
    l.outputBuses.add (juce::AudioChannelSet::mono());
    REQUIRE (p.setBusesLayout (l));
    p.prepareToPlay (48000.0, 256);

    juce::AudioBuffer<float> buffer (1, 48000);
    buffer.clear();
    buffer.setSample (0, 0, 1.0f);
    test::processInBlocks (p, buffer, 256);
    CHECK (test::allFinite (buffer));
    CHECK (buffer.getRMSLevel (0, 4800, 24000) > 1.0e-4f); // the tail is there
}

TEST_CASE ("No latency outside Reverse, and an honest tail length", "[processor]")
{
    SnackVerbProcessor p;
    test::setParam (p, params::id::decay, 4.0f);
    p.prepareToPlay (48000.0, 256);
    CHECK (p.getLatencySamples() == 0);
    CHECK (p.getTailLengthSeconds() >= 4.0);
    CHECK (p.getTailLengthSeconds() < 10.0);
}

TEST_CASE ("Mix at 0 is a clean bypass", "[processor]")
{
    SnackVerbProcessor p;
    test::setParam (p, params::id::mix, 0.0f);
    p.prepareToPlay (48000.0, 256);
    juce::AudioBuffer<float> buffer (2, 4800), original;
    juce::Random r (5);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            buffer.setSample (ch, i, r.nextFloat() - 0.5f);
    original.makeCopyOf (buffer);
    test::processInBlocks (p, buffer, 256);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            REQUIRE (buffer.getSample (ch, i) == original.getSample (ch, i));
}

TEST_CASE ("Synced pre-delay follows the host tempo", "[processor][sync]")
{
    SnackVerbProcessor p;
    test::TestPlayHead head;
    head.bpm = 100.0;
    p.setPlayHead (&head);
    test::setParam (p, params::id::preDelaySync, 1.0f);
    test::setParam (p, params::id::preDelayNote, 9.0f); // 1/4 note = 600 ms at 100 BPM
    test::setParam (p, params::id::mix, 100.0f);
    test::setParam (p, params::id::flavour, 2.0f); // Crumbly: early reflections arrive fast
    p.prepareToPlay (48000.0, 128);

    juce::AudioBuffer<float> buffer (2, 48000);
    buffer.clear();
    buffer.setSample (0, 0, 1.0f);
    buffer.setSample (1, 0, 1.0f);
    test::processInBlocks (p, buffer, 128);

    int first = -1;
    for (int i = 0; i < buffer.getNumSamples() && first < 0; ++i)
        if (std::abs (buffer.getSample (0, i)) > 1.0e-4f)
            first = i;
    INFO ("first wet sample at " << first);
    CHECK (first >= int (0.6 * 48000) - 64);
    CHECK (first < int (0.6 * 48000) + 48 * 5); // within the first reflection or so
}
