#pragma once

#include "plugin/PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

namespace sv::test
{
inline void setParam (SnackVerbProcessor& p, const juce::String& id, float plainValue)
{
    auto* param = p.getState().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

inline float getParam (SnackVerbProcessor& p, const juce::String& id)
{
    auto* param = p.getState().getParameter (id);
    REQUIRE (param != nullptr);
    return param->convertFrom0to1 (param->getValue());
}

// Host transport for tempo/sync tests.
class TestPlayHead final : public juce::AudioPlayHead
{
public:
    double bpm = 120.0;
    bool playing = false;
    std::optional<double> ppq; // song position in quarter notes, if the host gives one

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setIsPlaying (playing);
        if (ppq)
            info.setPpqPosition (*ppq);
        return info;
    }
};

// Processes `buffer` in blocks of `blockSize`.
inline void processInBlocks (SnackVerbProcessor& p, juce::AudioBuffer<float>& buffer, int blockSize)
{
    juce::MidiBuffer midi;
    for (int start = 0; start < buffer.getNumSamples(); start += blockSize)
    {
        const int n = juce::jmin (blockSize, buffer.getNumSamples() - start);
        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, n);
        p.processBlock (view, midi);
    }
}

inline bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;
    return true;
}

// Runs silent blocks until Reverse's impulse response is rendered and active.
inline bool waitForReverse (SnackVerbProcessor& p, int blockSize, int timeoutMs = 10000)
{
    juce::AudioBuffer<float> silence (2, blockSize);
    juce::MidiBuffer midi;
    const auto end = juce::Time::getMillisecondCounter() + juce::uint32 (timeoutMs);
    while (juce::Time::getMillisecondCounter() < end)
    {
        silence.clear();
        p.processBlock (silence, midi);
        if (p.isReverseReady())
        {
            // Let the convolution's 50 ms crossfade from silence finish.
            for (int i = 0; i < int (0.2 * p.getCurrentSampleRate()) / blockSize + 1; ++i)
            {
                silence.clear();
                p.processBlock (silence, midi);
            }
            return true;
        }
        juce::Thread::sleep (2);
    }
    return false;
}
} // namespace sv::test
