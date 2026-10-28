#pragma once

#include "EarlyReflections.h"
#include "FdnReverb.h"
#include "PreDelay.h"
#include "ReverseStage.h"
#include "Svf.h"

#include <vector>

namespace snackverb::dsp
{
enum class Quality { eco = 0, high = 1 };

struct EngineParameters
{
    float mix = 0.3f;          // 0..1
    float preDelayMs = 12.0f;  // 0..250
    float size = 0.55f;        // 0..1
    float decaySeconds = 2.4f; // RT60
    float damping = 0.4f;      // 0..1
    float lowCutHz = 80.0f;
    float highCutHz = 12000.0f;
    float width = 1.0f;        // 0..1.5
    float modulation = 0.25f;  // 0..1
    Quality quality = Quality::high;
    ReverseSettings reverse;
};

// The whole wet chain, independent of JUCE so it can be unit tested and
// benchmarked directly. All memory is allocated in prepare(); process() is
// allocation-free and lock-free. Callers are responsible for flushing denormals.
class SnackVerbEngine
{
public:
    static constexpr float kMaxPreDelayMs = 250.0f;
    static constexpr float kSilenceThreshold = 3.1623e-5f; // -90 dBFS
    static constexpr double kTransitionSeconds = 0.005;    // fade used when the reverse configuration changes

    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    // Call once per block before process().
    void setParameters (const EngineParameters& p) noexcept;

    // In-place stereo processing; any block length is accepted.
    void process (float* left, float* right, int numSamples) noexcept;

    bool isIdle() const noexcept { return idle; }
    // Peak absolute wet output of the last process() call (for metering).
    float getWetPeak() const noexcept { return wetPeak; }
    int getLatencySamples() const noexcept { return reverse.getLatencySamples(); }
    double getTailLengthSeconds() const noexcept;

private:
    void processChunk (float* left, float* right, int n) noexcept;
    void applyQuality (Quality q);
    void updateFilters (int n) noexcept;

    double fs = 48000.0;
    int maxBlock = 0;
    EngineParameters params;
    Quality activeQuality = Quality::high;

    PreDelay preDelay;
    Svf lowCut[2], highCut[2];
    BlockSmoother lowCutSmoother, highCutSmoother;
    EarlyReflections early;
    FdnReverb fdn;
    ReverseStage reverse;

    LinearRamp dryGain, wetGain, widthRamp, transitionGain;
    bool fadingOut = false;

    std::vector<float> wetL, wetR, erL, erR, lateL, lateR;

    bool idle = false;
    float wetPeak = 0.0f;
    std::size_t silentSamples = 0, wetSilentSamples = 0;
};
} // namespace snackverb::dsp
