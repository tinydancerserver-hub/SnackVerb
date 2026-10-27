#pragma once

#include "DspUtils.h"

namespace snackverb::dsp
{
// Topology-preserving-transform state variable filter (Simper/Zavalishin).
// Stays stable while its cutoff moves, so coefficients can be updated per block.
class Svf
{
public:
    enum class Type { lowPass, highPass };

    void setType (Type t) noexcept { type = t; }

    void setCutoff (float cutoffHz, double sampleRate, float q = 0.7071f) noexcept
    {
        const auto fc = std::clamp (cutoffHz, 10.0f, 0.49f * static_cast<float> (sampleRate));
        const auto g = std::tan (std::numbers::pi_v<float> * fc / static_cast<float> (sampleRate));
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void reset() noexcept { ic1 = ic2 = 0.0f; }

    float process (float v0) noexcept
    {
        const auto v3 = v0 - ic2;
        const auto v1 = a1 * ic1 + a2 * v3;
        const auto v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return type == Type::lowPass ? v2 : v0 - k * v1 - v2;
    }

    void processBlock (float* data, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
            data[i] = process (data[i]);
    }

private:
    Type type = Type::lowPass;
    float k = 1.4142f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;
};
} // namespace snackverb::dsp
