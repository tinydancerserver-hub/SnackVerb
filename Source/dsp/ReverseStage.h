#pragma once

#include "ReverseEngine.h"
#include "SwellEnvelope.h"

#include <vector>

namespace snackverb::dsp
{
enum class ReverseMode { off = 0, swell = 1, trueReverse = 2 };

struct ReverseSettings
{
    ReverseMode mode = ReverseMode::off;
    bool tempoSync = true;
    int division = 1; // 0 = 1/8, 1 = 1/4, 2 = 1/2, 3 = 1 bar
    float windowMs = 500.0f;
    double bpm = 120.0;
    bool hostPlaying = false;
};

// Sits between the reverb tail and the width stage.
//  - Swell: zero latency; the window sets the swell rise time.
//  - True Reverse: latency equals the window. The latency only changes when the
//    user changes a reverse setting, or when the tempo changes while the host is
//    stopped, so Ableton's delay compensation stays stable during playback.
// Configuration changes that move the latency (or the grain grid) are staged as
// "pending"; the engine fades out, calls commitPending(), and fades back in.
class ReverseStage
{
public:
    static constexpr double kMinWindowMs = 20.0;
    static constexpr double kMaxWindowMs = 4000.0; // 1 bar at 60 BPM

    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        fs = sampleRate;
        maxWindowSamples = msToWindow (kMaxWindowMs);
        reverseEngine.prepare (fs, maxWindowSamples);
        swell.prepare (fs);

        const auto drySize = nextPowerOfTwo (static_cast<std::size_t> (maxWindowSamples + 2));
        dryMask = drySize - 1;
        for (auto& d : dryHistory)
            d.assign (drySize, 0.0f);

        pending.window = computeWindow (settings);
        commitPending();
        reset();
    }

    void reset()
    {
        reverseEngine.reset();
        swell.reset();
        for (auto& d : dryHistory)
            std::fill (d.begin(), d.end(), 0.0f);
        dryWritePos = 0;
    }

    void setSettings (const ReverseSettings& s) noexcept
    {
        const bool userChange = s.mode != settings.mode || s.tempoSync != settings.tempoSync
                                || s.division != settings.division || ! exactlyEqual (s.windowMs, settings.windowMs);
        settings = s;
        pending.mode = s.mode;

        // Hold the window (and therefore the latency) while the transport runs,
        // unless the user explicitly changed a reverse control.
        const bool freeze = s.tempoSync && s.hostPlaying && ! userChange && active.mode == s.mode;
        if (! freeze)
            pending.window = computeWindow (s);

        swell.setRiseSamples (pending.window);
    }

    const ReverseSettings& getSettings() const noexcept { return settings; }

    // Window length in samples the current settings ask for.
    int getWindowSamples() const noexcept { return pending.window; }
    int getActiveWindowSamples() const noexcept { return active.window; }

    bool hasPendingChange() const noexcept
    {
        if (pending.mode != active.mode)
            return true;
        return active.mode == ReverseMode::trueReverse && pending.window != active.window;
    }

    void commitPending() noexcept
    {
        active = pending;
        reverseEngine.setWindow (active.window);
        swell.reset();
    }

    // Latency the host must compensate; fixed for a committed configuration.
    int getLatencySamples() const noexcept { return active.mode == ReverseMode::trueReverse ? active.window : 0; }

    bool isActive() const noexcept { return active.mode != ReverseMode::off; }
    ReverseMode getActiveMode() const noexcept { return active.mode; }

    // Processes the wet signal in place. `dryL/dryR` is the undelayed input, used
    // for onset detection in Swell mode.
    void process (float* wetL, float* wetR, const float* dryL, const float* dryR, int n) noexcept
    {
        switch (active.mode)
        {
            case ReverseMode::off: reverseEngine.record (wetL, wetR, n); break;
            case ReverseMode::swell:
                reverseEngine.record (wetL, wetR, n);
                swell.process (wetL, wetR, dryL, dryR, n);
                break;
            case ReverseMode::trueReverse: reverseEngine.process (wetL, wetR, n); break;
        }
    }

    // Delays the dry signal in place by the reported latency so dry and wet stay aligned.
    void delayDry (float* l, float* r, int n) noexcept
    {
        auto* hl = dryHistory[0].data();
        auto* hr = dryHistory[1].data();
        const auto delay = static_cast<std::size_t> (getLatencySamples());
        for (int i = 0; i < n; ++i)
        {
            hl[dryWritePos] = l[i];
            hr[dryWritePos] = r[i];
            const auto rp = (dryWritePos - delay) & dryMask;
            l[i] = hl[rp];
            r[i] = hr[rp];
            dryWritePos = (dryWritePos + 1) & dryMask;
        }
    }

private:
    struct Config
    {
        ReverseMode mode = ReverseMode::off;
        int window = 2;
    };

    int msToWindow (double ms) const noexcept
    {
        const auto samples = static_cast<int> (std::lround (std::clamp (ms, kMinWindowMs, kMaxWindowMs) * 0.001 * fs));
        return std::max (2, samples & ~1);
    }

    int computeWindow (const ReverseSettings& s) const noexcept
    {
        double ms = s.windowMs;
        if (s.tempoSync && s.bpm > 0.0)
        {
            static constexpr double beats[] { 0.5, 1.0, 2.0, 4.0 };
            ms = 60000.0 / s.bpm * beats[std::clamp (s.division, 0, 3)];
        }
        return msToWindow (ms);
    }

    double fs = 48000.0;
    ReverseSettings settings;
    Config active, pending;
    int maxWindowSamples = 2;

    ReverseEngine reverseEngine;
    SwellEnvelope swell;

    std::vector<float> dryHistory[2];
    std::size_t dryMask = 0, dryWritePos = 0;
};
} // namespace snackverb::dsp
