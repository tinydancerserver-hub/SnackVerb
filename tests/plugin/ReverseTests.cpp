// Reverse mode: latency, alignment of the reversed tail with the dry hit,
// and the rules for when the window (and so the latency) may change.

#include "TestHelpers.h"

#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace sv;

namespace
{
constexpr double rate = 48000.0;
constexpr int block = 256;

void setupReverse (SnackVerbProcessor& p, float windowMs, int flavour = 1)
{
    test::setParam (p, params::id::shape, 2.0f);
    test::setParam (p, params::id::shapeSync, 0.0f);
    test::setParam (p, params::id::shapeTime, windowMs);
    test::setParam (p, params::id::flavour, float (flavour));
    test::setParam (p, params::id::preDelay, 0.0f);
    test::setParam (p, params::id::lowCut, 20.0f);
}

double energy (const juce::AudioBuffer<float>& b, int from, int to)
{
    double e = 0.0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = juce::jmax (0, from); i < juce::jmin (to, b.getNumSamples()); ++i)
            e += double (b.getSample (ch, i)) * b.getSample (ch, i);
    return e;
}
} // namespace

TEST_CASE ("Reverse reports one window of latency", "[reverse]")
{
    SnackVerbProcessor p;
    setupReverse (p, 500.0f);
    p.prepareToPlay (rate, block);
    CHECK (p.getLatencySamples() == int (0.5 * rate));
    CHECK (p.getTailLengthSeconds() > 0.5);
}

TEST_CASE ("The reversed tail rises into the hit and the hit stays on the grid", "[reverse]")
{
    const int flavour = GENERATE (range (0, dsp::numFlavours));
    const float windowMs = GENERATE (250.0f, 1000.0f);
    SnackVerbProcessor p;
    setupReverse (p, windowMs, flavour);
    test::setParam (p, params::id::mix, 50.0f);
    test::setParam (p, params::id::decay, 3.0f);
    p.prepareToPlay (rate, block);
    REQUIRE (test::waitForReverse (p, block));

    const int window = p.getLatencySamples();
    REQUIRE (window == int (windowMs * 0.001 * rate));

    // An impulse at sample 0 of this buffer.
    juce::AudioBuffer<float> buffer (2, window * 2 + int (rate * 0.5));
    buffer.clear();
    buffer.setSample (0, 0, 1.0f);
    buffer.setSample (1, 0, 1.0f);
    test::processInBlocks (p, buffer, block);

    // The dry hit comes out exactly one window later (equal-power mix at 50 %).
    const float dryGain = std::cos (0.25f * juce::MathConstants<float>::pi);
    INFO (dsp::flavourInfo[size_t (flavour)].name << ", window " << windowMs << " ms");
    CHECK (std::abs (buffer.getSample (0, window) - dryGain) < 0.2f);

    // Wet energy builds up towards the hit: the last quarter before it holds
    // far more than the first quarter, and almost nothing follows it.
    const double firstQuarter = energy (buffer, 0, window / 4);
    const double lastQuarter = energy (buffer, window * 3 / 4, window - 8);
    const double before = energy (buffer, 0, window - 8);
    const double after = energy (buffer, window + 64, window * 2);
    INFO ("first quarter " << firstQuarter << ", last quarter " << lastQuarter << ", before " << before << ", after " << after);
    CHECK (lastQuarter > firstQuarter * 4.0);
    CHECK (before > 1.0e-3);
    CHECK (after < before * 0.1);
}

TEST_CASE ("Switching in and out of Reverse fades instead of clicking", "[reverse]")
{
    SnackVerbProcessor p;
    test::setParam (p, params::id::mix, 0.0f); // dry only, so any click is the switch
    p.prepareToPlay (rate, block);

    // A whole number of blocks: the loop below always processes full blocks.
    juce::AudioBuffer<float> buffer (2, block * 188);
    for (int i = 0; i < buffer.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch)
            buffer.setSample (ch, i, 0.5f * std::sin (2.0f * juce::MathConstants<float>::pi * 110.0f * float (i) / float (rate)));

    juce::MidiBuffer midi;
    float maxStep = 0.0f, last = 0.0f;
    for (int start = 0; start < buffer.getNumSamples(); start += block)
    {
        if (start == block * 40)
        {
            test::setParam (p, params::id::shape, 2.0f);
            test::setParam (p, params::id::shapeSync, 0.0f);
            test::setParam (p, params::id::shapeTime, 300.0f);
        }
        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), 2, start, block);
        p.processBlock (view, midi);
        for (int i = 0; i < block; ++i)
        {
            const float x = view.getSample (0, i);
            maxStep = juce::jmax (maxStep, std::abs (x - last));
            last = x;
        }
    }
    // A 110 Hz sine at 0.5 changes by at most ~0.007 per sample; allow for the fade.
    CHECK (maxStep < 0.02f);
    CHECK (p.getReverseWindowSamples() == int (0.3 * rate));
}

TEST_CASE ("A tempo change during playback doesn't move the latency", "[reverse][sync]")
{
    SnackVerbProcessor p;
    test::TestPlayHead head;
    head.bpm = 120.0;
    head.playing = true;
    p.setPlayHead (&head);
    test::setParam (p, params::id::shape, 2.0f);
    test::setParam (p, params::id::shapeSync, 1.0f);
    test::setParam (p, params::id::shapeNote, 2.0f); // 1/4 note: 500 ms at 120 BPM
    p.prepareToPlay (rate, block);
    REQUIRE (p.getReverseWindowSamples() == int (0.5 * rate));

    juce::AudioBuffer<float> buffer (2, block * 20);
    buffer.clear();
    test::processInBlocks (p, buffer, block); // the host has reported 120 BPM
    buffer.clear();
    head.bpm = 100.0;
    test::processInBlocks (p, buffer, block);
    CHECK (p.getReverseWindowSamples() == int (0.5 * rate)); // locked while playing

    head.playing = false;
    buffer.clear();
    test::processInBlocks (p, buffer, block);
    CHECK (p.getReverseWindowSamples() == int (0.6 * rate)); // picked up once stopped
}

// Issue #3. Hosts such as Ableton Live and Reaper restart the plug-in
// (prepareToPlay() again) when its latency changes. At any tempo but 120 BPM
// that used to loop forever, so synced Reverse never sounded.
TEST_CASE ("Synced Reverse settles at a tempo other than 120 BPM", "[reverse][sync]")
{
    const auto bpm = GENERATE (90.0, 140.0, 174.0);
    INFO (bpm << " BPM");
    SnackVerbProcessor p;
    test::TestPlayHead head;
    head.bpm = bpm;
    head.playing = GENERATE (false, true);
    p.setPlayHead (&head);
    test::setParam (p, params::id::shape, 2.0f);
    test::setParam (p, params::id::shapeSync, 1.0f);
    test::setParam (p, params::id::shapeNote, 2.0f); // 1/4 note
    const int expected = juce::roundToInt (60.0 / bpm * rate);

    // Act like such a host: whenever the latency the plug-in wants differs
    // from what it reported, prepare it again.
    juce::AudioBuffer<float> buffer (2, block * 8);
    int restarts = 0;
    p.prepareToPlay (rate, block);
    for (int round = 0; round < 5; ++round)
    {
        buffer.clear();
        test::processInBlocks (p, buffer, block);
        if (p.getReverseWindowSamples() == p.getLatencySamples())
            break;
        ++restarts;
        p.prepareToPlay (rate, block);
    }
    CHECK (restarts <= 1); // the very first start doesn't know the tempo yet
    CHECK (p.getLatencySamples() == expected);
    CHECK (p.getReverseWindowSamples() == expected);
    REQUIRE (test::waitForReverse (p, block));

    // A later restart at the same tempo keeps the window.
    p.prepareToPlay (rate, block);
    CHECK (p.getLatencySamples() == expected);
}

TEST_CASE ("The reverse window is capped at four seconds", "[reverse]")
{
    SnackVerbProcessor p;
    test::TestPlayHead head;
    head.bpm = 40.0; // 2 bars at 40 BPM would be 12 s
    p.setPlayHead (&head);
    test::setParam (p, params::id::shape, 2.0f);
    test::setParam (p, params::id::shapeSync, 1.0f);
    test::setParam (p, params::id::shapeNote, 5.0f);
    p.prepareToPlay (rate, block);
    CHECK (p.getLatencySamples() == int (params::maxShapeSeconds * rate));
}


namespace
{
// One block of silence at the play head's song position, which then moves on.
void processBlockAt (SnackVerbProcessor& p, test::TestPlayHead& head, juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    p.processBlock (buffer, midi);
    head.ppq = *head.ppq + double (buffer.getNumSamples()) / rate * head.bpm / 60.0;
}
} // namespace

TEST_CASE ("Pulse follows the song position, behind by the reported latency", "[pulse][reverse]")
{
    const bool reverse = GENERATE (false, true);
    const double bpm = GENERATE (90.0, 120.0, 174.0);
    INFO ((reverse ? "Reverse" : "no latency") << " at " << bpm << " BPM");
    const double quartersPerSecond = bpm / 60.0;
    SnackVerbProcessor p;
    test::TestPlayHead head;
    head.bpm = bpm;
    head.playing = true;
    head.ppq = 16.0;
    p.setPlayHead (&head);
    test::setParam (p, params::id::pulseOn, 1.0f);
    if (reverse)
    {
        test::setParam (p, params::id::shape, 2.0f);
        test::setParam (p, params::id::shapeSync, 1.0f);
        test::setParam (p, params::id::shapeNote, 2.0f); // a 1/4 note window
    }
    p.prepareToPlay (rate, block);
    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    for (int round = 0; round < 3; ++round)
    {
        for (int i = 0; i < 8; ++i) // long enough for a mode switch to fade through
            processBlockAt (p, head, buffer, midi);
        if (p.getReverseWindowSamples() == p.getLatencySamples())
            break;
        p.prepareToPlay (rate, block); // the host restarts the plug-in for the new latency
    }
    REQUIRE (p.getReverseWindowSamples() == p.getLatencySamples());
    const double latencyQuarters = double (p.getLatencySamples()) / rate * quartersPerSecond;
    CHECK_THAT (latencyQuarters, Catch::Matchers::WithinAbs (reverse ? 1.0 : 0.0, 1e-4));

    for (int i = 0; i < 20; ++i)
    {
        const double end = *head.ppq + double (block) / rate * quartersPerSecond;
        processBlockAt (p, head, buffer, midi);
        CHECK_THAT (p.getAnalyser().pulseQuarters.load(), Catch::Matchers::WithinAbs (end - latencyQuarters, 1e-6));
    }
}
