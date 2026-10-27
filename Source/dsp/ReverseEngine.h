#pragma once

#include "DspUtils.h"

#include <vector>

namespace snackverb::dsp
{
// True reverse: the wet signal is cut into windows of W samples that overlap by
// 50 %, and each window is played backwards once it has been fully recorded.
// A grain of age k (0 <= k < W) reads the sample written 2k + 1 samples ago,
// weighted by a Hann window; two grains are always active, H = W/2 apart, so
// their weights sum to exactly 1 and grain boundaries start and end at zero gain.
// Average delay through the stage is W, which is what gets reported to the host.
class ReverseEngine
{
public:
    void prepare (double sampleRate, int maxWindowSamples)
    {
        fs = sampleRate;
        const auto size = nextPowerOfTwo (static_cast<std::size_t> (2 * maxWindowSamples + 4));
        mask = size - 1;
        maxWindow = maxWindowSamples & ~1;
        for (auto& h : history)
            h.assign (size, 0.0f);
        setWindow (std::min (maxWindow, 2 * static_cast<int> (0.25 * fs)));
        reset();
    }

    void reset()
    {
        for (auto& h : history)
            std::fill (h.begin(), h.end(), 0.0f);
        writePos = 0;
        restartGrains();
    }

    // Even window length in samples. Restarts the grain grid; the recorded
    // history is kept, so a change only needs a short fade from the caller.
    void setWindow (int samples) noexcept
    {
        window = std::clamp (samples & ~1, 2, maxWindow);
        half = window / 2;
        const auto theta = static_cast<double> (kTwoPi) / window;
        rotCos = std::cos (theta);
        rotSin = std::sin (theta);
        restartGrains();
    }

    int getWindow() const noexcept { return window; }

    // Records wet input without producing output (keeps history valid while the
    // stage is in another mode, so switching in does not replay stale audio).
    void record (const float* l, const float* r, int n) noexcept
    {
        auto* hl = history[0].data();
        auto* hr = history[1].data();
        for (int i = 0; i < n; ++i)
        {
            hl[writePos] = l[i];
            hr[writePos] = r[i];
            writePos = (writePos + 1) & mask;
        }
    }

    void process (float* l, float* r, int n) noexcept
    {
        auto* hl = history[0].data();
        auto* hr = history[1].data();
        const auto w = static_cast<std::size_t> (window);
        for (int i = 0; i < n; ++i)
        {
            hl[writePos] = l[i];
            hr[writePos] = r[i];

            const auto c = static_cast<float> (cosPhase);
            const auto gainNew = 0.5f - 0.5f * c; // grain of age h
            const auto gainOld = 0.5f + 0.5f * c; // grain of age h + H
            const auto twoH = 2 * static_cast<std::size_t> (age);
            const auto rNew = (writePos - twoH - 1) & mask;
            const auto rOld = (writePos - twoH - w - 1) & mask;
            l[i] = gainNew * hl[rNew] + gainOld * hl[rOld];
            r[i] = gainNew * hr[rNew] + gainOld * hr[rOld];

            writePos = (writePos + 1) & mask;
            if (++age == half)
            {
                restartGrains();
            }
            else
            {
                const auto nc = cosPhase * rotCos - sinPhase * rotSin;
                sinPhase = sinPhase * rotCos + cosPhase * rotSin;
                cosPhase = nc;
            }
        }
    }

private:
    void restartGrains() noexcept
    {
        age = 0;
        cosPhase = 1.0;
        sinPhase = 0.0;
    }

    double fs = 48000.0;
    std::vector<float> history[2];
    std::size_t mask = 0, writePos = 0;
    int window = 2, half = 1, maxWindow = 2, age = 0;
    double rotCos = 1.0, rotSin = 0.0, cosPhase = 1.0, sinPhase = 0.0;
};
} // namespace snackverb::dsp
