#pragma once

// The complete SnackVerb signal path, minus Reverse's convolution (which
// needs JUCE and lives in the plug-in layer):
//
//   in -> ReverbCore (pre-delay, flavour tank) -> low/high cut -> width
//      -> duck / swell -> equal-power mix with dry -> output gain
//
// In Reverse mode the processor supplies the wet signal itself (the reversed
// convolution) and the dry signal delayed by the reverse window; everything
// after the tank still runs here.

#include "Dynamics.h"
#include "ReverbCore.h"

#include <vector>

namespace sv::dsp
{
enum class ShapeMode
{
    off = 0,
    swell,
    reverse
};

struct EngineSettings
{
    CoreSettings core;
    float mix = 0.3f;          // 0..1
    float outputDb = 0.0f;
    float lowCutHz = 80.0f;
    float highCutHz = 16000.0f;
    float width = 1.0f;        // 0..2
    float duck = 0.0f;         // 0..1
    ShapeMode shape = ShapeMode::off;
    float shapeSeconds = 0.5f; // swell rise time (and reverse window, handled outside)

    bool operator== (const EngineSettings&) const = default;
};

class Engine
{
public:
    void prepare (float sampleRate, int maxBlockSize);
    void reset() noexcept;
    void setSettings (const EngineSettings& s) noexcept;
    const EngineSettings& getSettings() const noexcept { return settings; }

    // In-place stereo processing. If externalWet is given (Reverse mode), it
    // replaces the reverb core's output and the idle shortcut is not used.
    void process (float* left, float* right, int numSamples,
                  const float* externalWetL = nullptr, const float* externalWetR = nullptr) noexcept;

    // Seconds of tail after the input stops, for the host.
    float tailSeconds() const noexcept;

    // For the editor: post-filter wet signal of the last block, and state.
    const float* lastWetLeft() const noexcept { return wetL.data(); }
    const float* lastWetRight() const noexcept { return wetR.data(); }
    bool isIdle() const noexcept { return idle; }
    float swellProgress() const noexcept { return swell.progress(); }

    ReverbCore& getCore() noexcept { return core; }

private:
    void updateFilters (bool snap) noexcept;

    float sampleRate = 48000.0f;
    int maxBlock = 0;
    EngineSettings settings;

    ReverbCore core;
    std::vector<float> wetL, wetR;

    std::array<Svf, 2> lowCut, highCut;
    BlockSmoother lowCutSmoother, highCutSmoother; // in log2(Hz)

    LinearSmoother dryGain, wetGain, widthSmoother, outGain;
    Swell swell;
    Ducker ducker;

    int filterCounter = 0;
    long long silentSamples = 0;
    bool idle = false;
};
} // namespace sv::dsp
