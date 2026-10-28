#include "ScopeDisplay.h"

#include "Parameters.h"
#include "PluginProcessor.h"

namespace snackverb::gui
{
namespace
{
constexpr float kSpans[] { 0.5f, 1.0f, 2.0f, 3.0f, 5.0f, 8.0f, 12.0f, 20.0f, 30.0f };
constexpr float padL = 16.0f, padR = 16.0f, top = 30.0f;

// Linear amplitude to a 60 dB display range.
float toDisp (float x) { return x <= 1.0e-6f ? 0.0f : std::max (0.0f, 1.0f + 20.0f * std::log10 (x) / 60.0f); }
float smoothStep (float x) { return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x); }

juce::String formatSeconds (float v)
{
    return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, v < 10.0f ? 2 : 1) + " s";
}

juce::String formatMs (float v)
{
    return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms";
}
} // namespace

ScopeDisplay::ScopeDisplay (SnackVerbProcessor& p) : processor (p), state (p.getValueTreeState())
{
    setOpaque (true);
    for (int i = 0; i < N; ++i)
    {
        noise[i] = rng.nextFloat() * 2.0f - 1.0f;
        noiseR[i] = rng.nextFloat() * 2.0f - 1.0f;
    }
    for (auto& s : erSeeds)
    {
        s[0] = rng.nextFloat();
        s[1] = rng.nextFloat();
    }
    const auto snap = readParameters();
    for (int m = 0; m < 3; ++m)
        modeWeight[m] = m == snap.mode ? 1.0f : 0.0f;
    setInterceptsMouseClicks (false, false);
}

ScopeDisplay::~ScopeDisplay() { stopTimer(); }

void ScopeDisplay::updateTimer()
{
    if (isShowing())
    {
        if (! isTimerRunning())
        {
            lastTime = juce::Time::getMillisecondCounterHiRes();
            quietSeconds = 0.0f;
            startTimer (1000 / kFrameRateHz);
        }
    }
    else
    {
        stopTimer();
    }
}

void ScopeDisplay::timerCallback()
{
    // Hosts can hide the editor without a visibility callback (minimised window).
    if (! isShowing())
    {
        stopTimer();
        return;
    }
    const auto now = juce::Time::getMillisecondCounterHiRes();
    advance (static_cast<float> ((now - lastTime) * 0.001));
    lastTime = now;
    repaint();

    const auto rate = quietSeconds > 2.0f ? kIdleFrameRateHz : kFrameRateHz;
    if (getTimerInterval() != 1000 / rate)
        startTimer (1000 / rate);
}

ScopeDisplay::Snapshot ScopeDisplay::readParameters() const
{
    auto get = [this] (const char* id) { return state.getRawParameterValue (id)->load (std::memory_order_relaxed); };
    Snapshot s {};
    s.mix = get (params::mix);
    s.preDelayMs = get (params::preDelay);
    s.size = get (params::size);
    s.decay = get (params::decay);
    s.damping = get (params::damping);
    s.highCut = get (params::highCut);
    s.width = get (params::width);
    s.modulation = get (params::modulation);
    s.mode = juce::jlimit (0, 2, juce::roundToInt (get (params::reverseMode)));
    const bool sync = get (params::reverseSync) >= 0.5f;
    if (sync)
    {
        static constexpr double beats[] { 0.5, 1.0, 2.0, 4.0 };
        s.windowSeconds = 60.0 / processor.getHostBpm() * beats[juce::jlimit (0, 3, juce::roundToInt (get (params::reverseDivision)))];
    }
    else
    {
        s.windowSeconds = get (params::reverseWindowMs) * 0.001;
    }
    s.windowSeconds = juce::jlimit (0.02, 4.0, s.windowSeconds);
    return s;
}

void ScopeDisplay::advance (float dt)
{
    dt = juce::jlimit (0.0f, 0.05f, dt);
    const auto s = readParameters();
    const auto morph = 1.0f - std::exp (-dt / 0.12f);
    for (int m = 0; m < 3; ++m)
        modeWeight[m] += ((s.mode == m ? 1.0f : 0.0f) - modeWeight[m]) * morph;

    const auto winS = static_cast<float> (s.windowSeconds);
    const auto needed = s.mode == 2 ? std::max (winS * 1.15f, 0.5f) : s.preDelayMs / 1000.0f + s.decay * 1.05f;
    auto target = kSpans[std::size (kSpans) - 1];
    for (auto x : kSpans)
        if (x >= needed)
        {
            target = x;
            break;
        }
    span += (target - span) * morph;

    const auto jitter = 0.08f + s.modulation / 100.0f * 0.35f;
    for (int i = 0; i < N; ++i)
    {
        noise[i] += ((rng.nextFloat() * 2.0f - 1.0f) - noise[i]) * jitter;
        noiseR[i] += ((rng.nextFloat() * 2.0f - 1.0f) - noiseR[i]) * jitter;
    }
    sweep = std::fmod (sweep + dt / juce::jlimit (1.2f, 3.5f, span), 1.0f);

    // Real wet output level from the audio thread, on the same 60 dB scale.
    const auto wet = toDisp (processor.consumeWetPeak());
    meter = std::max (wet, meter - dt * 1.8f);

    const bool active = meter > 0.001f || s.differsFrom (lastSnapshot) || std::abs (span - target) > 0.01f
                        || std::abs (modeWeight[s.mode] - 1.0f) > 0.001f;
    quietSeconds = active ? 0.0f : quietSeconds + dt;
    lastSnapshot = s;
}

void ScopeDisplay::resized() { layerScale = 0.0f; }

void ScopeDisplay::renderLayers()
{
    const auto scale = juce::jmax (1.0f, Component::getApproximateScaleFactorForComponent (this));
    if (std::abs (scale - layerScale) < 0.01f && background.isValid())
        return;
    layerScale = scale;

    const auto W = static_cast<float> (getWidth()), H = static_cast<float> (getHeight());
    const auto bottom = H - 26.0f;
    const auto pw = juce::jmax (1, juce::roundToInt (W * scale)), ph = juce::jmax (1, juce::roundToInt (H * scale));

    background = juce::Image (juce::Image::RGB, pw, ph, false);
    {
        juce::Graphics g (background);
        g.addTransform (juce::AffineTransform::scale (scale));
        juce::ColourGradient bg (colours::lcdTop, W * 0.5f, H * 0.5f, colours::lcdBottom, W * 0.5f + W * 0.65f, H * 0.5f, true);
        g.setGradientFill (bg);
        g.fillRect (0.0f, 0.0f, W, H);
        const juce::Colour grid (0x1a6ea0ff), gridMajor (0x336ea0ff);
        for (int i = 0; i <= 10; ++i)
        {
            const auto x = padL + (W - padL - padR) * static_cast<float> (i) / 10.0f;
            g.setColour (i % 5 == 0 ? gridMajor : grid);
            g.fillRect (x, top, 1.0f, bottom - top);
        }
        for (int i = 0; i <= 6; ++i)
        {
            const auto y = top + (bottom - top) * static_cast<float> (i) / 6.0f;
            g.setColour (i == 3 ? gridMajor : grid);
            g.fillRect (padL, y, W - padL - padR, 1.0f);
        }
        g.setColour (juce::Colour (0x1f6ea0ff));
        g.fillRect (W - 10.0f, top, 4.0f, bottom - top);
    }

    overlay = juce::Image (juce::Image::ARGB, pw, ph, true);
    {
        juce::Graphics g (overlay);
        g.addTransform (juce::AffineTransform::scale (scale));
        g.setColour (juce::Colours::black.withAlpha (0.12f));
        for (float y = 0.0f; y < H; y += 3.0f)
            g.fillRect (0.0f, y, W, 1.0f);
        juce::ColourGradient glass (juce::Colours::white.withAlpha (0.07f), 0.0f, 0.0f, juce::Colours::transparentWhite, W * 0.4f * 0.45f,
                                    H * 0.45f, false);
        g.setGradientFill (glass);
        g.fillRect (0.0f, 0.0f, W, H);

        // Rounded glass corners, painted in the bezel border colour so the
        // display can stay opaque instead of clipping to a path every frame.
        juce::Path corners;
        corners.addRectangle (0.0f, 0.0f, W, H);
        corners.addRoundedRectangle (0.0f, 0.0f, W, H, 6.0f);
        corners.setUsingNonZeroWinding (false);
        g.setColour (colours::navyDeep);
        g.fillPath (corners);
    }
}

void ScopeDisplay::paint (juce::Graphics& g)
{
    renderLayers();
    const auto W = static_cast<float> (getWidth()), H = static_cast<float> (getHeight());
    // Layers are rendered at device resolution, so this is a 1:1 blit.
    const auto layerTransform = juce::AffineTransform::scale (1.0f / layerScale);
    g.drawImageTransformed (background, layerTransform);

    const auto s = readParameters();
    const auto& fonts = Fonts::get();
    const auto bottom = H - 26.0f;
    const auto mid = (top + bottom) * 0.5f;
    const auto amp = (bottom - top) * 0.5f - 4.0f;
    const auto xA = padL + 18.0f, xB = W - padR - 18.0f;
    const auto pps = (xB - xA) / span;
    const auto flip = modeWeight[2];
    const auto wOff = modeWeight[0], wSwell = modeWeight[1], wTrue = modeWeight[2];
    const auto winS = static_cast<float> (s.windowSeconds);
    const auto pd = s.preDelayMs / 1000.0f;

    auto tailEnv = [&] (float t, float hfBoost) {
        if (t < pd)
            return 0.0f;
        const auto tt = t - pd;
        const auto k = 6.91f / s.decay;
        const auto build = 1.0f - std::exp (-tt / (0.004f + s.size / 100.0f * 0.05f));
        return build * std::exp (-k * (1.0f + hfBoost) * tt);
    };
    auto xOf = [&] (float t) {
        const auto fwd = xA + t * pps;
        const auto back = xB - t * pps;
        return fwd + (back - fwd) * flip;
    };

    float env[N], hf[N], xs[N], swellRaw[N];
    const auto hfBoost = s.damping / 100.0f * 2.5f + (1.0f - std::log (s.highCut / 1000.0f) / std::log (20.0f)) * 1.5f;
    float swellPeak = 1.0e-6f;
    for (int i = 0; i < N; ++i)
    {
        const auto t = static_cast<float> (i) / (N - 1) * span;
        swellRaw[i] = toDisp (tailEnv (t, 0.0f)) * smoothStep ((t - pd) / std::max (0.05f, winS));
        swellPeak = std::max (swellPeak, swellRaw[i]);
    }
    for (int i = 0; i < N; ++i)
    {
        const auto t = static_cast<float> (i) / (N - 1) * span;
        const auto off = tailEnv (t, 0.0f);
        const auto revShape = smoothStep ((winS - t) / (winS * 0.35f));
        const auto sw = swellRaw[i] / swellPeak;
        env[i] = wOff * toDisp (off) + wSwell * sw + wTrue * off * revShape;
        const auto hfLin = tailEnv (t, hfBoost);
        hf[i] = wOff * toDisp (hfLin) + wTrue * hfLin * revShape + wSwell * sw * toDisp (std::exp (-hfBoost * 6.91f * t / s.decay));
        xs[i] = xOf (t);
    }

    const auto sweepX = padL + (W - padL - padR) * sweep;
    const auto widthAmt = s.width / 100.0f;
    const auto mixAmt = 0.35f + s.mix / 100.0f * 0.65f;

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (juce::Rectangle<float> (padL, top - 2.0f, W - padL - padR, bottom - top + 4.0f).toNearestInt());

        juce::Path body;
        body.startNewSubPath (xs[0], mid - env[0] * amp * mixAmt);
        for (int i = 1; i < N; ++i)
            body.lineTo (xs[i], mid - env[i] * amp * mixAmt);
        for (int i = N - 1; i >= 0; --i)
            body.lineTo (xs[i], mid + env[i] * amp * mixAmt);
        body.closeSubPath();
        juce::ColourGradient fill (colours::glow.withAlpha (0.05f), 0.0f, top, colours::glow.withAlpha (0.05f), 0.0f, bottom, false);
        fill.addColour (0.5, colours::glow.withAlpha (0.28f));
        g.setGradientFill (fill);
        g.fillPath (body);

        const auto er = juce::roundToInt (6.0f + s.size / 100.0f * 18.0f);
        const auto erLen = 0.015f + s.size / 100.0f * 0.07f;
        g.setColour (colours::white.withAlpha (0.55f));
        for (int i = 0; i < er; ++i)
        {
            const auto a = erSeeds[i][0], b = erSeeds[i][1];
            const auto t = pd + a * erLen;
            if (wTrue > 0.5f && t > winS)
                continue;
            const auto h = (0.35f + b * 0.5f) * (1.0f - a * 0.6f) * amp * mixAmt * (1.0f - wSwell * 0.85f);
            g.fillRect (xOf (t) - 0.6f, mid - h, 1.2f, 2.0f * h);
        }

        auto wave = [&] (const float* n, float alpha) {
            juce::Path p;
            p.startNewSubPath (xs[0], mid + n[0] * env[0] * amp * mixAmt * 0.92f);
            for (int i = 1; i < N; ++i)
                p.lineTo (xs[i], mid + n[i] * env[i] * amp * mixAmt * 0.92f);
            g.setColour (colours::glow.withAlpha (alpha * 0.35f));
            g.strokePath (p, juce::PathStrokeType (5.0f));
            g.setColour (colours::white.withAlpha (alpha));
            g.strokePath (p, juce::PathStrokeType (1.3f));
        };
        wave (noiseR, 0.25f + 0.4f * widthAmt);
        wave (noise, 0.95f);

        auto envLine = [&] (const float* arr, float sign) {
            juce::Path p;
            p.startNewSubPath (xs[0], mid - sign * arr[0] * amp * mixAmt);
            for (int i = 1; i < N; ++i)
                p.lineTo (xs[i], mid - sign * arr[i] * amp * mixAmt);
            return p;
        };
        for (auto sign : { 1.0f, -1.0f })
        {
            const auto p = envLine (env, sign);
            g.setColour (colours::glow.withAlpha (0.45f));
            g.strokePath (p, juce::PathStrokeType (6.0f));
            g.setColour (colours::readout);
            g.strokePath (p, juce::PathStrokeType (1.6f));
        }
        {
            juce::Path dashed;
            const float dashes[] { 3.0f, 3.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, envLine (hf, 1.0f), dashes, 2);
            g.setColour (juce::Colour (0x8c8cbeff));
            g.fillPath (dashed);
        }

        const auto hitX = xOf (0.0f);
        juce::ColourGradient hitGlow (colours::red.withAlpha (0.0f), hitX - 8.0f, 0.0f, colours::red.withAlpha (0.0f), hitX + 8.0f, 0.0f, false);
        hitGlow.addColour (0.5, colours::red.withAlpha (0.45f));
        g.setGradientFill (hitGlow);
        g.fillRect (hitX - 8.0f, top, 16.0f, bottom - top);
        g.setColour (colours::red);
        g.fillRect (hitX - 1.25f, mid - amp, 2.5f, 2.0f * amp);

        if (wTrue > 0.02f)
        {
            const auto x0 = xOf (winS);
            const auto red = juce::Colour (0xcce1262d).withMultipliedAlpha (wTrue);
            juce::Path marker, dashed;
            marker.startNewSubPath (x0, top + 4.0f);
            marker.lineTo (x0, bottom - 4.0f);
            const float dashes[] { 4.0f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, marker, dashes, 2);
            g.setColour (red);
            g.fillPath (dashed);
            g.fillRect (std::min (x0, hitX), bottom - 10.5f, std::abs (hitX - x0), 1.0f);
            g.setColour (juce::Colour (0xffff8a8e).withMultipliedAlpha (wTrue));
            g.setFont (fonts.body (10.0f));
            g.drawText ("WINDOW " + juce::String (juce::roundToInt (winS * 1000.0f)) + " ms",
                        juce::Rectangle<float> (std::min (x0, hitX), bottom - 28.0f, std::abs (hitX - x0), 14.0f), juce::Justification::centred,
                        false);
        }

        juce::ColourGradient beam (colours::readout.withAlpha (0.0f), sweepX - 40.0f, 0.0f, colours::readout.withAlpha (0.16f), sweepX, 0.0f, false);
        g.setGradientFill (beam);
        g.fillRect (sweepX - 40.0f, top, 40.0f, bottom - top);
        g.setColour (colours::white.withAlpha (0.7f));
        g.fillRect (sweepX - 0.5f, top, 1.0f, bottom - top);
    }

    // Wet output meter on the right edge.
    const auto mH = bottom - top;
    juce::ColourGradient meterFill (colours::glow, 0.0f, bottom, colours::red, 0.0f, top, false);
    meterFill.addColour (0.75, colours::white);
    g.setGradientFill (meterFill);
    g.fillRect (W - 10.0f, bottom - mH * meter, 4.0f, mH * meter);

    g.setColour (colours::lcdText);
    g.setFont (fonts.body (11.0f));
    static const char* modeNames[] { "TAIL", "SWELL", "TRUE REVERSE" };
    g.fillEllipse (padL + 1.0f, 12.0f, 5.0f, 5.0f);
    g.drawText (modeNames[s.mode], juce::Rectangle<float> (padL + 10.0f, 6.0f, 200.0f, 18.0f), juce::Justification::centredLeft, false);
    g.drawText ("RT60 " + formatSeconds (s.decay) + "   PRE " + formatMs (s.preDelayMs) + "   WET " + juce::String (juce::roundToInt (s.mix)) + "%",
                juce::Rectangle<float> (W - padR - 300.0f, 6.0f, 300.0f, 18.0f), juce::Justification::centredRight, false);

    g.setFont (fonts.body (9.0f, false));
    g.setColour (colours::lcdText.withAlpha (0.7f));
    for (int i = 0; i <= 4; ++i)
    {
        const auto t = span * static_cast<float> (i) / 4.0f;
        auto label = t < 1.0f ? juce::String (juce::roundToInt (t * 1000.0f)) + "ms" : juce::String (t, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + "s";
        if (flip > 0.5f && t > 0.0f)
            label = "-" + label;
        g.drawText (label, juce::Rectangle<float> (xOf (t) - 30.0f, H - 19.0f, 60.0f, 12.0f), juce::Justification::centred, false);
    }

    g.drawImageTransformed (overlay, layerTransform);
}
} // namespace snackverb::gui
