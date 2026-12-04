#pragma once

// The complete SnackVerb signal path, minus Reverse's convolution (which
// needs JUCE and lives in the plug-in layer):
//
//   in -> ReverbCore (pre-delay, flavour tank) -> low/high cut -> tone cuts -> width
//      -> duck / swell / pulse -> equal-power mix with dry -> output gain
//
// Pulse dips the level and/or lowers the High Cut (its Tone target).
//
// In Reverse mode the processor supplies the wet signal itself (the reversed
// convolution) and the dry signal delayed by the reverse window; everything
// after the tank still runs here.

#include "Dynamics.h"
#include "Pulse.h"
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

// One of the Tone section's movable cuts: a bell filter that only cuts.
struct ToneCut
{
    bool on = false;
    float hz = 220.0f;
    float depthDb = -18.0f; // -40..0
    float q = 4.0f;         // 0.5..16

    bool operator== (const ToneCut&) const = default;
};

inline constexpr int numToneCuts = 3;

struct EngineSettings
{
    CoreSettings core;
    float mix = 0.3f;          // 0..1
    float outputDb = 0.0f;
    float lowCutHz = 80.0f;
    float highCutHz = 16000.0f;
    std::array<ToneCut, numToneCuts> cuts {};
    float width = 1.0f;        // 0..2
    float duck = 0.0f;         // 0..1
    ShapeMode shape = ShapeMode::off;
    float shapeSeconds = 0.5f; // swell rise time (and reverse window, handled outside)
    PulseSettings pulse;

    bool operator== (const EngineSettings&) const = default;
};

class Engine
{
public:
    void prepare (float sampleRate, int maxBlockSize);
    void reset() noexcept;
    void setSettings (const EngineSettings& s) noexcept;

    // Pulse's clock, before each process() call: the song position (in
    // quarter notes) of the first output sample while the host plays, or
    // std::nullopt to free-run; and the tempo in quarter notes per second.
    void setClock (std::optional<double> quarters, double quartersPerSecond) noexcept { pulse.setClock (quarters, quartersPerSecond); }
    const Pulse& getPulse() const noexcept { return pulse; }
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

    // Tone cuts. Switching one off glides its depth to 0 dB (a pass-through)
    // and then skips it.
    struct CutState
    {
        std::array<BellFilter, 2> filter;
        BlockSmoother log2Hz, gainDb, log2Q;
        bool active = false;
    };
    std::array<CutState, numToneCuts> cuts;
    void setCutTargets() noexcept;

    LinearSmoother dryGain, wetGain, widthSmoother, outGain;
    Swell swell;
    Ducker ducker;
    Pulse pulse;
    float toneDip = 0.0f, appliedToneDip = 0.0f; // Pulse's Tone target, as a dip 0..1
    static constexpr float pulseToneOctaves = 5.0f; // High Cut drop at full depth

    int filterCounter = 0;
    long long silentSamples = 0;
    bool idle = false;
};
} // namespace sv::dsp
