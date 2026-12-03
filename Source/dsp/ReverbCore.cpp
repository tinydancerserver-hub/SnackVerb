#include "ReverbCore.h"

namespace sv::dsp
{
//==============================================================================
void Tank::prepare (Flavour f, float newSampleRate)
{
    flavour = f;
    sampleRate = newSampleRate;
    voicing = voicingFor (f);

    if (voicing.isPlate)
    {
        plate.prepare (sampleRate, voicing.maxSizeScale);
    }
    else
    {
        float maxLen = 0.0f;
        for (float ms : voicing.fdn.baseLengthsMs)
            maxLen = std::max (maxLen, ms);
        fdn.prepare (sampleRate, voicing.maxSizeScale, maxLen);
        fdn.setVoicing (voicing.fdn);
        er.prepare (sampleRate, voicing.erLastMs * voicing.maxSizeScale + 2.0f);
        er.setPattern (voicing.erFirstMs, voicing.erLastMs, 0xC0FFEEu + std::uint32_t (f));
        diffuser.prepare (sampleRate);
    }

    if (voicing.shimmer > 0.0f)
    {
        shifter.prepare (sampleRate);
        shimmerHp.set (350.0f, 0.7071f, sampleRate);
        shimmerLp.set (7500.0f, 0.7071f, sampleRate);
    }

    if (voicing.loFi)
        loFi.prepare (sampleRate);

    reset();
}

void Tank::reset() noexcept
{
    if (voicing.isPlate)
    {
        plate.reset();
    }
    else
    {
        fdn.reset();
        er.clear();
        diffuser.clear();
    }
    shifter.clear();
    shimmerHp.clear();
    shimmerLp.clear();
    shimmerFeed = 0.0f;
    loFi.clear();
}

void Tank::setSettings (const CoreSettings& s) noexcept
{
    sizeScale = sizeScaleFor (voicing, s.size);
    diffusion = s.diffusion;
    shimmerGain = s.freeze ? 0.0f : voicing.shimmer;

    if (voicing.isPlate)
    {
        Plate::Controls c;
        c.sizeScale = sizeScale;
        c.rt60 = s.rt60 * voicing.rt60Scale;
        c.bassMultiplier = s.bassMultiplier;
        c.trebleMultiplier = s.trebleMultiplier;
        c.modulation = s.modulation;
        c.diffusion = s.diffusion;
        c.freeze = s.freeze;
        plate.setControls (c);
    }
    else
    {
        Fdn::Controls c;
        c.sizeScale = sizeScale;
        c.rt60 = s.rt60 * voicing.rt60Scale;
        c.bassMultiplier = s.bassMultiplier;
        c.trebleMultiplier = s.trebleMultiplier;
        c.modulation = s.modulation;
        c.freeze = s.freeze;
        fdn.setControls (c);
    }
}

void Tank::beginBlock() noexcept
{
    if (voicing.isPlate)
        plate.beginBlock();
    else
        fdn.beginBlock();
}

void Tank::process (float inL, float inR, float& outL, float& outR) noexcept
{
    if (voicing.isPlate)
    {
        plate.process (inL, inR, outL, outR);
        outL *= voicing.wetTrim;
        outR *= voicing.wetTrim;
        return;
    }

    float erL, erR;
    er.process (inL, inR, sizeScale, erL, erR);

    float tL = inL + voicing.tankInputFromEr * erL;
    float tR = inR + voicing.tankInputFromEr * erR;
    diffuser.process (tL, tR, diffusion);

    tL += shimmerFeed;
    tR += shimmerFeed;

    float l, r;
    fdn.process (tL, tR, l, r);

    if (voicing.shimmer > 0.0f)
    {
        // Octave up, band-limited, soft-limited so the loop can never run away.
        const float up = shifter.process (0.5f * (l + r));
        shimmerFeed = softClip (shimmerLp.lowpass (shimmerHp.highpass (up)) * shimmerGain);
    }

    l += voicing.erLevel * erL;
    r += voicing.erLevel * erR;

    if (voicing.loFi)
        loFi.process (l, r);

    outL = l * voicing.wetTrim;
    outR = r * voicing.wetTrim;
}

//==============================================================================
void ReverbCore::prepare (float newSampleRate, int)
{
    sampleRate = newSampleRate;
    const int maxPre = int (maxPreDelaySeconds * sampleRate) + 4;
    preDelayL.prepare (maxPre);
    preDelayR.prepare (maxPre);
    preDelaySmoother.reset (sampleRate, 0.08f);

    for (int i = 0; i < numFlavours; ++i)
    {
        if (tanks[size_t (i)] == nullptr)
            tanks[size_t (i)] = std::make_unique<Tank>();
        tanks[size_t (i)]->prepare (Flavour (i), sampleRate);
    }

    fadeOutStep = 1.0f / (1.0f * sampleRate); // old flavour rings out over 1 s
    fadeInStep = 1.0f / (0.02f * sampleRate);
    firstSettings = true;
    setSettings (settings);
    reset();
}

void ReverbCore::reset() noexcept
{
    preDelayL.clear();
    preDelayR.clear();
    preDelaySmoother.snap (settings.preDelaySeconds * sampleRate);
    for (int i = 0; i < numFlavours; ++i)
    {
        if (tanks[size_t (i)])
            tanks[size_t (i)]->reset();
        const bool current = i == int (settings.flavour);
        tankGain[size_t (i)] = current ? 1.0f : 0.0f;
        tankActive[size_t (i)] = current;
    }
}

void ReverbCore::setSettings (const CoreSettings& s) noexcept
{
    const bool flavourChanged = s.flavour != settings.flavour;
    settings = s;
    preDelaySmoother.setTarget (std::clamp (s.preDelaySeconds, 0.0f, maxPreDelaySeconds) * sampleRate);

    const auto cur = size_t (s.flavour);
    if (firstSettings)
    {
        firstSettings = false;
        tankGain.fill (0.0f);
        tankActive.fill (false);
        tankGain[cur] = 1.0f;
        tankActive[cur] = true;
        preDelaySmoother.snap (std::clamp (s.preDelaySeconds, 0.0f, maxPreDelaySeconds) * sampleRate);
    }
    else if (flavourChanged && ! tankActive[cur] && tanks[cur])
    {
        tanks[cur]->reset();
        tankActive[cur] = true;
        tankGain[cur] = 0.0f;
    }

    for (auto& t : tanks)
        if (t)
            t->setSettings (s);
}

void ReverbCore::process (const float* inL, const float* inR, float* outL, float* outR, int numSamples) noexcept
{
    const auto cur = size_t (settings.flavour);

    for (int i = 0; i < numSamples; ++i)
        outL[i] = outR[i] = 0.0f;

    for (size_t t = 0; t < tanks.size(); ++t)
    {
        if (! tankActive[t])
            continue;

        auto& tank = *tanks[t];
        tank.beginBlock();
        const bool isCurrent = t == cur;
        float gain = tankGain[t];

        // Pre-delay state is shared; only the current tank consumes it, so
        // read it inline for the current tank and feed silence to the others.
        for (int i = 0; i < numSamples; ++i)
        {
            float pl = 0.0f, pr = 0.0f;
            if (isCurrent)
            {
                preDelayL.push (inL[i]);
                preDelayR.push (inR[i]);
                const float d = preDelaySmoother.next();
                if (preDelaySmoother.isSmoothing())
                {
                    pl = preDelayL.readLinear (d);
                    pr = preDelayR.readLinear (d);
                }
                else
                {
                    const int di = int (d + 0.5f);
                    pl = preDelayL.read (di);
                    pr = preDelayR.read (di);
                }
                gain = std::min (1.0f, gain + fadeInStep);
            }
            else
            {
                gain = std::max (0.0f, gain - fadeOutStep);
            }

            float l, r;
            tank.process (pl, pr, l, r);
            outL[i] += l * gain;
            outR[i] += r * gain;
        }

        tankGain[t] = gain;
        if (! isCurrent && gain <= 0.0f)
            tankActive[t] = false;
    }
}
} // namespace sv::dsp
