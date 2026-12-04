#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace sv
{
// Audio thread -> editor: a lock-free FIFO of the mono wet signal for the
// spectrum, plus peak levels. If no editor is reading, pushes are dropped.
class Analyser
{
public:
    static constexpr int capacity = 1 << 14;

    void push (const float* left, const float* right, int numSamples) noexcept
    {
        int start1, size1, start2, size2;
        fifo.prepareToWrite (numSamples, start1, size1, start2, size2);
        auto write = [&] (int dest, int src, int n) {
            for (int i = 0; i < n; ++i)
                buffer[size_t (dest + i)] = 0.5f * (left[src + i] + right[src + i]);
        };
        write (start1, 0, size1);
        write (start2, size1, size2);
        fifo.finishedWrite (size1 + size2);
    }

    // Editor: reads up to `max` of the newest samples into dest, returns count.
    int pull (float* dest, int max) noexcept
    {
        int start1, size1, start2, size2;
        fifo.prepareToRead (juce::jmin (max, fifo.getNumReady()), start1, size1, start2, size2);
        std::copy_n (buffer.data() + start1, size1, dest);
        std::copy_n (buffer.data() + start2, size2, dest + size1);
        fifo.finishedRead (size1 + size2);
        return size1 + size2;
    }

    void setLevels (float in, float wet) noexcept
    {
        inputPeak.store (in, std::memory_order_relaxed);
        wetPeak.store (wet, std::memory_order_relaxed);
    }

    std::atomic<float> inputPeak { 0.0f }, wetPeak { 0.0f };
    std::atomic<float> swellProgress { 1.0f };
    std::atomic<bool> idle { true };
    // Where Pulse is at the end of the last block: in quarter notes, and in
    // cycles of its shape (the editor draws the moving dot from these).
    std::atomic<double> pulseQuarters { 0.0 }, pulseCycles { 0.0 };

private:
    juce::AbstractFifo fifo { capacity };
    std::array<float, capacity> buffer {};
};
} // namespace sv
