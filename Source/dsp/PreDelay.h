#pragma once

#include "DspUtils.h"

#include <vector>

namespace snackverb::dsp
{
// Stereo pre-delay with a ramped, linearly interpolated delay time so that
// moving the control glides instead of clicking.
class PreDelay
{
public:
    void prepare (double sampleRate, float maxDelayMs)
    {
        fs = sampleRate;
        const auto maxSamples = static_cast<std::size_t> (std::ceil (maxDelayMs * 0.001 * fs)) + 4;
        const auto size = nextPowerOfTwo (maxSamples);
        mask = size - 1;
        maxDelaySamples = static_cast<float> (maxSamples - 4);
        for (auto& b : buffer)
            b.assign (size, 0.0f);
        delay.setRampLength (static_cast<int> (0.05 * fs));
        delay.reset (0.0f);
        writePos = 0;
    }

    void reset()
    {
        for (auto& b : buffer)
            std::fill (b.begin(), b.end(), 0.0f);
        delay.reset (delay.getTarget());
    }

    void setDelayMs (float ms) noexcept
    {
        delay.setTarget (std::clamp (ms * 0.001f * static_cast<float> (fs), 0.0f, maxDelaySamples));
    }

    void snapToTarget() noexcept { delay.reset (delay.getTarget()); }

    float getDelaySamples() const noexcept { return delay.getTarget(); }

    // In-place on both channels.
    void process (float* left, float* right, int n) noexcept
    {
        auto* bl = buffer[0].data();
        auto* br = buffer[1].data();
        for (int i = 0; i < n; ++i)
        {
            bl[writePos] = left[i];
            br[writePos] = right[i];

            const auto d = delay.next();
            const auto di = static_cast<std::size_t> (d);
            const auto frac = d - static_cast<float> (di);
            const auto r0 = (writePos - di) & mask;
            const auto r1 = (r0 - 1) & mask;
            left[i] = bl[r0] + frac * (bl[r1] - bl[r0]);
            right[i] = br[r0] + frac * (br[r1] - br[r0]);

            writePos = (writePos + 1) & mask;
        }
    }

private:
    double fs = 48000.0;
    std::vector<float> buffer[2];
    std::size_t mask = 0, writePos = 0;
    float maxDelaySamples = 0.0f;
    LinearRamp delay;
};
} // namespace snackverb::dsp
