#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>

namespace snackverb::dsp
{
inline constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

// std::equal_to keeps -Wfloat-equal quiet where exact comparison is intended.
inline bool exactlyEqual (float a, float b) noexcept { return std::equal_to<float>() (a, b); }

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }

inline std::size_t nextPowerOfTwo (std::size_t v) noexcept
{
    std::size_t p = 1;
    while (p < v)
        p <<= 1;
    return p;
}

// Linear per-sample ramp towards a target over a fixed number of samples. Cheaper
// than a per-sample exponential smoother and reaches the target exactly.
class LinearRamp
{
public:
    void reset (float value) noexcept
    {
        current = target = value;
        step = 0.0f;
        remaining = 0;
    }

    void setRampLength (int samples) noexcept { rampLength = std::max (1, samples); }

    void setTarget (float newTarget) noexcept
    {
        if (exactlyEqual (newTarget, target))
            return;
        target = newTarget;
        remaining = rampLength;
        step = (target - current) / static_cast<float> (rampLength);
    }

    float next() noexcept
    {
        if (remaining > 0)
        {
            current += step;
            if (--remaining == 0)
                current = target;
        }
        return current;
    }

    bool isRamping() const noexcept { return remaining > 0; }
    float getCurrent() const noexcept { return current; }
    float getTarget() const noexcept { return target; }

private:
    float current = 0.0f, target = 0.0f, step = 0.0f;
    int remaining = 0, rampLength = 1;
};

// One-pole smoother advanced once per block, for parameters whose derived
// coefficients are expensive (filters, feedback gains, delay lengths).
class BlockSmoother
{
public:
    void prepare (double sampleRate, float timeConstantSeconds) noexcept
    {
        fs = sampleRate;
        tau = timeConstantSeconds;
    }

    void reset (float value) noexcept { current = target = value; }
    void setTarget (float t) noexcept { target = t; }

    // Returns true while the value is still moving.
    bool advance (int numSamples) noexcept
    {
        if (exactlyEqual (current, target))
            return false;
        const auto a = 1.0f - std::exp (-static_cast<float> (numSamples) / static_cast<float> (tau * fs));
        current += a * (target - current);
        if (std::abs (target - current) <= 1.0e-5f * std::max (1.0f, std::abs (target)))
            current = target;
        return true;
    }

    float get() const noexcept { return current; }
    float getTarget() const noexcept { return target; }

private:
    double fs = 48000.0;
    float tau = 0.05f;
    float current = 0.0f, target = 0.0f;
};
} // namespace snackverb::dsp
