#pragma once

// Gain shapers driven by the dry signal: Swell (reverb fades in after each
// hit, like a reversed decay, with no latency) and Duck (reverb dips under
// the dry signal and blooms back when it stops).

#include "Common.h"

namespace sv::dsp
{
// Peak envelope follower with separate attack and release.
class EnvelopeFollower
{
public:
    void set (float attackSeconds, float releaseSeconds, float sampleRate) noexcept
    {
        attack = std::exp (-1.0f / std::max (1.0f, attackSeconds * sampleRate));
        release = std::exp (-1.0f / std::max (1.0f, releaseSeconds * sampleRate));
    }

    float process (float x) noexcept
    {
        const float a = std::abs (x);
        const float c = a > env ? attack : release;
        env = a + (env - a) * c;
        return env;
    }

    void clear() noexcept { env = 0.0f; }
    float get() const noexcept { return env; }

private:
    float attack = 0.0f, release = 0.0f, env = 0.0f;
};

// Detects hits in the dry signal and, after each one, ramps the wet gain
// from -48 dB back to unity along a straight line in dB over the swell time.
// A decaying tail multiplied by that rising curve swells up like a reversed
// reverb, but with zero latency.
class Swell
{
public:
    static constexpr float floorDb = -48.0f;

    void prepare (float newSampleRate) noexcept
    {
        sampleRate = newSampleRate;
        fast.set (0.0005f, 0.03f, sampleRate);
        slow.set (0.04f, 0.35f, sampleRate);
        fallCoeff = std::exp (-1.0f / (0.0015f * sampleRate));
        riseCoeff = std::exp (-1.0f / (0.003f * sampleRate));
        clear();
    }

    void clear() noexcept
    {
        gain = 1.0f;
        fast.clear();
        slow.clear();
        elapsed = 1 << 30;
        cooldown = 0;
    }

    void setTime (float seconds) noexcept { riseSamples = std::max (1.0f, seconds * sampleRate); }

    // Returns the wet gain for this sample, given the dry (mono) sample.
    float process (float dry) noexcept
    {
        const float f = fast.process (dry);
        const float s = slow.process (dry);
        if (cooldown > 0)
            --cooldown;

        // Onset: a jump of more than ~7.5 dB over the recent level, above -50 dBFS.
        if (cooldown == 0 && f > 0.003f && f > 2.4f * s + 1.0e-4f)
        {
            elapsed = 0;
            // Retrigger no sooner than a quarter of the rise, or 60 ms.
            cooldown = int (std::max (0.06f * sampleRate, 0.25f * riseSamples));
        }

        float target = 1.0f;
        if (float (elapsed) < riseSamples)
        {
            const float t = float (elapsed) / riseSamples;
            target = dbToGainFast (floorDb * (1.0f - t));
            ++elapsed;
        }
        // Fast fall (1.5 ms) so the old tail gets out of the way of the hit,
        // gentler rise to keep the swell itself smooth.
        gain = target + (gain - target) * (target < gain ? fallCoeff : riseCoeff);
        return gain;
    }

    // true while a swell is rising (for the editor)
    bool isRising() const noexcept { return float (elapsed) < riseSamples; }
    float progress() const noexcept { return std::min (1.0f, float (elapsed) / riseSamples); }

private:
    // 10^(dB/20) via exp; dB is in [-48, 0] here.
    static float dbToGainFast (float db) noexcept { return std::exp (db * 0.11512925f); }

    float sampleRate = 48000.0f, riseSamples = 24000.0f;
    EnvelopeFollower fast, slow;
    float gain = 1.0f, fallCoeff = 0.0f, riseCoeff = 0.0f;
    int elapsed = 1 << 30, cooldown = 0;
};

// Ducks the wet signal by up to `maxDepthDb` while the dry signal is loud.
// Release ("bloom") is slow so the tail swells back after a phrase ends.
class Ducker
{
public:
    static constexpr float maxDepthDb = 30.0f;

    void prepare (float sampleRate) noexcept
    {
        follower.set (0.004f, 0.25f, sampleRate);
        gainSmoother.setTime (0.01f, sampleRate);
        clear();
    }

    void clear() noexcept
    {
        follower.clear();
        gainSmoother.clear();
    }

    // amount 0..1. Returns the wet gain for this sample.
    float process (float dry, float amount) noexcept
    {
        const float env = follower.process (dry);
        if (amount <= 0.0f)
            return gainSmoother.process (1.0f);
        // Full depth once the dry signal is above -10 dBFS, none below -50 dBFS.
        const float envDb = gainToDbFast (env);
        const float depth = std::clamp ((envDb + 50.0f) / 40.0f, 0.0f, 1.0f);
        return gainSmoother.process (std::exp (-maxDepthDb * amount * depth * 0.11512925f));
    }

private:
    static float gainToDbFast (float g) noexcept { return 8.6858896f * std::log (std::max (g, 1.0e-6f)); }

    EnvelopeFollower follower;
    OnePoleLowpass gainSmoother;
};
} // namespace sv::dsp
