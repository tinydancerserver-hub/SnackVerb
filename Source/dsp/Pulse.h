#pragma once

// Pulse: a tempo-synced LFO that dips the reverb in time with the music.
//
// The LFO's position is kept in quarter notes. While the host plays, the
// engine sets it from the song position every block, so the dips land on the
// grid; otherwise it free-runs at the host tempo (or at a rate in Hz with
// Sync off). Each shape gives a dip amount 0..1 at phase p, where p = 0 is
// the beat the dip is anchored to (moved by Offset). The result, scaled by
// Depth and smoothed over a few ms so square and pump edges don't click, is
// what the engine applies: as a gain (Level) and/or a lower High Cut (Tone).

#include "Common.h"

#include <array>
#include <optional>
#include <string_view>

namespace sv::dsp
{
enum class PulseShape
{
    sine = 0,
    triangle,
    pump,   // dips at once on the beat, recovers slowly
    square, // gated: half the cycle down, centred on the beat
    ramp    // sinks towards the beat, recovers on it
};

enum class PulseTarget
{
    level = 0,
    tone,
    both
};

inline constexpr std::array<std::string_view, 5> pulseShapeNames { "Sine", "Triangle", "Pump", "Square", "Ramp" };
inline constexpr std::array<std::string_view, 3> pulseTargetNames { "Level", "Tone", "Both" };

struct PulseSettings
{
    bool on = false;
    bool sync = true;
    double cycleQuarters = 1.0; // cycle length when synced
    float rateHz = 2.0f;        // cycle rate when not synced
    float depth = 0.7f;         // 0..1
    PulseShape shape = PulseShape::pump;
    float offset = 0.0f;        // 0..1 of a cycle
    PulseTarget target = PulseTarget::level;

    bool operator== (const PulseSettings&) const = default;
};

// The dip amount (0..1) of a shape at phase p in [0, 1).
inline float pulseDip (PulseShape shape, float p) noexcept
{
    switch (shape)
    {
        case PulseShape::sine: return 0.5f + 0.5f * std::cos (twoPi * p);
        case PulseShape::triangle: return 1.0f - 2.0f * std::min (p, 1.0f - p);
        case PulseShape::pump: return (1.0f - p) * (1.0f - p) * (1.0f - p);
        case PulseShape::square: return (p < 0.25f || p >= 0.75f) ? 1.0f : 0.0f;
        case PulseShape::ramp: return p;
    }
    return 0.0f;
}

// Phase within the cycle at which a shape dips deepest.
inline float pulseDeepestPhase (PulseShape shape) noexcept { return shape == PulseShape::ramp ? 0.999f : 0.0f; }

class Pulse
{
public:
    void prepare (float newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        smoothCoeff = std::exp (-1.0f / (0.003f * sampleRate)); // ~3 ms
        clear();
    }

    void clear() noexcept { dip = 0.0f; }

    void setSettings (const PulseSettings& s) noexcept { settings = s; }

    // Where the LFO is, in quarter notes, at the next sample, and how many
    // quarters pass per second. Call before each block: with the host's song
    // position while it plays (resynchronising), or just the tempo to
    // free-run from where it was (pass std::nullopt as the position).
    void setClock (std::optional<double> quarters, double quartersPerSecond) noexcept
    {
        if (quarters)
            position = *quarters;
        quartersPerSample = quartersPerSecond / double (sampleRate);
    }

    // Advances one sample; returns the smoothed dip, 0 (none) .. depth.
    float next() noexcept
    {
        float target = 0.0f;
        if (settings.on && settings.depth > 0.0f)
        {
            double cycles;
            if (settings.sync)
                cycles = position / std::max (1.0e-3, settings.cycleQuarters);
            else
                cycles = freeCycles;
            double p = cycles - double (settings.offset);
            p -= std::floor (p);
            target = std::clamp (settings.depth, 0.0f, 1.0f) * pulseDip (settings.shape, float (p));
        }
        position += quartersPerSample;
        freeCycles += double (settings.rateHz) / double (sampleRate);
        if (freeCycles > 1.0e6)
            freeCycles -= std::floor (freeCycles);

        // Smooth, and land exactly on 0 so Off/Depth 0 is a true bypass.
        dip = target + (dip - target) * smoothCoeff;
        if (std::abs (dip - target) < 1.0e-6f)
            dip = target;
        return dip;
    }

    // True while the pulse has any effect (on, or still fading out).
    bool active() const noexcept { return (settings.on && settings.depth > 0.0f) || dip > 0.0f; }

    // Where the LFO is: in quarter notes, and in cycles (what the shape and
    // Offset are measured against), for the editor.
    double getPosition() const noexcept { return position; }
    double getCycles() const noexcept
    {
        return settings.sync ? position / std::max (1.0e-3, settings.cycleQuarters) : freeCycles;
    }
    float lastDip() const noexcept { return dip; }

private:
    PulseSettings settings;
    float sampleRate = 48000.0f, smoothCoeff = 0.0f, dip = 0.0f;
    double position = 0.0, quartersPerSample = 0.0, freeCycles = 0.0;
};
} // namespace sv::dsp
