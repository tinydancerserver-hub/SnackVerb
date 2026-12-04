#pragma once

#include "DelayLine.h"

#include <array>

namespace sv::dsp
{
// 16-line feedback delay network with a Hadamard mixing matrix, three-band
// frequency-dependent decay (exact per-band RT60 at each line's length),
// per-line chorus modulation read through lossless allpass interpolation, an
// optional common "wow" for tape wobble, and optional soft saturation inside
// the loop.
//
// Per-line state is stored as flat arrays (structure of arrays) so the
// compiler vectorises the filter and interpolation maths across lines; only
// the delay-line reads and writes are scalar.
class Fdn
{
public:
    static constexpr int numLines = 16;
    using Lines = std::array<float, numLines>;

    struct Voicing
    {
        Lines baseLengthsMs {};        // line lengths at size scale 1
        float lowCrossoverHz = 250.0f;
        float highCrossoverHz = 5000.0f;
        float maxModDepthMs = 1.5f;    // at Modulation 100 %
        float modRateHz = 0.6f;        // slowest LFO, the others are spread above it
        float wowDepthMs = 0.0f;       // common pitch wobble (Stale)
        float wowRateHz = 0.5f;
        float saturationDrive = 0.0f;  // 0 = clean loop
    };

    struct Controls
    {
        float sizeScale = 1.0f;
        float rt60 = 2.0f;
        float bassMultiplier = 1.0f;
        float trebleMultiplier = 0.6f;
        float modulation = 0.3f; // 0..1
        bool freeze = false;
    };

    void prepare (float newSampleRate, float maxSizeScale, float maxBaseLengthMs)
    {
        sampleRate = newSampleRate;
        const float maxMs = maxBaseLengthMs * maxSizeScale + 12.0f; // + modulation and wow headroom
        for (auto& l : lines)
            l.prepare (int (maxMs * 0.001f * sampleRate) + 8);
        sizeSmoother.reset (sampleRate, 0.25f);
        modSmoother.reset (sampleRate, 0.05f);
        freezeSmoother.reset (sampleRate, 0.08f);
        reset();
    }

    void setVoicing (const Voicing& v) noexcept
    {
        voicing = v;
        Random r (0x51ACC);
        for (int i = 0; i < numLfos; ++i)
        {
            // Spread rates over ~1.6 octaves so the lines never move in step.
            const float rate = voicing.modRateHz * std::pow (3.0f, float (i) / float (numLfos - 1));
            const float w = twoPi * rate / sampleRate;
            lfoC[size_t (i)] = std::cos (w);
            lfoS[size_t (i)] = std::sin (w);
            const float ph = r.uniform() * twoPi;
            lfoX[size_t (i)] = std::cos (ph);
            lfoY[size_t (i)] = std::sin (ph);
        }
        wow.setFrequency (voicing.wowRateHz, sampleRate);
        flutter.setFrequency (voicing.wowRateHz * 7.3f, sampleRate);
        dirty = true;
    }

    void reset() noexcept
    {
        for (auto& l : lines)
            l.clear();
        shelfLoState.fill (0.0f);
        shelfHiState.fill (0.0f);
        interpState.fill (0.0f);
        sizeSmoother.snap (controls.sizeScale);
        modSmoother.snap (controls.modulation);
        freezeSmoother.snap (controls.freeze ? 1.0f : 0.0f);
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
        modSmoother.setTarget (c.modulation);
        freezeSmoother.setTarget (c.freeze ? 1.0f : 0.0f);
    }

    // Call once per block before process(). Recomputes the loop filters only
    // when something they depend on has moved.
    void beginBlock() noexcept
    {
        // Recompute whenever a value the gains depend on differs from the one
        // they were computed with (including the final step of a ramp).
        const float scale = sizeSmoother.getCurrent();
        const float frz = freezeSmoother.getCurrent();
        const float m = modSmoother.getCurrent();
        if (! dirty && exactlyEqual (scale, computedScale) && exactlyEqual (frz, computedFreeze) && exactlyEqual (m, computedMod))
            return;

        dirty = false;
        computedScale = scale;
        computedFreeze = frz;
        computedMod = m;
        const float rtMid = std::max (0.05f, controls.rt60);
        const float rtLow = std::max (0.05f, rtMid * controls.bassMultiplier);
        const float rtHigh = std::max (0.05f, rtMid * controls.trebleMultiplier);
        const float offset = 2.0f + currentDepth (frz) + meanWow();

        for (int i = 0; i < numLines; ++i)
        {
            const auto n = size_t (i);
            // Effective loop length includes the fixed read offset and the mean modulation offset.
            const float len = voicing.baseLengthsMs[n] * 0.001f * sampleRate * scale + offset;
            // Freeze pulls every band towards a loss of ~1e-5 dB per pass.
            constexpr float frozen = 0.999999f;
            const float gl = mix (rt60Gain (len, rtLow, sampleRate), frozen, frz);
            const float gm = mix (rt60Gain (len, rtMid, sampleRate), frozen, frz);
            const float gh = mix (rt60Gain (len, rtHigh, sampleRate), frozen, frz);
            setShelves (n, gl, gm, gh);
        }
    }

    // Process one stereo sample. Input is injected into alternating lines,
    // output is two decorrelated sums of all lines.
    void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        const float scale = sizeSmoother.next();
        const float frz = freezeSmoother.next();
        modSmoother.next();
        const float depth = currentDepth (frz);
        const float inGain = 1.0f - frz;

        float wowOffset = 0.0f;
        if (voicing.wowDepthMs > 0.0f)
        {
            wow.advance();
            flutter.advance();
            wowOffset = (wow.sine() + 0.15f * flutter.sine() + 1.15f) * voicing.wowDepthMs * 0.001f * sampleRate;
        }

        // Keep the LFO phasors on the unit circle (by sample count, so the
        // output doesn't depend on the host's block size).
        if (++renormCounter >= 256)
        {
            renormCounter = 0;
            for (int i = 0; i < numLfos; ++i)
            {
                const auto n = size_t (i);
                const float k = 1.0f / std::sqrt (lfoX[n] * lfoX[n] + lfoY[n] * lfoY[n]);
                lfoX[n] *= k;
                lfoY[n] *= k;
            }
            wow.renormalise();
            flutter.renormalise();
        }

        // Advance the 8 quadrature LFOs: sine drives lines 0-7, cosine 8-15.
        Lines mod;
        for (int i = 0; i < numLfos; ++i)
        {
            const auto n = size_t (i);
            const float nx = lfoX[n] * lfoC[n] - lfoY[n] * lfoS[n];
            lfoY[n] = lfoX[n] * lfoS[n] + lfoY[n] * lfoC[n];
            lfoX[n] = nx;
            mod[n] = lfoY[n];
            mod[n + numLfos] = nx;
        }

        // Delay times, split into integer index and allpass coefficient.
        const float msToSamples = 0.001f * sampleRate * scale;
        const float base = depth + 2.0f + wowOffset;
        Lines eta;
        std::array<int, numLines> idx;
        for (int i = 0; i < numLines; ++i)
        {
            const auto n = size_t (i);
            const float d = voicing.baseLengthsMs[n] * msToSamples + base + depth * mod[n];
            const int k = int (d - 0.5f);
            const float f = d - float (k);
            idx[n] = k;
            eta[n] = (1.0f - f) / (1.0f + f);
        }

        Lines a, b;
        for (int i = 0; i < numLines; ++i)
        {
            const auto n = size_t (i);
            a[n] = lines[n].read (idx[n]);
            b[n] = lines[n].read (idx[n] + 1);
        }

        // First-order allpass interpolation: flat magnitude, so no top end is
        // lost on each trip round the loop.
        Lines y;
        for (int i = 0; i < numLines; ++i)
        {
            const auto n = size_t (i);
            y[n] = eta[n] * a[n] + b[n] - eta[n] * interpState[n];
            interpState[n] = y[n];
        }

        float l = 0.0f, r = 0.0f;
        for (int i = 0; i < numLines; ++i)
        {
            l += y[size_t (i)] * outSignL[size_t (i)];
            r += y[size_t (i)] * outSignR[size_t (i)];
        }
        outL = l * outputGain;
        outR = r * outputGain;

        // Three-band absorption: flat gain, then low and high first-order shelves.
        for (int i = 0; i < numLines; ++i)
        {
            const auto n = size_t (i);
            const float x0 = y[n] * gMid[n];
            const float x1 = loB0[n] * x0 + shelfLoState[n];
            shelfLoState[n] = loB1[n] * x0 - loA1[n] * x1;
            const float x2 = hiB0[n] * x1 + shelfHiState[n];
            shelfHiState[n] = hiB1[n] * x1 - hiA1[n] * x2;
            y[n] = x2;
        }

        // Saturation loses a little energy on every pass, so Freeze fades it out.
        if (voicing.saturationDrive > 0.0f && frz < 1.0f)
        {
            const float dr = voicing.saturationDrive, invD = 1.0f / dr, wet = 1.0f - frz;
            for (auto& v : y)
                v += (softClip (v * dr) * invD - v) * wet;
        }

        hadamard (y);

        const float gl = inL * inGain, gr = inR * inGain;
        for (int i = 0; i < numLines; ++i)
        {
            const auto n = size_t (i);
            lines[n].push (y[n] + ((i & 1) ? gr : gl) * inSign[n]);
        }
    }

private:
    static constexpr int numLfos = numLines / 2;
    static constexpr float outputGain = 0.35f;

    float currentDepth (float frz) const noexcept
    {
        const float m = modSmoother.getCurrent();
        return m * m * voicing.maxModDepthMs * 0.001f * sampleRate * (1.0f - 0.8f * frz);
    }

    float meanWow() const noexcept { return voicing.wowDepthMs > 0.0f ? 1.15f * voicing.wowDepthMs * 0.001f * sampleRate : 0.0f; }

    static float mix (float a, float b, float t) noexcept { return a + (b - a) * t; }

    // First-order shelves, bilinear with prewarping (same maths as ShelfFilter).
    void setShelves (size_t n, float gl, float gm, float gh) noexcept
    {
        gMid[n] = gm;
        {
            const float sg = std::sqrt (gl / gm), w = twoPi * voicing.lowCrossoverHz;
            const float c = w / std::tan (w / (2.0f * sampleRate));
            // (s + w sg) / (s + w / sg)
            const float a0 = c + w / sg;
            loB0[n] = (c + w * sg) / a0;
            loB1[n] = (w * sg - c) / a0;
            loA1[n] = (w / sg - c) / a0;
        }
        {
            const float g = gh / gm, sg = std::sqrt (g), w = twoPi * voicing.highCrossoverHz;
            const float c = w / std::tan (w / (2.0f * sampleRate));
            // (g s + w sg) / (s + w sg)
            const float a0 = c + w * sg;
            hiB0[n] = (g * c + w * sg) / a0;
            hiB1[n] = (w * sg - g * c) / a0;
            hiA1[n] = (w * sg - c) / a0;
        }
    }

    // In-place fast Walsh-Hadamard transform, normalised to be orthogonal.
    static void hadamard (Lines& v) noexcept
    {
        for (int h = 1; h < numLines; h <<= 1)
            for (int i = 0; i < numLines; i += h << 1)
                for (int j = i; j < i + h; ++j)
                {
                    const float p = v[size_t (j)], q = v[size_t (j + h)];
                    v[size_t (j)] = p + q;
                    v[size_t (j + h)] = p - q;
                }
        for (auto& x : v)
            x *= 0.25f; // 1 / sqrt(16)
    }

    static constexpr Lines inSign { 1, 1, -1, 1, 1, -1, 1, 1, -1, -1, 1, -1, 1, 1, -1, 1 };
    static constexpr Lines outSignL { 1, -1, 1, 1, -1, 1, 1, -1, 1, -1, -1, 1, 1, 1, -1, -1 };
    static constexpr Lines outSignR { 1, 1, -1, 1, 1, 1, -1, -1, -1, 1, 1, 1, -1, 1, 1, -1 };

    float sampleRate = 48000.0f;
    Voicing voicing;
    Controls controls;
    bool dirty = true;
    float computedScale = -1.0f, computedFreeze = -1.0f, computedMod = -1.0f;
    int renormCounter = 0;

    std::array<DelayLine, numLines> lines;
    Lines interpState {};
    Lines gMid {}, loB0 {}, loB1 {}, loA1 {}, hiB0 {}, hiB1 {}, hiA1 {};
    Lines shelfLoState {}, shelfHiState {};
    std::array<float, numLfos> lfoX {}, lfoY {}, lfoC {}, lfoS {};
    QuadratureLfo wow, flutter;
    LinearSmoother sizeSmoother, modSmoother, freezeSmoother;
};
} // namespace sv::dsp
