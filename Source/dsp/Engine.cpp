#include "Engine.h"

namespace sv::dsp
{
namespace
{
constexpr float silenceThreshold = 1.0e-5f; // -100 dBFS
constexpr int filterUpdateInterval = 32;    // samples between cutoff updates
} // namespace

void Engine::prepare (float newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    maxBlock = std::max (1, maxBlockSize);
    wetL.assign (size_t (maxBlock), 0.0f);
    wetR.assign (size_t (maxBlock), 0.0f);

    core.prepare (sampleRate, maxBlock);

    const float updateRate = sampleRate / float (filterUpdateInterval);
    lowCutSmoother.reset (updateRate, 0.03f);
    highCutSmoother.reset (updateRate, 0.03f);
    for (auto& c : cuts)
    {
        c.log2Hz.reset (updateRate, 0.03f);
        c.gainDb.reset (updateRate, 0.03f);
        c.log2Q.reset (updateRate, 0.03f);
    }

    dryGain.reset (sampleRate, 0.03f);
    wetGain.reset (sampleRate, 0.03f);
    widthSmoother.reset (sampleRate, 0.03f);
    outGain.reset (sampleRate, 0.03f);

    swell.prepare (sampleRate);
    ducker.prepare (sampleRate);
    pulse.prepare (sampleRate);

    setSettings (settings);
    reset();
}

void Engine::reset() noexcept
{
    core.reset();
    for (auto& f : lowCut)
        f.clear();
    for (auto& f : highCut)
        f.clear();
    for (auto& c : cuts)
        for (auto& f : c.filter)
            f.clear();
    swell.clear();
    ducker.clear();
    pulse.clear();
    toneDip = appliedToneDip = 0.0f;

    const float m = std::clamp (settings.mix, 0.0f, 1.0f);
    dryGain.snap (std::cos (m * 0.5f * pi));
    wetGain.snap (std::sin (m * 0.5f * pi));
    widthSmoother.snap (settings.width);
    outGain.snap (dbToGain (settings.outputDb));
    lowCutSmoother.snap (std::log2 (settings.lowCutHz));
    highCutSmoother.snap (std::log2 (settings.highCutHz));
    setCutTargets();
    for (auto& c : cuts)
    {
        c.log2Hz.snap (c.log2Hz.getTarget());
        c.gainDb.snap (c.gainDb.getTarget());
        c.log2Q.snap (c.log2Q.getTarget());
    }
    updateFilters (true);
    silentSamples = 0;
    idle = false;
}

void Engine::setSettings (const EngineSettings& s) noexcept
{
    settings = s;
    core.setSettings (s.core);

    const float m = std::clamp (s.mix, 0.0f, 1.0f);
    dryGain.setTarget (std::cos (m * 0.5f * pi));
    wetGain.setTarget (std::sin (m * 0.5f * pi));
    widthSmoother.setTarget (std::clamp (s.width, 0.0f, 2.0f));
    outGain.setTarget (dbToGain (s.outputDb));
    lowCutSmoother.setTarget (std::log2 (std::clamp (s.lowCutHz, 10.0f, 20000.0f)));
    highCutSmoother.setTarget (std::log2 (std::clamp (s.highCutHz, 200.0f, 22000.0f)));
    setCutTargets();
    swell.setTime (s.shapeSeconds);
    pulse.setSettings (s.pulse);

    // Any change that should be heard leaves idle mode straight away.
    if (s.core.freeze)
        idle = false;
}

void Engine::setCutTargets() noexcept
{
    for (size_t i = 0; i < cuts.size(); ++i)
    {
        const auto& t = settings.cuts[i];
        auto& c = cuts[i];
        c.log2Hz.setTarget (std::log2 (std::clamp (t.hz, 20.0f, 20000.0f)));
        c.gainDb.setTarget (t.on ? std::clamp (t.depthDb, -40.0f, 0.0f) : 0.0f);
        c.log2Q.setTarget (std::log2 (std::clamp (t.q, 0.5f, 16.0f)));
        if (t.on)
            c.active = true;
    }
}

void Engine::updateFilters (bool snap) noexcept
{
    for (auto& c : cuts)
    {
        if (! c.active)
            continue;
        if (! snap && c.log2Hz.settled() && c.gainDb.settled() && c.log2Q.settled())
        {
            // Fully faded out: stop running it.
            if (exactlyEqual (c.gainDb.get(), 0.0f))
            {
                c.active = false;
                for (auto& f : c.filter)
                    f.clear();
            }
            continue;
        }
        const float hz = std::exp2 (snap ? c.log2Hz.get() : c.log2Hz.next());
        const float db = snap ? c.gainDb.get() : c.gainDb.next();
        const float q = std::exp2 (snap ? c.log2Q.get() : c.log2Q.next());
        for (auto& f : c.filter)
            f.set (hz, q, db, sampleRate);
    }

    const bool toneMoved = ! exactlyEqual (toneDip, appliedToneDip);
    if (! snap && lowCutSmoother.settled() && highCutSmoother.settled() && ! toneMoved)
        return;
    appliedToneDip = toneDip;
    const float lo = snap ? lowCutSmoother.get() : lowCutSmoother.next();
    const float hi = (snap ? highCutSmoother.get() : highCutSmoother.next()) - pulseToneOctaves * toneDip;
    const float loHz = std::exp2 (lo), hiHz = std::max (40.0f, std::exp2 (hi));
    for (auto& f : lowCut)
        f.set (loHz, 0.7071f, sampleRate);
    for (auto& f : highCut)
        f.set (hiHz, 0.7071f, sampleRate);
}

float Engine::tailSeconds() const noexcept
{
    if (settings.core.freeze)
        return 1.0e6f;
    const auto& c = settings.core;
    const float longest = c.rt60 * std::max ({ 1.0f, c.bassMultiplier, c.trebleMultiplier });
    // -60 dB below the input plus 40 dB more headroom down to -100 dBFS.
    return c.preDelaySeconds + longest * (100.0f / 60.0f) + 0.2f;
}

void Engine::process (float* left, float* right, int numSamples, const float* externalWetL, const float* externalWetR) noexcept
{
    // Larger blocks than prepared for are processed in chunks.
    if (numSamples > maxBlock)
    {
        for (int start = 0; start < numSamples; start += maxBlock)
        {
            const int n = std::min (maxBlock, numSamples - start);
            process (left + start, right + start, n,
                     externalWetL ? externalWetL + start : nullptr, externalWetR ? externalWetR + start : nullptr);
        }
        return;
    }

    // Idle detection: once the input has been silent for longer than the
    // tail, the reverb output is below -100 dBFS and the core can be skipped.
    float inPeak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
        inPeak = std::max ({ inPeak, std::abs (left[i]), std::abs (right[i]) });

    if (inPeak > silenceThreshold || settings.core.freeze || externalWetL != nullptr)
    {
        silentSamples = 0;
        idle = false;
    }
    else
    {
        silentSamples += numSamples;
        if (! idle && float (silentSamples) > tailSeconds() * sampleRate)
            idle = true;
    }

    if (externalWetL != nullptr)
    {
        std::copy (externalWetL, externalWetL + numSamples, wetL.data());
        std::copy (externalWetR, externalWetR + numSamples, wetR.data());
    }
    else if (idle)
    {
        std::fill (wetL.begin(), wetL.begin() + numSamples, 0.0f);
        std::fill (wetR.begin(), wetR.begin() + numSamples, 0.0f);
    }
    else
    {
        core.process (left, right, wetL.data(), wetR.data(), numSamples);
    }

    const bool useSwell = settings.shape == ShapeMode::swell;
    const float duckAmount = settings.duck;
    const bool pulseLevel = settings.pulse.target != PulseTarget::tone;
    const bool pulseTone = settings.pulse.target != PulseTarget::level;

    for (int i = 0; i < numSamples; ++i)
    {
        if (++filterCounter >= filterUpdateInterval)
        {
            filterCounter = 0;
            updateFilters (false);
        }

        float l = wetL[size_t (i)], r = wetR[size_t (i)];
        l = highCut[0].lowpass (lowCut[0].highpass (l));
        r = highCut[1].lowpass (lowCut[1].highpass (r));
        for (auto& c : cuts)
            if (c.active)
            {
                l = c.filter[0].process (l);
                r = c.filter[1].process (r);
            }

        const float w = widthSmoother.next();
        const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * w;
        l = mid + side;
        r = mid - side;

        const float dryMono = 0.5f * (left[i] + right[i]);
        float g = ducker.process (dryMono, duckAmount);
        if (useSwell)
            g *= swell.process (dryMono);
        const float d = pulse.next();
        if (pulseLevel)
            g *= 1.0f - d;
        toneDip = pulseTone ? d : 0.0f;

        l *= g;
        r *= g;
        wetL[size_t (i)] = l;
        wetR[size_t (i)] = r;

        const float dg = dryGain.next(), wg = wetGain.next(), og = outGain.next();
        left[i] = (left[i] * dg + l * wg) * og;
        right[i] = (right[i] * dg + r * wg) * og;
    }
}
} // namespace sv::dsp
