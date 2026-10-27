#pragma once

#include "DspUtils.h"

namespace snackverb::dsp
{
enum class ReverseMode { off = 0, swell = 1, trueReverse = 2 };

struct ReverseSettings
{
    ReverseMode mode = ReverseMode::off;
    bool tempoSync = true;
    int division = 1; // 0 = 1/8, 1 = 1/4, 2 = 1/2, 3 = 1 bar
    float windowMs = 500.0f;
    double bpm = 120.0;
};

// Sits between the reverb tail and the width stage. Milestone 3 fills in
// SwellEnvelope (zero latency) and ReverseEngine (window-length latency); until
// then every mode passes the wet signal through and reports zero latency.
class ReverseStage
{
public:
    void prepare (double sampleRate, int /*maxBlockSize*/) { fs = sampleRate; }
    void reset() {}

    void setSettings (const ReverseSettings& s) noexcept { settings = s; }
    const ReverseSettings& getSettings() const noexcept { return settings; }

    // Window length in samples for the current settings (used by True Reverse).
    int getWindowSamples() const noexcept
    {
        double ms = settings.windowMs;
        if (settings.tempoSync && settings.bpm > 0.0)
        {
            static constexpr double beats[] { 0.5, 1.0, 2.0, 4.0 };
            ms = 60000.0 / settings.bpm * beats[std::clamp (settings.division, 0, 3)];
        }
        return static_cast<int> (ms * 0.001 * fs);
    }

    // Latency the host must compensate. Must stay fixed for a given setting so
    // Ableton's delay compensation is stable.
    int getLatencySamples() const noexcept { return 0; }

    bool isActive() const noexcept { return settings.mode != ReverseMode::off; }

    void process (float* /*wetL*/, float* /*wetR*/, int /*n*/) noexcept {}

private:
    double fs = 48000.0;
    ReverseSettings settings;
};
} // namespace snackverb::dsp
