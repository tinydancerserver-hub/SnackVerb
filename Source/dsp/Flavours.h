#pragma once

// The five flavours and everything that makes them sound different. The
// user-facing names and descriptions live here too so the editor, the
// parameter layout and the tests all agree.

#include "Fdn.h"

#include <array>
#include <string_view>

namespace sv::dsp
{
enum class Flavour
{
    crisp = 0,
    chewy,
    crumbly,
    fizzy,
    stale
};

inline constexpr int numFlavours = 5;

struct FlavourInfo
{
    std::string_view name;        // snack name shown on the button
    std::string_view kind;        // what it is, in plain words
    std::string_view description; // one line for the tooltip and display
};

inline constexpr std::array<FlavourInfo, numFlavours> flavourInfo { {
    { "Crisp", "Bright plate", "A bright, smooth metal plate. Great on vocals and snares." },
    { "Chewy", "Lush hall", "A big, warm concert hall with a gentle chorus. Pads, keys, strings." },
    { "Crumbly", "Small room", "A tight room full of early reflections. Drums, guitars, anything that needs a space." },
    { "Fizzy", "Shimmer", "A hall that keeps rising an octave as it fades. Ambient and dreamy." },
    { "Stale", "Lo-fi", "A dark, crunchy, wobbly tape-and-sampler reverb. Beats and vibes." },
} };

struct FlavourVoicing
{
    bool isPlate = false;
    Fdn::Voicing fdn;
    float minSizeScale = 0.5f, maxSizeScale = 1.5f;
    float erFirstMs = 3.0f, erLastMs = 40.0f, erLevel = 0.0f;
    float tankInputFromEr = 0.0f; // how much of the ER cloud feeds the tank
    float shimmer = 0.0f;         // octave-up feedback gain (Fizzy)
    bool loFi = false;            // Stale
    float wetTrim = 1.0f;         // level match between flavours (measured, see tests)
    float rt60Scale = 1.0f;       // decay calibration, so the Decay knob reads true
};

inline FlavourVoicing voicingFor (Flavour f)
{
    FlavourVoicing v;
    auto setLengths = [&v] (std::array<float, Fdn::numLines> ms) { v.fdn.baseLengthsMs = ms; };

    switch (f)
    {
        case Flavour::crisp:
            v.isPlate = true;
            v.minSizeScale = 0.55f;
            v.maxSizeScale = 1.35f;
            v.wetTrim = 1.3f;
            v.rt60Scale = 0.92f;
            break;

        case Flavour::chewy:
            setLengths ({ 29.7f, 33.1f, 36.3f, 39.9f, 43.7f, 47.3f, 51.1f, 55.9f, 59.3f, 64.1f, 68.9f, 73.7f, 79.3f, 84.1f, 89.9f, 97.3f });
            v.fdn.maxModDepthMs = 2.2f;
            v.fdn.modRateHz = 0.3f;
            v.minSizeScale = 0.35f;
            v.maxSizeScale = 1.8f;
            v.erFirstMs = 8.0f;
            v.erLastMs = 70.0f;
            v.erLevel = 0.25f;
            v.tankInputFromEr = 0.3f;
            v.wetTrim = 0.355f;
            break;

        case Flavour::crumbly:
            setLengths ({ 7.3f, 8.1f, 9.2f, 10.1f, 11.3f, 12.2f, 13.7f, 14.9f, 16.1f, 17.6f, 19.3f, 20.9f, 22.7f, 24.1f, 26.3f, 28.7f });
            v.fdn.maxModDepthMs = 0.35f;
            v.fdn.modRateHz = 0.8f;
            v.fdn.highCrossoverHz = 4000.0f;
            v.minSizeScale = 0.4f;
            v.maxSizeScale = 1.7f;
            v.erFirstMs = 1.5f;
            v.erLastMs = 38.0f;
            v.erLevel = 0.9f;
            v.tankInputFromEr = 0.6f;
            v.wetTrim = 0.2f;
            break;

        case Flavour::fizzy:
            setLengths ({ 34.3f, 38.1f, 41.9f, 45.7f, 50.3f, 54.1f, 58.9f, 63.7f, 68.3f, 73.9f, 79.1f, 84.7f, 90.1f, 96.7f, 103.1f, 111.3f });
            v.fdn.maxModDepthMs = 2.8f;
            v.fdn.modRateHz = 0.25f;
            v.minSizeScale = 0.45f;
            v.maxSizeScale = 1.6f;
            v.erFirstMs = 10.0f;
            v.erLastMs = 60.0f;
            v.erLevel = 0.15f;
            v.tankInputFromEr = 0.2f;
            v.shimmer = 0.5f;
            v.wetTrim = 0.32f;
            v.rt60Scale = 0.8f;
            break;

        case Flavour::stale:
            setLengths ({ 23.3f, 26.9f, 29.1f, 32.3f, 35.9f, 38.7f, 41.3f, 44.9f, 48.1f, 51.7f, 55.3f, 59.9f, 63.1f, 67.7f, 72.1f, 78.3f });
            v.fdn.maxModDepthMs = 0.9f;
            v.fdn.modRateHz = 0.4f;
            v.fdn.wowDepthMs = 1.3f;
            v.fdn.wowRateHz = 0.45f;
            v.fdn.saturationDrive = 0.6f;
            v.fdn.highCrossoverHz = 3500.0f;
            v.minSizeScale = 0.4f;
            v.maxSizeScale = 1.5f;
            v.erFirstMs = 6.0f;
            v.erLastMs = 45.0f;
            v.erLevel = 0.3f;
            v.tankInputFromEr = 0.3f;
            v.loFi = true;
            v.wetTrim = 0.44f;
            v.rt60Scale = 1.08f;
            break;
    }
    return v;
}

// Size 0..1 -> delay length scale, exponential so the knob feels even.
inline float sizeScaleFor (const FlavourVoicing& v, float size01) noexcept
{
    return v.minSizeScale * std::pow (v.maxSizeScale / v.minSizeScale, std::clamp (size01, 0.0f, 1.0f));
}
} // namespace sv::dsp
