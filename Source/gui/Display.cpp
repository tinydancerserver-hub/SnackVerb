#include "Display.h"

#include "dsp/Dynamics.h"

namespace sv::gui
{
namespace
{
constexpr float floorDb = -60.0f;
constexpr int fastHz = 30, slowHz = 10;
constexpr juce::uint32 quietMs = 2000;

juce::String str (std::string_view s) { return juce::String (s.data(), s.size()); }

juce::String formatSeconds (float s)
{
    if (s < 1.0f)
        return juce::String (juce::roundToInt (s * 1000.0f)) + " ms";
    return juce::String (s, s < 10.0f ? 2 : 1) + " s";
}
} // namespace

Display::Display (SnackVerbProcessor& p) : processor (p), reader (p.getState())
{
    setOpaque (true);
    spectrumDb.fill (-100.0f);
    lastView = currentView();
    lastActivityMs = juce::Time::getMillisecondCounter();
    updateTimer();
}

Display::~Display() { stopTimer(); }

Display::View Display::currentView() const
{
    View v;
    v.snapshot = reader.read (processor.getHostBpm());
    v.reverseWindow = processor.getReverseWindowSamples();
    v.reverseReady = processor.isReverseReady();
    return v;
}

void Display::visibilityChanged() { updateTimer(); }
void Display::parentHierarchyChanged() { updateTimer(); }

void Display::updateTimer()
{
    if (! isShowing())
    {
        stopTimer();
        return;
    }
    const bool quiet = processor.getAnalyser().idle.load() && juce::Time::getMillisecondCounter() - lastActivityMs > quietMs;
    const int hz = quiet ? slowHz : fastHz;
    if (! isTimerRunning() || getTimerInterval() != 1000 / hz)
        startTimerHz (hz);
}

void Display::timerCallback()
{
    const auto view = currentView();
    auto& analyser = processor.getAnalyser();
    const bool changed = ! (view == lastView);
    if (changed || ! analyser.idle.load())
        lastActivityMs = juce::Time::getMillisecondCounter();
    lastView = view;

    updateSpectrum();
    const float peakDb = juce::Decibels::gainToDecibels (analyser.wetPeak.load(), -90.0f);
    meterDb = peakDb > meterDb ? peakDb : juce::jmax (peakDb, meterDb - 1.5f); // ~45 dB/s fall at 30 Hz

    updateTimer();
    repaint();
}

void Display::updateSpectrum()
{
    auto& analyser = processor.getAnalyser();
    int got = 0;
    while ((got = analyser.pull (pullBuffer.data(), int (pullBuffer.size()))) > 0)
        for (int i = 0; i < got; ++i)
        {
            ring[size_t (ringPos)] = pullBuffer[size_t (i)];
            ringPos = (ringPos + 1) & (fftSize - 1);
        }

    for (int i = 0; i < fftSize; ++i)
        fftData[size_t (i)] = ring[size_t ((ringPos + i) & (fftSize - 1))];
    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable (fftData.data(), size_t (fftSize));
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    const double rate = juce::jmax (8000.0, processor.getCurrentSampleRate());
    const float norm = 4.0f / float (fftSize); // Hann coherent gain, one-sided
    for (int b = 0; b < numBins; ++b)
    {
        // Log-spaced bins from 25 Hz to 20 kHz; take the peak FFT bin in each.
        const double f0 = 25.0 * std::pow (800.0, double (b) / numBins);
        const double f1 = 25.0 * std::pow (800.0, double (b + 1) / numBins);
        const int k0 = juce::jlimit (1, fftSize / 2 - 1, int (f0 * fftSize / rate));
        const int k1 = juce::jlimit (k0, fftSize / 2 - 1, int (f1 * fftSize / rate));
        float mag = 0.0f;
        for (int k = k0; k <= k1; ++k)
            mag = juce::jmax (mag, fftData[size_t (k)]);
        const float db = juce::Decibels::gainToDecibels (mag * norm, -100.0f);
        auto& s = spectrumDb[size_t (b)];
        s = db > s ? s + 0.6f * (db - s) : s + 0.2f * (db - s);
    }
}

void Display::resized()
{
    auto r = getLocalBounds().toFloat().reduced (10.0f, 8.0f);
    meterArea = r.removeFromRight (10.0f);
    r.removeFromRight (8.0f);
    headerArea = r.removeFromTop (22.0f);
    spectrumArea = r.removeFromBottom (44.0f);
    r.removeFromBottom (18.0f); // time axis labels
    plotArea = r.withTrimmedLeft (30.0f);
}

void Display::paint (juce::Graphics& g)
{
    // Glass.
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (colours::ink);
    g.setGradientFill (juce::ColourGradient (colours::navyDeep, bounds.getX(), bounds.getY(), colours::ink, bounds.getX(), bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, 10.0f);

    const auto view = lastView;
    const auto& e = view.snapshot.engine;
    const bool reverse = e.shape == dsp::ShapeMode::reverse;
    const float windowSec = reverse && view.reverseWindow > 0 ? float (view.reverseWindow / juce::jmax (1.0, processor.getCurrentSampleRate()))
                                                              : view.snapshot.shapeSeconds;
    float span = reverse ? windowSec * 1.12f : e.core.preDelaySeconds + e.core.rt60 * 1.15f;
    if (e.shape == dsp::ShapeMode::swell)
        span = juce::jmax (span, view.snapshot.shapeSeconds * 1.3f);
    span = juce::jlimit (0.25f, 40.0f, span);

    drawGrid (g, plotArea, span, reverse);
    drawCurves (g, plotArea, view, span);
    drawSpectrum (g, spectrumArea);
    drawMeter (g, meterArea);
    drawHeader (g, headerArea, view);

    // Bezel.
    g.setColour (colours::royal.withAlpha (0.7f));
    g.drawRoundedRectangle (bounds.reduced (1.0f), 10.0f, 2.0f);
    g.setColour (colours::white.withAlpha (0.05f));
    g.fillRoundedRectangle (bounds.reduced (3.0f).withHeight (bounds.getHeight() * 0.35f), 8.0f);
}

void Display::drawGrid (juce::Graphics& g, juce::Rectangle<float> plot, float span, bool reverse) const
{
    g.setFont (Fonts::body (12.0f));
    for (int db = 0; db >= -60; db -= 20)
    {
        const float y = juce::jmap (float (db), 0.0f, floorDb, plot.getY(), plot.getBottom());
        g.setColour (colours::royal.withAlpha (db == 0 ? 0.0f : 0.25f));
        g.drawHorizontalLine (int (y), plot.getX(), plot.getRight());
        g.setColour (colours::muted.withAlpha (0.8f));
        g.drawText (juce::String (db), juce::Rectangle<float> (plot.getX() - 32.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::centredRight);
    }

    // Time gridlines at a 1-2-5 step that gives 4-8 divisions.
    float step = 0.01f;
    for (float m : { 0.01f, 0.02f, 0.05f, 0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f })
        if (span / m <= 8.0f)
        {
            step = m;
            break;
        }

    const float t0 = reverse ? -span / 1.12f : 0.0f;
    const float t1 = t0 + span;
    for (float t = std::ceil (t0 / step) * step; t <= t1 + 1.0e-4f; t += step)
    {
        const float x = juce::jmap (t, t0, t1, plot.getX(), plot.getRight());
        g.setColour (colours::royal.withAlpha (std::abs (t) < 1.0e-4f ? 0.6f : 0.2f));
        g.drawVerticalLine (int (x), plot.getY(), plot.getBottom());
        g.setColour (colours::muted.withAlpha (0.8f));
        const auto label = std::abs (t) < 1.0e-4f ? juce::String ("0") : formatSeconds (std::abs (t));
        g.drawText ((t < -1.0e-4f ? "-" : "") + label, juce::Rectangle<float> (x - 30.0f, plot.getBottom() + 2.0f, 60.0f, 14.0f),
                    juce::Justification::centred);
    }
}

void Display::drawCurves (juce::Graphics& g, juce::Rectangle<float> plot, const View& view, float span) const
{
    const auto& e = view.snapshot.engine;
    const auto& c = e.core;
    const bool reverse = e.shape == dsp::ShapeMode::reverse;
    const bool swell = e.shape == dsp::ShapeMode::swell;
    const float reverseSpan = span / 1.12f;
    const float t0 = reverse ? -reverseSpan : 0.0f, t1 = t0 + span;
    const float pre = c.preDelaySeconds;

    // Level (dB) of each band of the wet signal at time t after a hit.
    auto forwardDb = [&] (float t, float rt) -> float {
        if (c.freeze)
            return t < pre ? floorDb - 10.0f : -6.0f;
        if (t < pre)
            return floorDb - 10.0f;
        return -60.0f * (t - pre) / juce::jmax (0.05f, rt);
    };
    auto levelDb = [&] (float t, float rt) -> float {
        if (reverse)
        {
            if (t > 0.0f)
                return floorDb - 10.0f;
            const float back = -t; // time before the hit = time into the forward IR
            float db = forwardDb (back, rt);
            const float fadeStart = reverseSpan * 0.85f;
            if (back > fadeStart) // the reversed IR fades in over its first 15 %
                db += juce::Decibels::gainToDecibels (0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (reverseSpan - back) / (reverseSpan - fadeStart)), -100.0f);
            return db;
        }
        float db = forwardDb (t, rt);
        if (swell && t < view.snapshot.shapeSeconds)
            db += dsp::Swell::floorDb * (1.0f - t / view.snapshot.shapeSeconds);
        return db;
    };

    struct Band
    {
        float rt;
        juce::Colour colour;
    };
    const Band bands[] = { { c.rt60 * c.bassMultiplier, colours::bass }, { c.rt60 * c.trebleMultiplier, colours::treble }, { c.rt60, colours::mid } };

    const int points = juce::jmax (64, int (plot.getWidth()));
    auto makePath = [&] (float rt, bool closed) {
        juce::Path p;
        bool started = false;
        for (int i = 0; i <= points; ++i)
        {
            const float t = juce::jmap (float (i), 0.0f, float (points), t0, t1);
            const float db = juce::jlimit (floorDb, 0.0f, levelDb (t, rt));
            const float x = juce::jmap (t, t0, t1, plot.getX(), plot.getRight());
            const float y = juce::jmap (db, 0.0f, floorDb, plot.getY(), plot.getBottom());
            if (! started)
            {
                if (closed)
                    p.startNewSubPath (x, plot.getBottom());
                else
                    p.startNewSubPath (x, y);
                started = true;
            }
            p.lineTo (x, y);
        }
        if (closed)
        {
            p.lineTo (plot.getRight(), plot.getBottom());
            p.closeSubPath();
        }
        return p;
    };

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt().expanded (0, 2));

    // Fill under the mid band.
    g.setGradientFill (juce::ColourGradient (colours::red.withAlpha (0.45f), plot.getX(), plot.getY(), colours::royal.withAlpha (0.05f),
                                             plot.getX(), plot.getBottom(), false));
    g.fillPath (makePath (c.rt60, true));

    for (const auto& b : bands)
    {
        const auto path = makePath (b.rt, false);
        g.setColour (b.colour.withAlpha (0.25f));
        g.strokePath (path, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (b.colour);
        g.strokePath (path, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Reverse: the dry hit lands at 0, on the grid, after the swell.
    if (reverse)
    {
        const float x = juce::jmap (0.0f, t0, t1, plot.getX(), plot.getRight());
        g.setColour (colours::white);
        g.drawLine (x, plot.getY(), x, plot.getBottom(), 2.0f);
        g.setFont (Fonts::bold (12.0f));
        g.drawText ("HIT", juce::Rectangle<float> (x + 4.0f, plot.getY() + 2.0f, 40.0f, 14.0f), juce::Justification::centredLeft);
    }
    g.restoreState();

    // Legend.
    g.setFont (Fonts::bold (12.5f));
    auto legend = juce::Rectangle<float> (plot.getRight() - 300.0f, plot.getY() + 4.0f, 296.0f, 16.0f);
    const juce::String names[] = { "BASS", "TREBLE", "MID" };
    for (int i = 2; i >= 0; --i)
    {
        const auto& b = bands[i];
        const auto text = names[i] + " " + (c.freeze ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e")) : formatSeconds (b.rt));
        auto slot = legend.removeFromRight (98.0f);
        g.setColour (b.colour);
        g.fillEllipse (slot.removeFromLeft (10.0f).withSizeKeepingCentre (7.0f, 7.0f));
        g.drawText (text, slot.withTrimmedLeft (3.0f), juce::Justification::centredLeft);
    }
}

void Display::drawSpectrum (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour (colours::navyDeep.withAlpha (0.8f));
    g.fillRoundedRectangle (area, 5.0f);

    juce::Path p;
    p.startNewSubPath (area.getX(), area.getBottom());
    for (int b = 0; b < numBins; ++b)
    {
        const float x = juce::jmap (float (b) + 0.5f, 0.0f, float (numBins), area.getX(), area.getRight());
        const float db = juce::jlimit (-90.0f, 0.0f, spectrumDb[size_t (b)]);
        p.lineTo (x, juce::jmap (db, 0.0f, -90.0f, area.getY() + 2.0f, area.getBottom()));
    }
    p.lineTo (area.getRight(), area.getBottom());
    p.closeSubPath();
    g.setGradientFill (juce::ColourGradient (colours::red.withAlpha (0.85f), area.getX(), area.getY(), colours::royal.withAlpha (0.3f),
                                             area.getX(), area.getBottom(), false));
    g.fillPath (p);

    g.setColour (colours::muted.withAlpha (0.7f));
    g.setFont (Fonts::body (11.0f));
    for (auto [hz, text] : { std::pair { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } })
    {
        const float x = juce::jmap (std::log (hz / 25.0f) / std::log (800.0f), area.getX(), area.getRight());
        g.drawText (text, juce::Rectangle<float> (x - 15.0f, area.getY() + 1.0f, 30.0f, 12.0f), juce::Justification::centred);
    }
    g.setFont (Fonts::bold (11.0f));
    g.drawText ("WET SPECTRUM", area.reduced (6.0f, 2.0f), juce::Justification::topLeft);
}

void Display::drawMeter (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour (colours::navyDeep);
    g.fillRoundedRectangle (area, 3.0f);
    const float level = juce::jlimit (0.0f, 1.0f, (meterDb + 60.0f) / 60.0f);
    auto fill = area.withTop (area.getBottom() - area.getHeight() * level);
    g.setGradientFill (juce::ColourGradient (colours::redHi, area.getX(), area.getY(), colours::royalHi, area.getX(), area.getBottom(), false));
    g.fillRoundedRectangle (fill, 3.0f);
}

void Display::drawHeader (juce::Graphics& g, juce::Rectangle<float> area, const View& view) const
{
    const auto& e = view.snapshot.engine;
    const auto& info = dsp::flavourInfo[size_t (e.core.flavour)];

    g.setColour (colours::white);
    g.setFont (Fonts::title (18.0f));
    const auto name = str (info.name).toUpperCase();
    g.drawText (name, area, juce::Justification::centredLeft);
    const float nameW = juce::GlyphArrangement::getStringWidth (Fonts::title (18.0f), name) + 10.0f;
    g.setColour (colours::muted);
    g.setFont (Fonts::body (14.0f));
    g.drawText (str (info.description), area.withTrimmedLeft (nameW).withTrimmedRight (150.0f), juce::Justification::centredLeft, true);

    juce::String status;
    if (e.core.freeze && e.shape != dsp::ShapeMode::reverse)
        status = "FROZEN";
    else if (e.shape == dsp::ShapeMode::reverse)
        status = view.reverseReady ? "REVERSE" : "REVERSE: BAKING...";
    else if (e.shape == dsp::ShapeMode::swell)
        status = "SWELL";
    if (status.isNotEmpty())
    {
        g.setColour (colours::redHi);
        g.setFont (Fonts::bold (13.0f));
        g.drawText (status, area, juce::Justification::centredRight);
    }
}
} // namespace sv::gui
