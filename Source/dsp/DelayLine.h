#pragma once

#include "Common.h"

#include <vector>

namespace sv::dsp
{
// Circular delay buffer with a power-of-two size, so wrapping is a mask.
// Memory is only allocated in prepare(); every other call is real-time safe.
class DelayLine
{
public:
    void prepare (int maxDelaySamples)
    {
        int size = 4;
        while (size < maxDelaySamples + 4)
            size <<= 1;
        buffer.assign (size_t (size), 0.0f);
        mask = size - 1;
        writePos = 0;
    }

    void clear() noexcept { std::fill (buffer.begin(), buffer.end(), 0.0f); }

    void push (float x) noexcept
    {
        writePos = (writePos + 1) & mask;
        buffer[size_t (writePos)] = x;
    }

    // Delay of 0 returns the most recently pushed sample.
    float read (int delay) const noexcept { return buffer[size_t ((writePos - delay) & mask)]; }

    float readLinear (float delay) const noexcept
    {
        const int i = int (delay);
        const float f = delay - float (i);
        const float a = read (i), b = read (i + 1);
        return a + f * (b - a);
    }

    // 4-point, 3rd-order Hermite. Much flatter top end than linear
    // interpolation, which matters for modulated lines inside a feedback loop.
    float readCubic (float delay) const noexcept
    {
        const int i = int (delay);
        const float f = delay - float (i);
        const float xm1 = read (i - 1), x0 = read (i), x1 = read (i + 1), x2 = read (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

    int capacity() const noexcept { return mask - 3; }

    // First-order allpass (Thiran) interpolated read. Unlike polynomial
    // interpolation it has a perfectly flat magnitude response, so a modulated
    // line inside a feedback loop doesn't lose top end on every pass. The
    // fractional part is kept in [0.5, 1.5) where the filter is well behaved.
    // `state` is the caller's per-read-head filter memory.
    float readAllpass (float delay, float& state) const noexcept
    {
        const int i = int (delay - 0.5f);
        const float f = delay - float (i);
        const float eta = (1.0f - f) / (1.0f + f);
        const float y = eta * read (i) + read (i + 1) - eta * state;
        state = y;
        return y;
    }

private:
    std::vector<float> buffer;
    int mask = 0, writePos = 0;
};

// Schroeder allpass with its own delay line: y = -g x + d, d' = x + g y.
// Lossless at every frequency, used for diffusion both inside and outside
// feedback loops.
class Allpass
{
public:
    void prepare (int maxDelaySamples) { line.prepare (maxDelaySamples); }
    void clear() noexcept { line.clear(); }

    float process (float x, int delay, float g) noexcept
    {
        const float d = line.read (delay - 1);
        const float v = x + g * d;
        line.push (v);
        return d - g * v;
    }

    float processModulated (float x, float delay, float g) noexcept
    {
        const float d = line.readCubic (delay - 1.0f);
        const float v = x + g * d;
        line.push (v);
        return d - g * v;
    }

    // Read a tap from inside the allpass's delay (Dattorro output taps).
    float tap (int delay) const noexcept { return line.read (delay); }

private:
    DelayLine line;
};
} // namespace sv::dsp
