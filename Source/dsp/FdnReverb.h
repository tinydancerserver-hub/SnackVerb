#pragma once

#include "DspUtils.h"

#include <vector>

namespace snackverb::dsp
{
// Feedback delay network late tail: up to 8 delay lines mixed through a
// Householder matrix, a one-pole damping filter and RT60-derived gain per line,
// and slow delay-length modulation to break up metallic resonances.
//
// Delay lengths (size glide + modulation) are computed at sub-block boundaries
// and ramped linearly per sample, so there are no per-sample transcendental calls.
class FdnReverb
{
public:
    static constexpr int kMaxLines = 8;
    static constexpr float kMinSizeScale = 0.3f;
    static constexpr float kMaxSizeScale = 1.6f;
    static constexpr int kSubBlock = 32;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        maxModDepth = static_cast<float> (0.00025 * fs);

        float longest = 0.0f;
        for (auto t : lengths8Ms)
            longest = std::max (longest, t);
        for (auto t : lengths4Ms)
            longest = std::max (longest, t);

        const auto maxSamples = static_cast<std::size_t> (std::ceil (longest * kMaxSizeScale * 0.001 * fs + maxModDepth)) + 4;
        bufferSize = nextPowerOfTwo (maxSamples);
        mask = bufferSize - 1;
        storage.assign (bufferSize * kMaxLines, 0.0f);

        sizeSmoother.prepare (fs, 0.15f);
        decaySmoother.prepare (fs, 0.05f);
        dampingSmoother.prepare (fs, 0.05f);
        modDepthSmoother.prepare (fs, 0.1f);
        modDepthSmoother.reset (0.0f);
        sizeSmoother.reset (1.0f);
        decaySmoother.reset (2.0f);
        dampingSmoother.reset (0.5f);

        for (int i = 0; i < kMaxLines; ++i)
        {
            // Incommensurate LFO rates (0.11 - 0.83 Hz) and spread start phases.
            lfoPhase[i] = static_cast<float> (i) * 0.785f;
            lfoInc[i] = kTwoPi * (0.11f + 0.1f * static_cast<float> (i) * 0.93f) / static_cast<float> (fs);
        }

        reset();
    }

    void reset()
    {
        std::fill (storage.begin(), storage.end(), 0.0f);
        std::fill (std::begin (lp), std::end (lp), 0.0f);
        std::fill (std::begin (apState), std::end (apState), 0.0f);
        writePos = 0;
        sizeSmoother.reset (sizeSmoother.getTarget());
        decaySmoother.reset (decaySmoother.getTarget());
        dampingSmoother.reset (dampingSmoother.getTarget());
        modDepthSmoother.reset (modDepthSmoother.getTarget());
        modDepth = modDepthSmoother.get();
        updateBlockCoefficients();
        for (int i = 0; i < kMaxLines; ++i)
            currentLength[i] = targetLengthFor (i, sizeSmoother.get()) + modOffset (i);
    }

    void setNumLines (int n)
    {
        n = n <= 4 ? 4 : 8;
        if (n == numLines)
            return;
        numLines = n;
        // Line roles change between Eco and High, so the old tail is not reusable.
        reset();
    }

    int getNumLines() const noexcept { return numLines; }

    void setModulation (float amount01, bool enabled) noexcept
    {
        modDepthSmoother.setTarget (enabled ? std::clamp (amount01, 0.0f, 1.0f) * maxModDepth : 0.0f);
    }

    // size01 in [0,1], decaySeconds is RT60, damping01 in [0,1].
    void setParameters (float size01, float decaySeconds, float damping01) noexcept
    {
        sizeSmoother.setTarget (sizeToScale (size01));
        decaySmoother.setTarget (std::max (0.05f, decaySeconds));
        dampingSmoother.setTarget (std::clamp (damping01, 0.0f, 1.0f));
    }

    static float sizeToScale (float size01) noexcept
    {
        return kMinSizeScale * std::pow (kMaxSizeScale / kMinSizeScale, std::clamp (size01, 0.0f, 1.0f));
    }

    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        for (int offset = 0; offset < n;)
        {
            const auto len = std::min (kSubBlock, n - offset);
            processSubBlock (inL + offset, inR + offset, outL + offset, outR + offset, len);
            offset += len;
        }
    }

private:
    static constexpr float lengths8Ms[8] { 31.7f, 37.3f, 41.9f, 47.3f, 53.1f, 59.7f, 67.3f, 73.9f };
    static constexpr float lengths4Ms[4] { 41.9f, 50.3f, 61.1f, 71.3f };
    static constexpr float inSigns[8] { 1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f };
    static constexpr float outSigns[8] { 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, 1.0f, -1.0f, -1.0f };

    float targetLengthFor (int line, float sizeScale) const noexcept
    {
        const auto ms = numLines == 8 ? lengths8Ms[line] : lengths4Ms[line & 3];
        return ms * sizeScale * 0.001f * static_cast<float> (fs);
    }

    float modOffset (int line) const noexcept { return modDepth * (1.0f + std::sin (lfoPhase[line])); }

    void updateBlockCoefficients() noexcept
    {
        const auto rt60 = decaySmoother.get();
        // Damping 0 must be a flat (a = 1) loop filter, otherwise high frequencies
        // decay faster than the Decay control says even with damping off.
        const auto aMin = 1.0f - std::exp (-kTwoPi * 1200.0f / static_cast<float> (fs));
        dampCoeff = 1.0f - (1.0f - aMin) * std::sqrt (dampingSmoother.get());
        const auto scale = sizeSmoother.get();
        for (int i = 0; i < numLines; ++i)
        {
            const auto lenSamples = targetLengthFor (i, scale);
            gain[i] = std::pow (10.0f, -3.0f * lenSamples / (rt60 * static_cast<float> (fs)));
        }
    }

    void processSubBlock (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        const bool sizeMoving = sizeSmoother.advance (n);
        const bool decayMoving = decaySmoother.advance (n);
        const bool dampMoving = dampingSmoother.advance (n);
        if (sizeMoving || decayMoving || dampMoving || ! coefficientsValid)
        {
            updateBlockCoefficients();
            coefficientsValid = true;
        }

        modDepthSmoother.advance (n);
        modDepth = modDepthSmoother.get() < 1.0e-3f && exactlyEqual (modDepthSmoother.getTarget(), 0.0f) ? 0.0f : modDepthSmoother.get();
        const bool modEnabled = modDepth > 0.0f;

        const auto scale = sizeSmoother.get();
        bool moving = false;
        for (int i = 0; i < numLines; ++i)
        {
            if (modEnabled)
            {
                lfoPhase[i] += lfoInc[i] * static_cast<float> (n);
                if (lfoPhase[i] > kTwoPi)
                    lfoPhase[i] -= kTwoPi;
            }
            lengthEnd[i] = targetLengthFor (i, scale) + modOffset (i);
            lengthInc[i] = (lengthEnd[i] - currentLength[i]) / static_cast<float> (n);
            moving = moving || ! exactlyEqual (lengthInc[i], 0.0f);
        }

        if (numLines == 8)
            moving ? run<8, true> (inL, inR, outL, outR, n) : run<8, false> (inL, inR, outL, outR, n);
        else
            moving ? run<4, true> (inL, inR, outL, outR, n) : run<4, false> (inL, inR, outL, outR, n);
    }

    template <std::size_t N, bool Interpolate>
    void run (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        constexpr float householder = 2.0f / static_cast<float> (N);
        constexpr float inGain = N == 8 ? 0.5f : 0.7071f;
        constexpr float outGain = N == 8 ? 0.5f : 0.7071f;

        float* lines[N];
        for (std::size_t i = 0; i < N; ++i)
            lines[i] = storage.data() + static_cast<std::size_t> (i) * bufferSize;

        float len[N], g[N], st[N], ap[N];
        for (std::size_t i = 0; i < N; ++i)
        {
            len[i] = currentLength[i];
            g[i] = gain[i];
            st[i] = lp[i];
            ap[i] = apState[i];
        }
        const auto a = dampCoeff;

        for (int s = 0; s < n; ++s)
        {
            float v[N];
            for (std::size_t i = 0; i < N; ++i)
            {
                float y;
                if constexpr (Interpolate)
                {
                    // First-order allpass interpolation: unlike linear interpolation it
                    // has a flat magnitude response, so modulation does not shorten the
                    // high-frequency decay. The fractional part is kept in [0.5, 1.5)
                    // so the allpass coefficient stays within (-0.2, 0.34].
                    len[i] += lengthInc[i];
                    const auto di = static_cast<std::size_t> (len[i] - 0.5f);
                    const auto frac = len[i] - static_cast<float> (di);
                    const auto eta = (1.0f - frac) / (1.0f + frac);
                    const auto r0 = (writePos - di) & mask;
                    const auto r1 = (r0 - 1) & mask;
                    y = eta * lines[i][r0] + lines[i][r1] - eta * ap[i];
                }
                else
                {
                    y = lines[i][(writePos - static_cast<std::size_t> (len[i])) & mask];
                }
                ap[i] = y;
                st[i] += a * (y - st[i]);
                v[i] = st[i] * g[i];
            }

            float sum = 0.0f, l = 0.0f, r = 0.0f;
            for (std::size_t i = 0; i < N; ++i)
            {
                sum += v[i];
                if (i & 1)
                    r += outSigns[i] * v[i];
                else
                    l += outSigns[i] * v[i];
            }
            outL[s] = l * outGain;
            outR[s] = r * outGain;

            const auto fb = sum * householder;
            const float xl = inL[s] * inGain, xr = inR[s] * inGain;
            for (std::size_t i = 0; i < N; ++i)
                lines[i][writePos] = v[i] - fb + inSigns[i] * ((i & 1) ? xr : xl);

            writePos = (writePos + 1) & mask;
        }

        for (std::size_t i = 0; i < N; ++i)
        {
            currentLength[i] = lengthEnd[i];
            lp[i] = st[i];
            apState[i] = ap[i];
        }
    }

    double fs = 48000.0;
    std::vector<float> storage;
    std::size_t bufferSize = 0, mask = 0, writePos = 0;
    int numLines = 8;

    BlockSmoother sizeSmoother, decaySmoother, dampingSmoother;
    bool coefficientsValid = false;
    float dampCoeff = 0.5f;
    float gain[kMaxLines] {}, lp[kMaxLines] {}, currentLength[kMaxLines] {}, lengthInc[kMaxLines] {},
        lengthEnd[kMaxLines] {}, apState[kMaxLines] {}, lfoPhase[kMaxLines] {}, lfoInc[kMaxLines] {};
    BlockSmoother modDepthSmoother;
    float modDepth = 0.0f, maxModDepth = 0.0f;
};
} // namespace snackverb::dsp
