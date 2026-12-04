#pragma once

#include "dsp/ReverbCore.h"

#include <juce_dsp/juce_dsp.h>

namespace sv
{
// True reverse reverb.
//
// A forward reverb turns a hit into a tail that decays after it. Reverse
// plays the selected flavour's impulse response backwards: each sound gets a
// tail that rises *into* it and stops dead when the sound arrives. That
// can't be done without looking ahead, so the plug-in reports one window of
// latency and delays the dry signal by the same amount; the host's delay
// compensation then puts the hit back on the grid with the swell before it.
//
// The impulse response is rendered on a background thread with a private
// ReverbCore using the current settings, faded, reversed and handed to JUCE's
// non-uniform partitioned convolution, which crossfades between IRs. So
// changing flavour, size or decay in Reverse mode re-renders and glides to
// the new sound.
class ReverseEngine : private juce::Thread
{
public:
    ReverseEngine();
    ~ReverseEngine() override;

    void prepare (double sampleRate, int maxBlockSize, int maxWindowSamples);
    void reset();

    // Audio thread. Never blocks: if the render thread is busy reading the
    // previous request, the new one is picked up on the next block.
    void request (const dsp::CoreSettings& settings, int windowSamples) noexcept;

    // Audio thread. In place: on return left/right hold the dry signal
    // delayed by the window, and wetL/wetR the reversed reverb.
    void process (float* left, float* right, float* wetL, float* wetR, int numSamples) noexcept;

    // Audio thread, while Reverse is off: keep recording the dry signal so
    // that switching Reverse on continues from real history, not silence.
    void trackDry (const float* left, const float* right, int numSamples) noexcept;

    // Clears the convolution's state (the dry history is kept).
    void resetWet();

    int getWindowSamples() const noexcept { return window; }
    void setWindowSamples (int samples) noexcept;

    // True once a reversed IR for the current window is active.
    bool isReady() const noexcept;

private:
    void run() override;
    juce::AudioBuffer<float> render (const dsp::CoreSettings& settings, int windowSamples, double sampleRate);

    juce::dsp::Convolution convolution { juce::dsp::Convolution::NonUniform { 512 } };
    juce::AudioBuffer<float> scratch;
    juce::AudioBuffer<float> dryDelay;
    int dryWritePos = 0, window = 0, maxWindow = 0;
    double sampleRate = 48000.0;

    // Request slot, written by the audio thread under a try-lock.
    juce::SpinLock requestLock;
    dsp::CoreSettings requestedSettings;
    int requestedWindow = 0;
    std::atomic<std::uint32_t> requestGeneration { 0 };
    std::atomic<double> renderSampleRate { 0.0 };

    // Hand-over of rendered IRs. JUCE's Convolution must only be loaded from
    // the thread that calls process() (its command queue is single-producer),
    // so the render thread publishes a finished IR here and the audio thread
    // loads it. The audio thread moves the samples out (no allocation) and
    // hands the empty shell back to be freed on the render thread.
    std::atomic<juce::AudioBuffer<float>*> readyIr { nullptr };
    std::atomic<juce::AudioBuffer<float>*> spentIr { nullptr };
    void freeSpent();

    // Render-thread state.
    dsp::ReverbCore renderCore;
    double renderCoreRate = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReverseEngine)
};
} // namespace sv
