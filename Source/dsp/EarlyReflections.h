#pragma once

#include "DspUtils.h"

#include <vector>

namespace snackverb::dsp
{
// Stereo tapped delay line. Each pattern defines different tap times per channel
// (decorrelated left/right), scaled by the Size control.
class EarlyReflections
{
public:
    enum class Pattern { room, hall, plate };

    static constexpr int kMaxTaps = 8;
    static constexpr float kMaxSizeScale = 1.5f;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        float longest = 0.0f;
        for (const auto& p : patterns)
            for (const auto& ch : p.timesMs)
                for (auto t : ch)
                    longest = std::max (longest, t);

        const auto maxSamples = static_cast<std::size_t> (std::ceil (longest * kMaxSizeScale * 0.001 * fs)) + 2;
        const auto size = nextPowerOfTwo (maxSamples);
        mask = size - 1;
        for (auto& b : buffer)
            b.assign (size, 0.0f);
        writePos = 0;
        updateTaps();
    }

    void reset()
    {
        for (auto& b : buffer)
            std::fill (b.begin(), b.end(), 0.0f);
    }

    void setPattern (Pattern p) noexcept
    {
        if (p != pattern)
        {
            pattern = p;
            updateTaps();
        }
    }

    // scale in [0.3, kMaxSizeScale]
    void setSizeScale (float scale) noexcept
    {
        scale = std::clamp (scale, 0.3f, kMaxSizeScale);
        if (! exactlyEqual (scale, sizeScale))
        {
            sizeScale = scale;
            updateTaps();
        }
    }

    void setNumTaps (int n) noexcept
    {
        n = std::clamp (n, 1, kMaxTaps);
        if (n != numTaps)
        {
            numTaps = n;
            updateTaps();
        }
    }

    // Longest tap in samples: input silence for this long means the ER output is silent.
    std::size_t getMaxTapSamples() const noexcept { return mask + 1; }

    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        auto* bl = buffer[0].data();
        auto* br = buffer[1].data();
        for (int i = 0; i < n; ++i)
        {
            bl[writePos] = inL[i];
            br[writePos] = inR[i];

            float l = 0.0f, r = 0.0f;
            for (int t = 0; t < numTaps; ++t)
            {
                l += tapGain[0][t] * bl[(writePos - tapDelay[0][t]) & mask];
                r += tapGain[1][t] * br[(writePos - tapDelay[1][t]) & mask];
            }
            outL[i] = l;
            outR[i] = r;
            writePos = (writePos + 1) & mask;
        }
    }

private:
    struct PatternData
    {
        // Taps are ordered loudest first so Eco mode can drop the tail end.
        float timesMs[2][kMaxTaps];
        float gains[kMaxTaps];
    };

    static constexpr PatternData patterns[3] {
        { { { 4.3f, 7.9f, 11.3f, 15.7f, 19.1f, 23.9f, 29.3f, 34.1f },
              { 5.1f, 8.7f, 12.7f, 16.3f, 21.1f, 25.7f, 31.1f, 36.7f } },
          { 0.84f, -0.72f, 0.63f, -0.55f, 0.47f, -0.40f, 0.33f, -0.27f } },
        { { { 9.7f, 17.3f, 25.1f, 34.9f, 43.3f, 55.7f, 67.1f, 79.3f },
              { 11.9f, 19.7f, 28.3f, 37.1f, 47.9f, 59.3f, 71.9f, 84.7f } },
          { 0.78f, -0.70f, 0.64f, -0.58f, 0.52f, -0.47f, 0.42f, -0.37f } },
        { { { 1.3f, 2.9f, 4.1f, 5.9f, 7.3f, 8.9f, 10.7f, 12.1f },
              { 1.7f, 3.3f, 4.7f, 6.1f, 7.9f, 9.7f, 11.3f, 13.1f } },
          { 0.70f, -0.66f, 0.62f, -0.58f, 0.54f, -0.50f, 0.46f, -0.42f } },
    };

    void updateTaps() noexcept
    {
        if (mask == 0)
            return;
        const auto& p = patterns[static_cast<int> (pattern)];
        float energy = 0.0f;
        for (int t = 0; t < numTaps; ++t)
            energy += p.gains[t] * p.gains[t];
        const auto norm = 1.0f / std::sqrt (energy);

        for (int ch = 0; ch < 2; ++ch)
            for (int t = 0; t < numTaps; ++t)
            {
                const auto samples = p.timesMs[ch][t] * sizeScale * 0.001f * static_cast<float> (fs);
                tapDelay[ch][t] = std::min (static_cast<std::size_t> (samples), mask);
                tapGain[ch][t] = p.gains[t] * norm;
            }
    }

    double fs = 48000.0;
    std::vector<float> buffer[2];
    std::size_t mask = 0, writePos = 0;
    Pattern pattern = Pattern::hall;
    float sizeScale = 1.0f;
    int numTaps = kMaxTaps;
    std::size_t tapDelay[2][kMaxTaps] {};
    float tapGain[2][kMaxTaps] {};
};
} // namespace snackverb::dsp
