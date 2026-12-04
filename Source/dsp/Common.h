#pragma once

// Small, JUCE-free building blocks shared by every part of the SnackVerb DSP.
// Nothing in Source/dsp includes JUCE, so the engine can be unit tested and
// benchmarked as plain C++.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numbers>

namespace sv::dsp
{
inline constexpr float pi = std::numbers::pi_v<float>;
inline constexpr float twoPi = 2.0f * pi;

// Bit-exact comparison, for detecting that a value changed or a ramp has
// reached its target (not for comparing results of arithmetic).
inline bool exactlyEqual (float a, float b) noexcept { return std::equal_to<float>{}(a, b); }

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) noexcept { return 20.0f * std::log10 (std::max (g, 1.0e-12f)); }

// Per-pass loop gain that makes a recirculating path of `lengthSamples`
// fall by 60 dB in `rt60Seconds`.
inline float rt60Gain (float lengthSamples, float rt60Seconds, float sampleRate) noexcept
{
    return std::pow (10.0f, -3.0f * lengthSamples / (rt60Seconds * sampleRate));
}

// Deterministic, allocation-free PRNG (xorshift32). Used for velvet noise
// tap positions and for decorrelating modulation phases.
struct Random
{
    std::uint32_t state = 0x9E3779B9u;

    explicit Random (std::uint32_t seed = 0x9E3779B9u) noexcept : state (seed ? seed : 1u) {}

    std::uint32_t next() noexcept
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    float uniform() noexcept { return float (next() >> 8) * (1.0f / 16777216.0f); } // [0, 1)
    float bipolar() noexcept { return uniform() * 2.0f - 1.0f; }
};

// Linear ramp towards a target over a fixed number of samples. Cheap enough to
// run per sample (one add), used for gains the user can hear zipper on.
class LinearSmoother
{
public:
    void reset (float sampleRate, float rampSeconds) noexcept
    {
        rampLength = std::max (1, int (sampleRate * rampSeconds));
        countdown = 0;
        current = target;
        step = 0.0f;
    }

    void setTarget (float newTarget) noexcept
    {
        if (exactlyEqual (newTarget, target))
            return;
        target = newTarget;
        countdown = rampLength;
        step = (target - current) / float (rampLength);
    }

    void snap (float value) noexcept
    {
        target = current = value;
        countdown = 0;
        step = 0.0f;
    }

    float next() noexcept
    {
        if (countdown > 0)
        {
            current += step;
            if (--countdown == 0)
                current = target;
        }
        return current;
    }

    bool isSmoothing() const noexcept { return countdown > 0; }
    float getCurrent() const noexcept { return current; }
    float getTarget() const noexcept { return target; }

private:
    float current = 0.0f, target = 0.0f, step = 0.0f;
    int rampLength = 1, countdown = 0;
};

// One-pole exponential smoother, advanced once per block. Used for parameters
// whose coefficients are recomputed per block (filter cutoffs, decay, size).
class BlockSmoother
{
public:
    void reset (float blockRate, float timeConstantSeconds) noexcept
    {
        coeff = std::exp (-1.0f / std::max (1.0e-4f, blockRate * timeConstantSeconds));
    }

    void snap (float v) noexcept { value = target = v; }
    void setTarget (float t) noexcept { target = t; }

    float next() noexcept
    {
        value = target + (value - target) * coeff;
        if (std::abs (value - target) <= 1.0e-6f * std::max (1.0f, std::abs (target)))
            value = target;
        return value;
    }

    float get() const noexcept { return value; }
    float getTarget() const noexcept { return target; }
    bool settled() const noexcept { return exactlyEqual (value, target); }

private:
    float value = 0.0f, target = 0.0f, coeff = 0.0f;
};

// First-order shelving filter (bilinear, prewarped). gainLow is the gain at
// DC, gainHigh the gain at Nyquist; the magnitude moves monotonically between
// them, so the filter can never boost above max(gainLow, gainHigh). That
// property keeps feedback loops that use it unconditionally stable.
class ShelfFilter
{
public:
    // Low shelf: DC gain g, unity at Nyquist, geometric midpoint at fc.
    void setLowShelf (float fc, float g, float sampleRate) noexcept
    {
        const float sg = std::sqrt (g);
        const float w = twoPi * fc;
        const float c = w / std::tan (w / (2.0f * sampleRate));
        // H(s) = (s + w*sg) / (s + w/sg)
        set (1.0f, w * sg, 1.0f, w / sg, c);
    }

    // High shelf: unity at DC, gain g at Nyquist, geometric midpoint at fc.
    void setHighShelf (float fc, float g, float sampleRate) noexcept
    {
        const float sg = std::sqrt (g);
        const float w = twoPi * fc;
        const float c = w / std::tan (w / (2.0f * sampleRate));
        // H(s) = g * (s + w/sg) / (s + w*sg)
        set (g, w * sg, 1.0f, w * sg, c);
    }

    float process (float x) noexcept
    {
        const float y = b0 * x + s;
        s = b1 * x - a1 * y;
        return y;
    }

    void clear() noexcept { s = 0.0f; }

private:
    // H(s) = (n1 s + n0) / (d1 s + d0), mapped with s = c (1 - z^-1) / (1 + z^-1)
    void set (float n1, float n0, float d1, float d0, float c) noexcept
    {
        const float a0 = d1 * c + d0;
        b0 = (n1 * c + n0) / a0;
        b1 = (n0 - n1 * c) / a0;
        a1 = (d0 - d1 * c) / a0;
    }

    float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f, s = 0.0f;
};

// Three-band absorption filter for a recirculating delay path: per-pass gain
// gLow below ~loHz, gMid in the middle and gHigh above ~hiHz. Built from a
// flat gain and two first-order shelves, so |H| <= max(gLow, gMid, gHigh) < 1.
class AbsorptionFilter
{
public:
    void set (float gLow, float gMid, float gHigh, float loHz, float hiHz, float sampleRate) noexcept
    {
        mid = gMid;
        low.setLowShelf (loHz, gLow / gMid, sampleRate);
        high.setHighShelf (hiHz, gHigh / gMid, sampleRate);
    }

    float process (float x) noexcept { return high.process (low.process (x * mid)); }
    void clear() noexcept { low.clear(); high.clear(); }

private:
    float mid = 1.0f;
    ShelfFilter low, high;
};

// One-pole lowpass (impulse-invariant). Cheap tone shaping and envelopes.
class OnePoleLowpass
{
public:
    void setCutoff (float hz, float sampleRate) noexcept { a = std::exp (-twoPi * hz / sampleRate); }
    void setTime (float seconds, float sampleRate) noexcept { a = std::exp (-1.0f / std::max (1.0f, seconds * sampleRate)); }
    float process (float x) noexcept { return z = x + (z - x) * a; }
    void clear() noexcept { z = 0.0f; }
    float state() const noexcept { return z; }

private:
    float a = 0.0f, z = 0.0f;
};

// Topology-preserving-transform state variable filter (Zavalishin). Stable
// under per-block cutoff changes. 12 dB/oct low or high pass.
class Svf
{
public:
    void set (float hz, float q, float sampleRate) noexcept
    {
        const float g = std::tan (pi * std::min (hz, 0.49f * sampleRate) / sampleRate);
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    // Returns {lowpass, highpass}.
    void process (float x, float& lp, float& hp) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2;
        hp = x - k * v1 - v2;
    }

    float lowpass (float x) noexcept { float lp, hp; process (x, lp, hp); return lp; }
    float highpass (float x) noexcept { float lp, hp; process (x, lp, hp); return hp; }
    void clear() noexcept { ic1 = ic2 = 0.0f; }

private:
    float k = 1.4142f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
};

// Bell (peaking) filter on the same topology-preserving SVF: safe to retune
// every few samples while it runs. At `hz` its gain is `gainDb`; `q` sets the
// width. A gain of 0 dB is an exact pass-through (the band term vanishes).
// H(s) = (s^2 + s A^2/Q + 1) / (s^2 + s/Q + 1), A^2 the gain at `hz`. Unlike
// the usual boost/cut-symmetric bell (poles damped by 1/(QA)), the poles here
// are set by Q alone, so a deep cut stays as narrow as a shallow one and
// leaves the rest of the spectrum alone. (After A. Simper, "Linear
// trapezoidal integrated SVF", 2013.)
class BellFilter
{
public:
    void set (float hz, float q, float gainDb, float sampleRate) noexcept
    {
        const float a = std::pow (10.0f, gainDb / 40.0f);
        const float g = std::tan (pi * std::min (hz, 0.49f * sampleRate) / sampleRate);
        const float k = 1.0f / std::max (0.05f, q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
        m1 = k * (a * a - 1.0f);
    }

    float process (float x) noexcept
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return x + m1 * v1;
    }

    void clear() noexcept { ic1 = ic2 = 0.0f; }

private:
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, m1 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
};

// Sine/cosine oscillator by rotating a unit phasor: two multiplies per sample
// and no transcendental calls. Renormalised once per block against drift.
class QuadratureLfo
{
public:
    void setFrequency (float hz, float sampleRate) noexcept
    {
        const float w = twoPi * hz / sampleRate;
        c = std::cos (w);
        s = std::sin (w);
    }

    void setPhase (float radians) noexcept
    {
        x = std::cos (radians);
        y = std::sin (radians);
    }

    void advance() noexcept
    {
        const float nx = x * c - y * s;
        y = x * s + y * c;
        x = nx;
    }

    void renormalise() noexcept
    {
        const float m = 1.0f / std::sqrt (x * x + y * y);
        x *= m;
        y *= m;
    }

    float sine() const noexcept { return y; }
    float cosine() const noexcept { return x; }

private:
    float c = 1.0f, s = 0.0f, x = 1.0f, y = 0.0f;
};

inline float softClip (float x) noexcept
{
    // Smooth, odd, bounded to +-1, unity slope at 0. Cheaper than tanh.
    x = std::clamp (x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
} // namespace sv::dsp
