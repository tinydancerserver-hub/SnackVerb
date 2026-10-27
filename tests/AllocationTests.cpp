#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cstdlib>
#include <new>

// Replacing the global allocator lets us assert that processBlock never allocates.
namespace
{
thread_local bool trackAllocations = false;
std::atomic<int> allocationCount { 0 };

void* countedAlloc (std::size_t size)
{
    if (trackAllocations)
        ++allocationCount;
    if (auto* ptr = std::malloc (size == 0 ? 1 : size))
        return ptr;
    throw std::bad_alloc();
}
} // namespace

void* operator new (std::size_t size) { return countedAlloc (size); }
void* operator new[] (std::size_t size) { return countedAlloc (size); }
void operator delete (void* ptr) noexcept { std::free (ptr); }
void operator delete[] (void* ptr) noexcept { std::free (ptr); }
void operator delete (void* ptr, std::size_t) noexcept { std::free (ptr); }
void operator delete[] (void* ptr, std::size_t) noexcept { std::free (ptr); }

TEST_CASE ("processBlock performs no heap allocations", "[processor][cpu]")
{
    juce::ScopedJuceInitialiser_GUI init;
    SnackVerbProcessor proc;
    proc.prepareToPlay (48000.0, 128);

    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    juce::Random rng (1);

    // Sanity check that the replacement allocator is the one in use.
    trackAllocations = true;
    void* volatile probe = ::operator new (16);
    trackAllocations = false;
    ::operator delete (probe);
    REQUIRE (allocationCount.load() == 1);

    allocationCount = 0;
    for (int block = 0; block < 2000; ++block)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 128; ++i)
                buffer.setSample (ch, i, block < 1000 ? rng.nextFloat() - 0.5f : 0.0f);

        // Parameter changes (including Eco/High switches) happen off the audio thread.
        if (block % 50 == 0)
            for (auto* param : proc.getParameters())
                param->setValueNotifyingHost (rng.nextFloat());

        trackAllocations = true;
        proc.processBlock (buffer, midi);
        trackAllocations = false;
    }
    CHECK (allocationCount.load() == 0);
}

TEST_CASE ("Reverse modes and window changes perform no heap allocations", "[processor][cpu][reverse]")
{
    juce::ScopedJuceInitialiser_GUI init;
    SnackVerbProcessor proc;
    proc.prepareToPlay (48000.0, 128);

    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    juce::Random rng (2);
    auto set = [&proc] (const char* id, float plain) {
        auto* param = proc.getValueTreeState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    };

    allocationCount = 0;
    for (int block = 0; block < 6000; ++block)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 128; ++i)
                buffer.setSample (ch, i, (block % 400) < 20 ? rng.nextFloat() - 0.5f : 0.0f);

        if (block % 300 == 0)
        {
            set (snackverb::params::reverseMode, float ((block / 300) % 3));
            set (snackverb::params::reverseSync, (block / 900) % 2 == 0 ? 1.0f : 0.0f);
            set (snackverb::params::reverseDivision, float (rng.nextInt (4)));
            set (snackverb::params::reverseWindowMs, 50.0f + 1950.0f * rng.nextFloat());
        }

        trackAllocations = true;
        proc.processBlock (buffer, midi);
        trackAllocations = false;
    }
    CHECK (allocationCount.load() == 0);
}
