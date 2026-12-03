#pragma once

// Measurement helpers for the DSP tests: impulse responses, energy decay
// curves, RT60 by T30 fit, band filtering and simple statistics.

#include "dsp/Common.h"

#include <cmath>
#include <functional>
#include <numeric>
#include <vector>

namespace sv::test
{
using Buffer = std::vector<float>;

struct Stereo
{
    Buffer left, right;

    explicit Stereo (size_t n = 0) : left (n, 0.0f), right (n, 0.0f) {}
    size_t size() const { return left.size(); }
};

inline double energy (const Buffer& b, size_t from = 0, size_t to = SIZE_MAX)
{
    to = std::min (to, b.size());
    double e = 0.0;
    for (size_t i = from; i < to; ++i)
        e += double (b[i]) * b[i];
    return e;
}

inline float peak (const Buffer& b, size_t from = 0, size_t to = SIZE_MAX)
{
    to = std::min (to, b.size());
    float p = 0.0f;
    for (size_t i = from; i < to; ++i)
        p = std::max (p, std::abs (b[i]));
    return p;
}

inline bool allFinite (const Buffer& b)
{
    for (float x : b)
        if (! std::isfinite (x))
            return false;
    return true;
}

// Butterworth-ish band isolation with cascaded SVFs, run forwards only.
inline Buffer bandpass (const Buffer& in, float lowHz, float highHz, float sampleRate)
{
    Buffer out (in);
    for (int pass = 0; pass < 2; ++pass)
    {
        dsp::Svf hp, lp;
        hp.set (lowHz, 0.7071f, sampleRate);
        lp.set (highHz, 0.7071f, sampleRate);
        for (auto& x : out)
        {
            if (lowHz > 0.0f)
                x = hp.highpass (x);
            if (highHz < 0.5f * sampleRate)
                x = lp.lowpass (x);
        }
    }
    return out;
}

// RT60 from a T30 line fit (-5 dB to -35 dB) on the Schroeder energy decay
// curve. Returns a negative value if the curve never reaches -35 dB.
inline double rt60 (const Buffer& ir, float sampleRate, double fromDb = -5.0, double toDb = -35.0)
{
    std::vector<double> edc (ir.size());
    double acc = 0.0;
    for (size_t i = ir.size(); i-- > 0;)
    {
        acc += double (ir[i]) * ir[i];
        edc[i] = acc;
    }
    if (acc <= 0.0)
        return -1.0;

    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int n = 0;
    bool reached = false;
    for (size_t i = 0; i < edc.size(); ++i)
    {
        const double db = 10.0 * std::log10 (edc[i] / acc + 1e-300);
        if (db > fromDb)
            continue;
        if (db < toDb)
        {
            reached = true;
            break;
        }
        const double t = double (i) / sampleRate;
        sx += t; sy += db; sxx += t * t; sxy += t * db; ++n;
    }
    if (! reached || n < 10)
        return -1.0;
    const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx); // dB per second
    return -60.0 / slope;
}

inline Buffer sum (const Stereo& s)
{
    Buffer m (s.size());
    for (size_t i = 0; i < m.size(); ++i)
        m[i] = s.left[i] + s.right[i];
    return m;
}

inline double correlation (const Buffer& a, const Buffer& b, size_t from = 0, size_t to = SIZE_MAX)
{
    to = std::min ({ to, a.size(), b.size() });
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = from; i < to; ++i)
    {
        ab += double (a[i]) * b[i];
        aa += double (a[i]) * a[i];
        bb += double (b[i]) * b[i];
    }
    return ab / std::sqrt (aa * bb + 1e-30);
}

// Largest sample-to-sample jump, a crude but effective click detector for
// signals that are otherwise smooth.
inline float maxStep (const Buffer& b, size_t from = 1, size_t to = SIZE_MAX)
{
    to = std::min (to, b.size());
    float m = 0.0f;
    for (size_t i = std::max<size_t> (from, 1); i < to; ++i)
        m = std::max (m, std::abs (b[i] - b[i - 1]));
    return m;
}

// Envelope in dB over consecutive windows (RMS).
inline std::vector<double> envelopeDb (const Buffer& b, size_t window)
{
    std::vector<double> env;
    for (size_t i = 0; i + window <= b.size(); i += window)
        env.push_back (10.0 * std::log10 (energy (b, i, i + window) / double (window) + 1e-30));
    return env;
}
} // namespace sv::test
