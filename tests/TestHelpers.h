#pragma once

#include "dsp/SnackVerbEngine.h"

#include <cmath>
#include <random>
#include <vector>

#if defined(__SSE__) || defined(_M_X64)
    #include <xmmintrin.h>
#endif

namespace snackverb::test
{
// Mirrors juce::ScopedNoDenormals for tests that drive the engine directly.
struct FlushDenormals
{
#if defined(__SSE__) || defined(_M_X64)
    FlushDenormals() : saved (_mm_getcsr()) { _mm_setcsr (saved | 0x8040); }
    ~FlushDenormals() { _mm_setcsr (saved); }
    unsigned int saved;
#endif
};

struct Stereo
{
    std::vector<float> l, r;
    explicit Stereo (std::size_t n = 0) : l (n, 0.0f), r (n, 0.0f) {}
    std::size_t size() const { return l.size(); }
};

inline dsp::EngineParameters wetOnly (dsp::EngineParameters p = {})
{
    p.mix = 1.0f;
    return p;
}

// Renders `input` through a freshly prepared engine in fixed-size blocks.
inline Stereo render (const dsp::EngineParameters& p, Stereo input, double fs = 48000.0, int block = 128)
{
    FlushDenormals ftz;
    dsp::SnackVerbEngine engine;
    engine.setParameters (p);
    engine.prepare (fs, block);
    for (std::size_t pos = 0; pos < input.size(); pos += static_cast<std::size_t> (block))
    {
        const auto n = static_cast<int> (std::min<std::size_t> (static_cast<std::size_t> (block), input.size() - pos));
        engine.setParameters (p);
        engine.process (input.l.data() + pos, input.r.data() + pos, n);
    }
    return input;
}

inline Stereo impulse (std::size_t length)
{
    Stereo s (length);
    s.l[0] = s.r[0] = 1.0f;
    return s;
}

inline Stereo noise (std::size_t length, std::size_t activeLength, unsigned seed = 1)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
    Stereo s (length);
    for (std::size_t i = 0; i < std::min (length, activeLength); ++i)
    {
        s.l[i] = dist (rng);
        s.r[i] = dist (rng);
    }
    return s;
}

inline bool allFinite (const Stereo& s)
{
    for (std::size_t i = 0; i < s.size(); ++i)
        if (! std::isfinite (s.l[i]) || ! std::isfinite (s.r[i]))
            return false;
    return true;
}

inline double energy (const Stereo& s, std::size_t from, std::size_t to)
{
    double e = 0.0;
    for (auto i = from; i < std::min (to, s.size()); ++i)
        e += double (s.l[i]) * s.l[i] + double (s.r[i]) * s.r[i];
    return e;
}

inline float peak (const Stereo& s, std::size_t from = 0, std::size_t to = SIZE_MAX)
{
    float p = 0.0f;
    for (auto i = from; i < std::min (to, s.size()); ++i)
        p = std::max ({ p, std::abs (s.l[i]), std::abs (s.r[i]) });
    return p;
}

inline double toDb (double energyRatio) { return 10.0 * std::log10 (std::max (energyRatio, 1.0e-30)); }
} // namespace snackverb::test
