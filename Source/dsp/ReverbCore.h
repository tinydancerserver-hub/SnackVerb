#pragma once

// The wet-only reverb: pre-delay, then the selected flavour's tank. Switching
// flavour lets the old tank ring out (fading over a second, with no new
// input) while the new one fades in, so a switch never cuts a tail or clicks.
//
// The same class renders impulse responses for Reverse mode, so the reversed
// sound is always the selected flavour's own reverb.

#include "Blocks.h"
#include "Flavours.h"
#include "Plate.h"

#include <array>
#include <memory>

namespace sv::dsp
{
struct CoreSettings
{
    Flavour flavour = Flavour::chewy;
    float size = 0.5f;          // 0..1
    float rt60 = 2.5f;          // seconds
    float bassMultiplier = 1.0f;
    float trebleMultiplier = 0.6f;
    float modulation = 0.3f;    // 0..1
    float diffusion = 0.75f;    // 0..1
    float preDelaySeconds = 0.01f;
    bool freeze = false;

    bool operator== (const CoreSettings&) const = default;
};

class Tank
{
public:
    void prepare (Flavour f, float sampleRate);
    void reset() noexcept;
    void setSettings (const CoreSettings& s) noexcept;
    void beginBlock() noexcept;
    void process (float inL, float inR, float& outL, float& outR) noexcept;

private:
    Flavour flavour = Flavour::chewy;
    FlavourVoicing voicing;
    float sampleRate = 48000.0f;
    float sizeScale = 1.0f, diffusion = 0.75f, shimmerGain = 0.0f;

    EarlyReflections er;
    InputDiffuser diffuser;
    Fdn fdn;
    Plate plate;
    OctaveShifter shifter;
    Svf shimmerHp, shimmerLp;
    float shimmerFeed = 0.0f;
    LoFi loFi;
};

class ReverbCore
{
public:
    static constexpr float maxPreDelaySeconds = 2.0f; // covers synced values at slow tempos

    void prepare (float sampleRate, int maxBlockSize);
    void reset() noexcept;
    void setSettings (const CoreSettings& s) noexcept;

    // Wet only. Input and output may not alias.
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept;

    const CoreSettings& getSettings() const noexcept { return settings; }
    float getSampleRate() const noexcept { return sampleRate; }

private:
    float sampleRate = 48000.0f;
    CoreSettings settings;
    bool firstSettings = true;

    DelayLine preDelayL, preDelayR;
    LinearSmoother preDelaySmoother;

    std::array<std::unique_ptr<Tank>, numFlavours> tanks;
    std::array<float, numFlavours> tankGain {};
    std::array<bool, numFlavours> tankActive {};
    float fadeOutStep = 0.0f, fadeInStep = 0.0f;
};
} // namespace sv::dsp
