#include "SnackVerbEngine.h"

namespace snackverb::dsp
{
namespace
{
constexpr float kEarlyLevel = 0.6f;

float blockPeak (const float* l, const float* r, int n) noexcept
{
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
        peak = std::max (peak, std::max (std::abs (l[i]), std::abs (r[i])));
    return peak;
}
} // namespace

void SnackVerbEngine::prepare (double sampleRate, int maxBlockSize)
{
    fs = sampleRate;
    maxBlock = std::max (1, maxBlockSize);

    for (auto* v : { &wetL, &wetR, &erL, &erR, &lateL, &lateR })
        v->assign (static_cast<std::size_t> (maxBlock), 0.0f);

    preDelay.prepare (fs, kMaxPreDelayMs);
    early.prepare (fs);
    fdn.prepare (fs);
    reverse.prepare (fs, maxBlock);

    for (auto& f : lowCut)
        f.setType (Svf::Type::highPass);
    for (auto& f : highCut)
        f.setType (Svf::Type::lowPass);
    lowCutSmoother.prepare (fs, 0.03f);
    highCutSmoother.prepare (fs, 0.03f);

    const auto rampSamples = static_cast<int> (0.02 * fs);
    for (auto* r : { &dryGain, &wetGain, &widthRamp })
        r->setRampLength (rampSamples);
    transitionGain.setRampLength (static_cast<int> (kTransitionSeconds * fs));

    activeQuality = params.quality;
    applyQuality (activeQuality);
    setParameters (params);
    reverse.commitPending();
    reset();
}

void SnackVerbEngine::reset()
{
    preDelay.reset();
    preDelay.snapToTarget();
    early.reset();
    fdn.reset();
    reverse.reset();
    for (auto& f : lowCut)
        f.reset();
    for (auto& f : highCut)
        f.reset();
    lowCutSmoother.reset (lowCutSmoother.getTarget());
    highCutSmoother.reset (highCutSmoother.getTarget());
    updateFilters (0);
    dryGain.reset (dryGain.getTarget());
    wetGain.reset (wetGain.getTarget());
    widthRamp.reset (widthRamp.getTarget());
    if (reverse.hasPendingChange())
        reverse.commitPending();
    transitionGain.reset (1.0f);
    fadingOut = false;
    idle = false;
    silentSamples = 0;
    wetSilentSamples = 0;
}

void SnackVerbEngine::applyQuality (Quality q)
{
    const bool high = q == Quality::high;
    fdn.setNumLines (high ? 8 : 4);
    early.setNumTaps (high ? EarlyReflections::kMaxTaps : 4);
}

void SnackVerbEngine::setParameters (const EngineParameters& p) noexcept
{
    params = p;

    if (p.quality != activeQuality)
    {
        activeQuality = p.quality;
        applyQuality (activeQuality);
    }

    preDelay.setDelayMs (p.preDelayMs);
    lowCutSmoother.setTarget (p.lowCutHz);
    highCutSmoother.setTarget (p.highCutHz);

    const auto scale = FdnReverb::sizeToScale (p.size);
    early.setSizeScale (std::clamp (scale, 0.3f, EarlyReflections::kMaxSizeScale));
    fdn.setParameters (p.size, p.decaySeconds, p.damping);
    fdn.setModulation (p.modulation, p.quality == Quality::high);
    reverse.setSettings (p.reverse);

    // Equal-power crossfade.
    const auto m = std::clamp (p.mix, 0.0f, 1.0f);
    dryGain.setTarget (std::cos (m * 0.5f * std::numbers::pi_v<float>));
    wetGain.setTarget (std::sin (m * 0.5f * std::numbers::pi_v<float>));
    widthRamp.setTarget (std::clamp (p.width, 0.0f, 1.5f));
}

double SnackVerbEngine::getTailLengthSeconds() const noexcept
{
    // RT60 is the time to -60 dB; the idle threshold is -90 dB. True Reverse can
    // hold audio for up to two windows.
    const auto reverseSeconds = reverse.getActiveMode() == ReverseMode::trueReverse
                                    ? 2.0 * reverse.getActiveWindowSamples() / fs
                                    : 0.0;
    return 1.5 * params.decaySeconds + params.preDelayMs * 0.001 + 0.15 + reverseSeconds;
}

void SnackVerbEngine::updateFilters (int n) noexcept
{
    const bool lowMoving = lowCutSmoother.advance (n);
    const bool highMoving = highCutSmoother.advance (n);
    if (lowMoving || n == 0)
        for (auto& f : lowCut)
            f.setCutoff (lowCutSmoother.get(), fs);
    if (highMoving || n == 0)
        for (auto& f : highCut)
            f.setCutoff (highCutSmoother.get(), fs);
}

void SnackVerbEngine::process (float* left, float* right, int numSamples) noexcept
{
    wetPeak = 0.0f;
    for (int offset = 0; offset < numSamples;)
    {
        const auto n = std::min (maxBlock, numSamples - offset);
        processChunk (left + offset, right + offset, n);
        offset += n;
    }
}

void SnackVerbEngine::processChunk (float* left, float* right, int n) noexcept
{
    const auto inputPeak = blockPeak (left, right, n);
    if (inputPeak > kSilenceThreshold)
    {
        silentSamples = 0;
        idle = false;
    }
    else
    {
        silentSamples += static_cast<std::size_t> (n);
    }

    if (reverse.hasPendingChange() && ! fadingOut)
    {
        if (idle)
        {
            reverse.commitPending();
        }
        else
        {
            fadingOut = true;
            transitionGain.setTarget (0.0f);
        }
    }

    if (idle)
    {
        reverse.delayDry (left, right, n);
        for (int i = 0; i < n; ++i)
        {
            const auto d = dryGain.next();
            wetGain.next();
            widthRamp.next();
            left[i] *= d;
            right[i] *= d;
        }
        return;
    }

    auto* wl = wetL.data();
    auto* wr = wetR.data();
    std::copy (left, left + n, wl);
    std::copy (right, right + n, wr);

    preDelay.process (wl, wr, n);

    updateFilters (n);
    lowCut[0].processBlock (wl, n);
    lowCut[1].processBlock (wr, n);
    highCut[0].processBlock (wl, n);
    highCut[1].processBlock (wr, n);

    early.process (wl, wr, erL.data(), erR.data(), n);
    fdn.process (erL.data(), erR.data(), lateL.data(), lateR.data(), n);

    for (int i = 0; i < n; ++i)
    {
        wl[i] = kEarlyLevel * erL[static_cast<std::size_t> (i)] + lateL[static_cast<std::size_t> (i)];
        wr[i] = kEarlyLevel * erR[static_cast<std::size_t> (i)] + lateR[static_cast<std::size_t> (i)];
    }

    if (blockPeak (wl, wr, n) < kSilenceThreshold)
        wetSilentSamples += static_cast<std::size_t> (n);
    else
        wetSilentSamples = 0;

    reverse.process (wl, wr, left, right, n);
    reverse.delayDry (left, right, n);

    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto w = widthRamp.next();
        const auto mid = 0.5f * (wl[i] + wr[i]);
        const auto side = 0.5f * (wl[i] - wr[i]) * w;
        const auto d = dryGain.next();
        const auto g = wetGain.next();
        const auto t = transitionGain.next();
        peak = std::max (peak, t * g * std::max (std::abs (mid + side), std::abs (mid - side)));
        left[i] = t * (d * left[i] + g * (mid + side));
        right[i] = t * (d * right[i] + g * (mid - side));
    }
    wetPeak = std::max (wetPeak, peak);

    if (fadingOut && ! transitionGain.isRamping())
    {
        reverse.commitPending();
        fadingOut = false;
        transitionGain.setTarget (1.0f);
    }

    // Input has been silent long enough to have cleared the pre-delay, early
    // reflections and dry latency line, and the tail has been below -90 dBFS for
    // as long as the reverse stage can still be replaying it.
    const auto latency = static_cast<std::size_t> (reverse.getLatencySamples());
    const auto flushSamples = static_cast<std::size_t> (preDelay.getDelaySamples()) + early.getMaxTapSamples() + latency;
    const auto wetHold = static_cast<std::size_t> (n) + 2 * latency;
    if (silentSamples > flushSamples && wetSilentSamples >= wetHold && ! fadingOut)
        idle = true;
}
} // namespace snackverb::dsp
