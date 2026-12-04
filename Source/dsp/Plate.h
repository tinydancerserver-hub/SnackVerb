#pragma once

// Plate reverb for the Crisp flavour, after Jon Dattorro, "Effect Design
// Part 1" (JAES 1997): input diffusers into a figure-of-eight tank of two
// cross-coupled branches. The single damping filter and decay multiply of the
// original are replaced by a three-band absorption filter per branch, so
// Decay, Bass and Treble set true per-band RT60s just like the FDN flavours.

#include "DelayLine.h"

#include <array>

namespace sv::dsp
{
class Plate
{
public:
    struct Controls
    {
        float sizeScale = 1.0f;
        float rt60 = 2.0f;
        float bassMultiplier = 1.0f;
        float trebleMultiplier = 0.6f;
        float modulation = 0.3f;
        float diffusion = 0.75f;
        bool freeze = false;
    };

    void prepare (float newSampleRate, float maxSizeScale)
    {
        sampleRate = newSampleRate;
        const float k = sampleRate / referenceRate * maxSizeScale;
        for (int i = 0; i < 4; ++i)
            inputAp[size_t (i)].prepare (int (inputApLen[i] * k) + 4);
        for (int b = 0; b < 2; ++b)
        {
            modAp[size_t (b)].prepare (int ((modApLen[b] + maxExcursion) * k) + 8);
            delay1[size_t (b)].prepare (int (delay1Len[b] * k) + 4);
            ap2[size_t (b)].prepare (int (ap2Len[b] * k) + 4);
            delay2[size_t (b)].prepare (int (delay2Len[b] * k) + 4);
        }
        lfo.setFrequency (0.5f, sampleRate);
        lfo2.setFrequency (0.37f, sampleRate);
        sizeSmoother.reset (sampleRate, 0.25f);
        freezeSmoother.reset (sampleRate, 0.08f);
        modSmoother.reset (sampleRate, 0.05f);
        reset();
    }

    void reset() noexcept
    {
        for (auto& a : inputAp)
            a.clear();
        for (int b = 0; b < 2; ++b)
        {
            modAp[size_t (b)].clear();
            delay1[size_t (b)].clear();
            ap2[size_t (b)].clear();
            delay2[size_t (b)].clear();
            absorption[size_t (b)].clear();
        }
        crossFeed = { 0.0f, 0.0f };
        apState = { 0.0f, 0.0f };
        sizeSmoother.snap (controls.sizeScale);
        freezeSmoother.snap (controls.freeze ? 1.0f : 0.0f);
        modSmoother.snap (controls.modulation);
        dirty = true;
    }

    void setControls (const Controls& c) noexcept
    {
        if (! exactlyEqual (c.sizeScale, controls.sizeScale) || ! exactlyEqual (c.rt60, controls.rt60)
            || ! exactlyEqual (c.bassMultiplier, controls.bassMultiplier)
            || ! exactlyEqual (c.trebleMultiplier, controls.trebleMultiplier) || c.freeze != controls.freeze)
            dirty = true;
        controls = c;
        sizeSmoother.setTarget (c.sizeScale);
        freezeSmoother.setTarget (c.freeze ? 1.0f : 0.0f);
        modSmoother.setTarget (c.modulation);
    }

    void beginBlock() noexcept
    {
        // Recompute whenever a value the gains depend on differs from the one
        // they were computed with (including the final step of a ramp).
        const float scale = sizeSmoother.getCurrent();
        const float frz = freezeSmoother.getCurrent();
        if (! dirty && exactlyEqual (scale, computedScale) && exactlyEqual (frz, computedFreeze))
            return;
        dirty = false;
        computedScale = scale;
        computedFreeze = frz;

        const float k = sampleRate / referenceRate * scale;
        const float rtMid = std::max (0.05f, controls.rt60);
        const float rtLow = std::max (0.05f, rtMid * controls.bassMultiplier);
        const float rtHigh = std::max (0.05f, rtMid * controls.trebleMultiplier);
        constexpr float frozen = 0.999999f;
        for (int b = 0; b < 2; ++b)
        {
            // One absorption filter per branch, sized for the whole branch.
            const float len = (modApLen[b] + delay1Len[b] + ap2Len[b] + delay2Len[b]) * k;
            const auto g = [&] (float rt) { return rt60Gain (len, rt, sampleRate) * (1.0f - frz) + frozen * frz; };
            absorption[size_t (b)].set (g (rtLow), g (rtMid), g (rtHigh), 300.0f, 5000.0f, sampleRate);
        }
    }

    void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        const float k = sampleRate / referenceRate * sizeSmoother.next();
        const float frz = freezeSmoother.next();
        const float mod = modSmoother.next();

        // Input diffusion (mono, as in the original).
        float x = 0.5f * (inL + inR) * (1.0f - frz);
        const float d = controls.diffusion;
        x = inputAp[0].process (x, len (inputApLen[0], k), 0.75f * d);
        x = inputAp[1].process (x, len (inputApLen[1], k), 0.75f * d);
        x = inputAp[2].process (x, len (inputApLen[2], k), 0.625f * d);
        x = inputAp[3].process (x, len (inputApLen[3], k), 0.625f * d);

        if (++renormCounter >= 256)
        {
            renormCounter = 0;
            lfo.renormalise();
            lfo2.renormalise();
        }
        lfo.advance();
        lfo2.advance();
        const float excursion = mod * mod * maxExcursion * k * (1.0f - 0.8f * frz);
        const std::array<float, 2> exc { excursion * lfo.sine(), excursion * (0.7f * lfo.cosine() + 0.3f * lfo2.sine()) };

        const auto f0 = crossFeed[1], f1 = crossFeed[0];
        const std::array<float, 2> branchIn { x + f0, x + f1 };
        for (int b = 0; b < 2; ++b)
        {
            const auto bi = size_t (b);
            // decay diffusion 1: modulated allpass (note the sign flip, per the paper)
            float v = modApProcess (b, branchIn[bi], (modApLen[b] + maxExcursion) * k + exc[bi], -0.70f);
            delay1[bi].push (v);
            v = delay1[bi].read (len (delay1Len[b], k) - 1);
            v = absorption[bi].process (v);
            v = ap2[bi].process (v, len (ap2Len[b], k), 0.5f);
            delay2[bi].push (v);
            crossFeed[bi] = delay2[bi].read (len (delay2Len[b], k) - 1);
        }

        // Output taps (scaled from the paper's 29.761 kHz values).
        const auto t = [&] (float samples) { return std::max (0, int (samples * k)); };
        float l = delay1[1].read (t (266)) + delay1[1].read (t (2974)) - ap2[1].tap (t (1913)) + delay2[1].read (t (1996))
                  - delay1[0].read (t (1990)) - ap2[0].tap (t (187)) - delay2[0].read (t (1066));
        float r = delay1[0].read (t (353)) + delay1[0].read (t (3627)) - ap2[0].tap (t (1228)) + delay2[0].read (t (2673))
                  - delay1[1].read (t (2111)) - ap2[1].tap (t (335)) - delay2[1].read (t (121));
        outL = 0.5f * l;
        outR = 0.5f * r;
    }

private:
    static int len (float referenceSamples, float k) noexcept { return std::max (2, int (referenceSamples * k)); }

    float modApProcess (int b, float x, float delay, float g) noexcept
    {
        auto& line = modAp[size_t (b)];
        const float dd = line.readAllpass (delay - 1.0f, apState[size_t (b)]);
        const float v = x + g * dd;
        line.push (v);
        return dd - g * v;
    }

    static constexpr float referenceRate = 29761.0f;
    static constexpr float maxExcursion = 16.0f;
    static constexpr float inputApLen[4] = { 142, 107, 379, 277 };
    static constexpr float modApLen[2] = { 672, 908 };
    static constexpr float delay1Len[2] = { 4453, 4217 };
    static constexpr float ap2Len[2] = { 1800, 2656 };
    static constexpr float delay2Len[2] = { 3720, 3163 };

    float sampleRate = 48000.0f;
    Controls controls;
    bool dirty = true;
    float computedScale = -1.0f, computedFreeze = -1.0f;
    int renormCounter = 0;

    std::array<Allpass, 4> inputAp;
    std::array<DelayLine, 2> modAp, delay1, delay2;
    std::array<Allpass, 2> ap2;
    std::array<AbsorptionFilter, 2> absorption;
    std::array<float, 2> crossFeed {}, apState {};
    QuadratureLfo lfo, lfo2;
    LinearSmoother sizeSmoother, freezeSmoother, modSmoother;
};
} // namespace sv::dsp
