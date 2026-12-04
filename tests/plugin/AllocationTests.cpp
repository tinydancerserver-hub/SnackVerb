// Proves processBlock never allocates: replaces the global allocator and
// counts allocations made on this thread while processBlock runs.

#include "TestHelpers.h"

#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <cstdlib>
#include <new>

namespace
{
thread_local bool counting = false;
thread_local int allocations = 0;

void* allocate (std::size_t size)
{
    if (counting)
        ++allocations;
    if (void* p = std::malloc (size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}
} // namespace

void* operator new (std::size_t size) { return allocate (size); }
void* operator new[] (std::size_t size) { return allocate (size); }
void* operator new (std::size_t size, const std::nothrow_t&) noexcept
{
    if (counting)
        ++allocations;
    return std::malloc (size == 0 ? 1 : size);
}
void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept
{
    if (counting)
        ++allocations;
    return std::malloc (size == 0 ? 1 : size);
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

using namespace sv;

TEST_CASE ("processBlock never allocates", "[realtime]")
{
    const int shape = GENERATE (0, 1, 2);
    const int flavour = GENERATE (range (0, dsp::numFlavours));

    SnackVerbProcessor p;
    test::setParam (p, params::id::shape, float (shape));
    test::setParam (p, params::id::flavour, float (flavour));
    test::setParam (p, params::id::duck, 40.0f);
    test::setParam (p, params::id::pulseOn, 1.0f);
    test::setParam (p, params::id::pulseTarget, 2.0f); // Both: level and the High Cut
    test::TestPlayHead head;
    head.playing = true;
    head.ppq = 0.0;
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, 256);
    if (shape == 2)
        REQUIRE (test::waitForReverse (p, 256));

    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    juce::Random r (3);
    int total = 0;
    for (int b = 0; b < 400; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
                buffer.setSample (ch, i, r.nextFloat() - 0.5f);

        // Move some parameters mid-stream, as automation would.
        if (b == 100)
            test::setParam (p, params::id::size, 90.0f);
        if (b == 200)
            test::setParam (p, params::id::decay, 8.0f);
        if (b == 300 && shape != 2)
            test::setParam (p, params::id::freeze, 1.0f);
        if (b == 350)
            test::setParam (p, params::id::pulseShape, 3.0f);
        head.ppq = *head.ppq + 256.0 / 48000.0 * 2.0;

        counting = true;
        allocations = 0;
        p.processBlock (buffer, midi);
        counting = false;
        total += allocations;
    }
    INFO ("shape " << shape << " flavour " << flavour);
    CHECK (total == 0);
}
