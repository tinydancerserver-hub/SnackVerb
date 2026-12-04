#pragma once

// Smaller DSP blocks used around the reverb tanks: early reflections, input
// diffusion, the octave-up shifter for Fizzy and the lo-fi stage for Stale.

#include "DelayLine.h"

#include <array>

namespace sv::dsp
{
// Sparse stereo tapped delay. Tap times are generated once per voicing and
// scaled by Size; taps are read with linear interpolation so Size can move
// without clicks.
class EarlyReflections
{
public:
    static constexpr int numTaps = 12;

    void prepare (float newSampleRate, float maxSpreadMs)
    {
        sampleRate = newSampleRate;
        line.prepare (int (maxSpreadMs * 0.001f * sampleRate) + 8);
        scaleSmoother.reset (sampleRate, 0.25f);
        tapsValid = false;
    }

    void clear() noexcept
    {
        line.clear();
        needsSnap = true;
        tapsValid = false;
    }

    // Taps spread from firstMs to lastMs (at size scale 1) with a roughly
    // exponential level falloff, different on each side.
    void setPattern (float firstMs, float lastMs, std::uint32_t seed) noexcept
    {
        Random r (seed);
        for (int side = 0; side < 2; ++side)
        {
            float energySum = 0.0f;
            for (int i = 0; i < numTaps; ++i)
            {
                const float pos = (float (i) + 0.15f + 0.7f * r.uniform()) / float (numTaps);
                const float ms = firstMs + (lastMs - firstMs) * pos * pos;
                const float g = std::exp (-2.2f * pos) * (r.uniform() < 0.35f ? -1.0f : 1.0f);
                taps[size_t (side)][size_t (i)] = { ms, g };
                energySum += g * g;
            }
            const float norm = 1.0f / std::sqrt (energySum);
            for (auto& t : taps[size_t (side)])
                t.gain *= norm;
        }
        tapsValid = false;
    }

    // Size changes glide over 250 ms with interpolated reads; once settled
    // the taps are read at whole-sample positions, which is cheaper and keeps
    // every reflection full-bandwidth.
    void process (float inL, float inR, float sizeScale, float& outL, float& outR) noexcept
    {
        line.push (0.5f * (inL + inR));
        if (needsSnap)
        {
            scaleSmoother.snap (sizeScale);
            needsSnap = false;
        }
        scaleSmoother.setTarget (sizeScale);
        const float scale = scaleSmoother.next();
        float l = 0.0f, r = 0.0f;

        if (scaleSmoother.isSmoothing() || ! tapsValid)
        {
            const float k = 0.001f * sampleRate * scale;
            for (int i = 0; i < numTaps; ++i)
            {
                l += taps[0][size_t (i)].gain * line.readLinear (taps[0][size_t (i)].ms * k);
                r += taps[1][size_t (i)].gain * line.readLinear (taps[1][size_t (i)].ms * k);
            }
            tapsValid = ! scaleSmoother.isSmoothing();
            if (tapsValid)
                for (int s = 0; s < 2; ++s)
                    for (int i = 0; i < numTaps; ++i)
                        tapIndex[size_t (s)][size_t (i)] = int (taps[size_t (s)][size_t (i)].ms * k + 0.5f);
        }
        else
        {
            for (int i = 0; i < numTaps; ++i)
            {
                l += taps[0][size_t (i)].gain * line.read (tapIndex[0][size_t (i)]);
                r += taps[1][size_t (i)].gain * line.read (tapIndex[1][size_t (i)]);
            }
        }
        outL = l;
        outR = r;
    }

private:
    struct Tap
    {
        float ms = 1.0f, gain = 0.0f;
    };

    float sampleRate = 48000.0f;
    DelayLine line;
    std::array<std::array<Tap, numTaps>, 2> taps {};
    std::array<std::array<int, numTaps>, 2> tapIndex {};
    LinearSmoother scaleSmoother;
    bool tapsValid = false, needsSnap = true;
};

// Four allpasses in series per channel: smears transients into a dense
// cloud before the tank, so the tail starts smooth instead of grainy.
class InputDiffuser
{
public:
    void prepare (float newSampleRate)
    {
        sampleRate = newSampleRate;
        for (auto& side : stages)
            for (auto& ap : side)
                ap.prepare (int (0.016f * sampleRate) + 4);
        setTimes();
    }

    void clear() noexcept
    {
        for (auto& side : stages)
            for (auto& ap : side)
                ap.clear();
    }

    void process (float& l, float& r, float amount) noexcept
    {
        const float g1 = 0.72f * amount, g2 = 0.62f * amount;
        for (int i = 0; i < 4; ++i)
        {
            const float g = i < 2 ? g1 : g2;
            l = stages[0][size_t (i)].process (l, delays[0][size_t (i)], g);
            r = stages[1][size_t (i)].process (r, delays[1][size_t (i)], g);
        }
    }

private:
    void setTimes() noexcept
    {
        constexpr float ms[2][4] = { { 4.771f, 3.595f, 12.73f, 9.307f }, { 4.937f, 3.713f, 12.41f, 9.833f } };
        for (int s = 0; s < 2; ++s)
            for (int i = 0; i < 4; ++i)
                delays[size_t (s)][size_t (i)] = std::max (2, int (ms[s][i] * 0.001f * sampleRate));
    }

    float sampleRate = 48000.0f;
    std::array<std::array<Allpass, 4>, 2> stages;
    std::array<std::array<int, 4>, 2> delays {};
};

// Octave-up pitch shifter: two read heads sweep through a short delay at
// twice the write speed, half a grain apart, with sin^2 / cos^2 crossfades
// that always sum to one. Mono in, mono out.
class OctaveShifter
{
public:
    void prepare (float sampleRate)
    {
        grain = std::max (64.0f, 0.06f * sampleRate);
        line.prepare (int (grain) + 8);
        clear();
    }

    void clear() noexcept
    {
        line.clear();
        phase = 0.0f;
    }

    float process (float x) noexcept
    {
        line.push (x);
        phase += 1.0f / grain;
        if (phase >= 1.0f)
            phase -= 1.0f;
        float p2 = phase + 0.5f;
        if (p2 >= 1.0f)
            p2 -= 1.0f;

        // delay shrinks by one sample per sample -> read speed 2 -> +12 semitones
        const float a = line.readLinear (2.0f + grain * (1.0f - phase));
        const float b = line.readLinear (2.0f + grain * (1.0f - p2));
        const float wa = std::sin (pi * phase);
        return a * wa * wa + b * (1.0f - wa * wa);
    }

private:
    DelayLine line;
    float grain = 2880.0f, phase = 0.0f;
};

// Lo-fi colour for Stale: darkens, resamples to a low rate with
// sample-and-hold, and quantises to a reduced bit depth.
class LoFi
{
public:
    void prepare (float newSampleRate)
    {
        sampleRate = newSampleRate;
        for (auto& f : preFilter)
            f.set (4800.0f, 0.6f, sampleRate);
        for (auto& f : postFilter)
            f.set (7000.0f, 0.6f, sampleRate);
        holdStep = std::min (1.0f, 13000.0f / sampleRate);
        clear();
    }

    void clear() noexcept
    {
        for (auto& f : preFilter)
            f.clear();
        for (auto& f : postFilter)
            f.clear();
        held = { 0.0f, 0.0f };
        holdPhase = 1.0f;
    }

    void process (float& l, float& r) noexcept
    {
        l = preFilter[0].lowpass (l);
        r = preFilter[1].lowpass (r);
        holdPhase += holdStep;
        if (holdPhase >= 1.0f)
        {
            holdPhase -= 1.0f;
            held[0] = quantise (l);
            held[1] = quantise (r);
        }
        l = postFilter[0].lowpass (held[0]);
        r = postFilter[1].lowpass (held[1]);
    }

private:
    static float quantise (float x) noexcept
    {
        constexpr float steps = 512.0f; // ~10 bits
        return std::round (x * steps) / steps;
    }

    float sampleRate = 48000.0f, holdStep = 0.25f, holdPhase = 1.0f;
    std::array<Svf, 2> preFilter, postFilter;
    std::array<float, 2> held {};
};
} // namespace sv::dsp
