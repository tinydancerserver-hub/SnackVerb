#pragma once

#include "DspUtils.h"

namespace snackverb::dsp
{
// Zero-latency "reverse" swell: when the dry input has an onset, the wet tail is
// ducked quickly and then rises along an exponential curve over the rise time,
// the shape a reversed decay would have. Holds fully open between onsets.
class SwellEnvelope
{
public:
    static constexpr float kFallSeconds = 0.01f;
    static constexpr float kCurve = 4.6f; // rise spans ~40 dB, like a reversed tail
    static constexpr float kOnsetThreshold = 0.003f; // -50 dBFS

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        fastAttack = coeff (0.001);
        fastRelease = coeff (0.03);
        slowCoeff = coeff (0.12);
        fallStep = 1.0f / (kFallSeconds * static_cast<float> (fs));
        curveEnd = std::exp (kCurve);
        setRiseSamples (static_cast<int> (0.5 * fs));
        reset();
    }

    void reset() noexcept
    {
        gain = 1.0f;
        stage = Stage::open;
        fastEnv = slowEnv = 0.0f;
        armed = true;
        curve = 1.0f;
    }

    void setRiseSamples (int samples) noexcept
    {
        riseStep = std::exp (kCurve / static_cast<float> (std::max (1, samples)));
    }

    // Detects onsets on `dryL/dryR` and applies the swell gain to `wetL/wetR` in place.
    void process (float* wetL, float* wetR, const float* dryL, const float* dryR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const auto x = std::max (std::abs (dryL[i]), std::abs (dryR[i]));
            fastEnv += (x > fastEnv ? fastAttack : fastRelease) * (x - fastEnv);
            slowEnv += slowCoeff * (x - slowEnv);

            if (armed && fastEnv > kOnsetThreshold && fastEnv > 2.0f * slowEnv)
            {
                armed = false;
                stage = Stage::falling;
            }
            else if (! armed && fastEnv < 1.25f * slowEnv)
            {
                armed = true;
            }

            switch (stage)
            {
                case Stage::falling:
                    gain -= fallStep;
                    if (gain <= 0.0f)
                    {
                        gain = 0.0f;
                        curve = 1.0f;
                        stage = Stage::rising;
                    }
                    break;
                case Stage::rising:
                    curve *= riseStep;
                    if (curve >= curveEnd)
                    {
                        gain = 1.0f;
                        stage = Stage::open;
                    }
                    else
                    {
                        gain = (curve - 1.0f) / (curveEnd - 1.0f);
                    }
                    break;
                case Stage::open:
                    break;
            }

            wetL[i] *= gain;
            wetR[i] *= gain;
        }
    }

    float getGain() const noexcept { return gain; }

private:
    enum class Stage { open, falling, rising };

    float coeff (double seconds) const noexcept { return 1.0f - static_cast<float> (std::exp (-1.0 / (seconds * fs))); }

    double fs = 48000.0;
    float fastAttack = 0.0f, fastRelease = 0.0f, slowCoeff = 0.0f;
    float fastEnv = 0.0f, slowEnv = 0.0f;
    bool armed = true;
    Stage stage = Stage::open;
    float gain = 1.0f, fallStep = 0.0f;
    float curve = 1.0f, curveEnd = 1.0f, riseStep = 1.0f;
};
} // namespace snackverb::dsp
