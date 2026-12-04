#include "Display.h"

#include "dsp/Dynamics.h"

namespace sv::gui
{
namespace
{
namespace id = params::id;

constexpr float floorDb = -60.0f;
constexpr float eqTopDb = 6.0f, eqBottomDb = -42.0f;
constexpr float eqLowHz = 20.0f, eqHighHz = 20000.0f;
constexpr int fastHz = 30, slowHz = 10;
constexpr juce::uint32 quietMs = 2000;
constexpr float pointRadius = 10.0f, lineReach = 6.0f;

juce::String str (std::string_view s) { return juce::String (s.data(), s.size()); }

juce::String formatSeconds (float s)
{
    if (s < 1.0f)
        return juce::String (juce::roundToInt (s * 1000.0f)) + " ms";
    return juce::String (s, s < 10.0f ? 2 : 1) + " s";
}

juce::String formatHz (float hz)
{
    if (hz >= 1000.0f)
        return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz";
    return juce::String (juce::roundToInt (hz)) + " Hz";
}

// The note value nearest to `seconds`, comparing ratios (so 1/16 and 1/8 are
// as far apart as 1/2 and 1 bar).
template <size_t N>
int nearestNote (const std::array<params::NoteValue, N>& notes, double seconds, double quarterSeconds)
{
    int best = 0;
    double bestDistance = 1.0e9;
    for (size_t i = 0; i < N; ++i)
    {
        const double d = std::abs (std::log (juce::jmax (1.0e-3, seconds) / (notes[i].quarters * quarterSeconds)));
        if (d < bestDistance)
        {
            bestDistance = d;
            best = int (i);
        }
    }
    return best;
}

// Magnitudes (dB) of the filters on the wet signal, for the EQ view: the
// analog prototypes of what the engine runs, which match it closely below
// ~15 kHz.
float bellDb (float f, const dsp::ToneCut& c)
{
    if (! c.on)
        return 0.0f;
    const float a = std::pow (10.0f, c.depthDb / 40.0f), x = f / c.hz, re = 1.0f - x * x;
    const float num = re * re + juce::square (x * a * a / c.q), den = re * re + juce::square (x / c.q);
    return 10.0f * std::log10 (num / den);
}

float responseDb (float f, const dsp::EngineSettings& e)
{
    float db = -10.0f * std::log10 (1.0f + std::pow (e.lowCutHz / f, 4.0f)) - 10.0f * std::log10 (1.0f + std::pow (f / e.highCutHz, 4.0f));
    for (const auto& c : e.cuts)
        db += bellDb (f, c);
    return db;
}

// Roughly how Bass and Treble tilt the tail: a band's share of the tail's
// energy grows with its decay time, so relative to the mids it sits about
// 10 log10(multiplier) dB higher or lower, across the tank's crossovers.
float tiltDb (float f, const dsp::CoreSettings& c)
{
    const auto v = dsp::voicingFor (c.flavour).fdn;
    const float lo = 1.0f / (1.0f + juce::square (f / v.lowCrossoverHz));
    const float hi = juce::square (f / v.highCrossoverHz) / (1.0f + juce::square (f / v.highCrossoverHz));
    return 10.0f * (lo * std::log10 (juce::jmax (0.01f, c.bassMultiplier)) + hi * std::log10 (juce::jmax (0.01f, c.trebleMultiplier)));
}
} // namespace

Display::Display (SnackVerbProcessor& p)
    : processor (p), reader (p.getState()),
      pulseOn (p.getState(), id::pulseOn, "ON", "Switch Pulse on: the reverb dips in time with the music"),
      pulseSync (p.getState(), id::pulseSync, "SYNC", "Sync Pulse to the song: rate as a note length, dips on the grid"),
      pulseRate (p.getState(), id::pulseRate, "How often the reverb dips, as a note length"),
      pulseFeel (p.getState(), id::pulseFeel, "Straight, dotted or triplet note lengths"),
      pulseShape (p.getState(), id::pulseShape, "Sine and Triangle swing smoothly, Pump dips on the beat and recovers slowly, Square gates, Ramp sinks into the beat"),
      pulseTarget (p.getState(), id::pulseTarget, "Level makes the reverb quieter at each dip, Tone makes it darker, Both does both"),
      pulseHzAttachment (p.getState(), id::pulseHz, pulseHz)
{
    setOpaque (true);
    spectrumDb.fill (-100.0f);
    lastView = currentView();
    lastActivityMs = juce::Time::getMillisecondCounter();

    for (auto* b : { &decayButton, &eqButton, &pulseButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (1);
        addAndMakeVisible (b);
    }
    decayButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    eqButton.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    pulseButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    pulseButton.setTooltip ("Pulse: the reverb dips in time with the music. Drag the red point for depth and offset");
    decayButton.setTooltip ("Decay curves: drag the pre-delay, decay and time handles");
    eqButton.setTooltip ("Spectrum and tone cuts: drag the numbered points to cut, double-click to switch one on or off");
    decayButton.setToggleState (true, juce::dontSendNotification);
    decayButton.onClick = [this] { setMode (Mode::decay); };
    eqButton.onClick = [this] { setMode (Mode::eq); };
    pulseButton.onClick = [this] { setMode (Mode::pulse); };

    pulseHz.setTooltip ("Pulse rate in Hz (Sync off)");
    pulseHz.setTextBoxIsEditable (false);
    pulseHz.setColour (juce::Slider::trackColourId, colours::royal);
    pulseHz.setColour (juce::Slider::backgroundColourId, colours::navyDeep);
    pulseHz.setColour (juce::Slider::textBoxTextColourId, colours::white);
    pulseHz.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    for (juce::Component* c : { (juce::Component*) &pulseOn, (juce::Component*) &pulseSync, (juce::Component*) &pulseRate,
                                (juce::Component*) &pulseFeel, (juce::Component*) &pulseShape, (juce::Component*) &pulseTarget,
                                (juce::Component*) &pulseHz })
        addChildComponent (c);

    updateTimer();
}

Display::~Display()
{
    endDrag();
    stopTimer();
}

void Display::setMode (Mode newMode)
{
    endDrag();
    mode = newMode;
    hover = Target::none;
    decayButton.setToggleState (mode == Mode::decay, juce::dontSendNotification);
    eqButton.setToggleState (mode == Mode::eq, juce::dontSendNotification);
    pulseButton.setToggleState (mode == Mode::pulse, juce::dontSendNotification);
    updatePulseControls();
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}

void Display::updatePulseControls()
{
    const bool show = mode == Mode::pulse, sync = plain (id::pulseSync) >= 0.5f;
    for (juce::Component* c : { (juce::Component*) &pulseOn, (juce::Component*) &pulseSync, (juce::Component*) &pulseShape,
                                (juce::Component*) &pulseTarget })
        c->setVisible (show);
    pulseRate.setVisible (show && sync);
    pulseFeel.setVisible (show && sync);
    pulseHz.setVisible (show && ! sync);
}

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
    const bool pulsing = mode == Mode::pulse && plain (id::pulseOn) >= 0.5f;
    const bool quiet = ! pulsing && processor.getAnalyser().idle.load() && juce::Time::getMillisecondCounter() - lastActivityMs > quietMs;
    const int hz = quiet ? slowHz : fastHz;
    if (! isTimerRunning() || getTimerInterval() != 1000 / hz)
        startTimerHz (hz);
}

void Display::timerCallback()
{
    const auto view = currentView();
    auto& analyser = processor.getAnalyser();
    const bool changed = ! (view == lastView);
    if (changed || ! analyser.idle.load() || dragging != Target::none)
        lastActivityMs = juce::Time::getMillisecondCounter();
    lastView = view;

    updateSpectrum();
    updatePulseControls();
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
    r.removeFromTop (6.0f);
    r.removeFromBottom (16.0f); // axis labels
    plotArea = r.withTrimmedLeft (30.0f);

    // PULSE: a row of controls under the plot.
    auto pr = r;
    pr.setBottom (r.getBottom() + 16.0f);
    pulseControls = pr.removeFromBottom (24.0f);
    pr.removeFromBottom (4.0f + 16.0f); // gap, beat labels
    pulseArea = pr.withTrimmedLeft (30.0f);
    {
        auto row = pulseControls.toNearestInt();
        const int gap = 5;
        pulseOn.setBounds (row.removeFromLeft (40));
        row.removeFromLeft (gap);
        pulseSync.setBounds (row.removeFromLeft (48));
        row.removeFromLeft (gap * 2);
        auto rate = row.removeFromLeft (170);
        pulseHz.setBounds (rate);
        pulseRate.setBounds (rate.removeFromLeft (80));
        rate.removeFromLeft (gap);
        pulseFeel.setBounds (rate);
        row.removeFromLeft (gap * 2);
        pulseShape.setBounds (row.removeFromLeft (100));
        row.removeFromLeft (gap);
        pulseTarget.setBounds (row.removeFromLeft (84));
    }

    auto buttons = headerArea.toNearestInt().removeFromRight (158).withSizeKeepingCentre (158, 20);
    pulseButton.setBounds (buttons.removeFromRight (56));
    eqButton.setBounds (buttons.removeFromRight (44));
    decayButton.setBounds (buttons);
}

//==============================================================================
// Coordinates.

Display::Axis Display::axisFor (const View& view) const
{
    const auto& e = view.snapshot.engine;
    Axis a;
    a.reverse = e.shape == dsp::ShapeMode::reverse;
    a.window = view.snapshot.shapeSeconds;
    if (a.reverse)
    {
        // Room left of the window, so its handle can be dragged out.
        a.t0 = -a.window * 1.15f;
        a.t1 = a.window * 0.1f;
        return a;
    }
    float span = e.core.preDelaySeconds + e.core.rt60 * 1.15f;
    if (e.shape == dsp::ShapeMode::swell)
        span = juce::jmax (span, view.snapshot.shapeSeconds * 1.3f);
    a.t0 = 0.0f;
    a.t1 = juce::jlimit (0.25f, 40.0f, span);
    return a;
}

float Display::timeToX (const Axis& a, float t) const { return juce::jmap (t, a.t0, a.t1, plotArea.getX(), plotArea.getRight()); }
float Display::xToTime (const Axis& a, float x) const { return juce::jmap (x, plotArea.getX(), plotArea.getRight(), a.t0, a.t1); }

float Display::hzToX (float hz) const
{
    return juce::jmap (std::log (hz / eqLowHz) / std::log (eqHighHz / eqLowHz), plotArea.getX(), plotArea.getRight());
}

float Display::xToHz (float x) const
{
    return eqLowHz * std::pow (eqHighHz / eqLowHz, (x - plotArea.getX()) / juce::jmax (1.0f, plotArea.getWidth()));
}

float Display::eqDbToY (float db) const { return juce::jmap (db, eqTopDb, eqBottomDb, plotArea.getY(), plotArea.getBottom()); }
float Display::yToEqDb (float y) const { return juce::jmap (y, plotArea.getY(), plotArea.getBottom(), eqTopDb, eqBottomDb); }

double Display::quarterSeconds() const { return 60.0 / juce::jlimit (20.0, 999.0, processor.getHostBpm()); }

//==============================================================================
// Handles.

std::optional<juce::Point<float>> Display::handlePosition (Target t) const
{
    const auto view = currentView();
    const auto& e = view.snapshot.engine;
    const auto& c = e.core;

    if (mode == Mode::pulse)
    {
        if (t != Target::pulseDip)
            return std::nullopt;
        const auto& ps = e.pulse;
        const double cycle = ps.sync ? ps.cycleQuarters : 1.0;
        double phase = double (ps.offset + dsp::pulseDeepestPhase (ps.shape));
        phase -= std::floor (phase);
        return juce::Point<float> (pulseX (ps, phase * cycle),
                                   juce::jmap (1.0f - ps.depth, 0.0f, 1.0f, pulseArea.getBottom(), pulseArea.getY()));
    }

    if (mode == Mode::decay)
    {
        const auto a = dragging != Target::none ? dragAxis : axisFor (view);
        const auto at = [&] (float time, float y) {
            return juce::Point<float> (juce::jlimit (plotArea.getX(), plotArea.getRight(), timeToX (a, time)), y);
        };
        const float pre = c.preDelaySeconds;
        switch (t)
        {
            case Target::preDelay:
                return at (a.reverse ? -pre : pre, plotArea.getY() + 9.0f);
            case Target::decay:
                if (c.freeze && ! a.reverse)
                    return std::nullopt;
                return at (a.reverse ? -(pre + juce::jmin (c.rt60, a.window)) : pre + c.rt60, plotArea.getBottom() - 7.0f);
            case Target::time:
                if (e.shape == dsp::ShapeMode::off)
                    return std::nullopt;
                return at (a.reverse ? -a.window : a.window, plotArea.getCentreY());
            case Target::none:
            case Target::lowCut:
            case Target::highCut:
            case Target::cut1:
            case Target::cut2:
            case Target::cut3:
            case Target::pulseDip:
                return std::nullopt;
        }
    }

    switch (t)
    {
        case Target::lowCut:
            return juce::Point<float> (hzToX (e.lowCutHz), plotArea.getY() + 9.0f);
        case Target::highCut:
            return juce::Point<float> (hzToX (e.highCutHz), plotArea.getY() + 9.0f);
        case Target::cut1:
        case Target::cut2:
        case Target::cut3:
        {
            const auto& cut = e.cuts[size_t (cutIndex (t))];
            return juce::Point<float> (hzToX (cut.hz), eqDbToY (cut.on ? cut.depthDb : 0.0f));
        }
        case Target::none:
        case Target::preDelay:
        case Target::decay:
        case Target::time:
        case Target::pulseDip:
            return std::nullopt;
    }
    return std::nullopt;
}

Display::Target Display::targetAt (juce::Point<float> pos) const
{
    if (mode == Mode::pulse)
    {
        const auto p = handlePosition (Target::pulseDip);
        return p && p->getDistanceFrom (pos) <= pointRadius + 2.0f ? Target::pulseDip : Target::none;
    }
    if (! plotArea.expanded (pointRadius).contains (pos))
        return Target::none;

    using Targets = std::array<Target, 3>;
    static constexpr Targets decayPoints { Target::decay, Target::time, Target::preDelay };
    static constexpr Targets eqPoints { Target::cut1, Target::cut2, Target::cut3 };
    static constexpr Targets decayLines { Target::time, Target::preDelay, Target::decay };
    static constexpr Targets eqLines { Target::lowCut, Target::highCut, Target::none };

    Target best = Target::none;
    float bestDistance = pointRadius;
    for (auto t : mode == Mode::decay ? decayPoints : eqPoints)
        if (const auto p = handlePosition (t); p && p->getDistanceFrom (pos) <= bestDistance)
        {
            bestDistance = p->getDistanceFrom (pos);
            best = t;
        }
    if (best != Target::none)
        return best;

    // Then the vertical lines, anywhere along their height.
    bestDistance = lineReach;
    for (auto t : mode == Mode::decay ? decayLines : eqLines)
        if (const auto p = handlePosition (t); p && std::abs (p->x - pos.x) <= bestDistance)
        {
            bestDistance = std::abs (p->x - pos.x);
            best = t;
        }
    return best;
}

juce::RangedAudioParameter* Display::param (const char* paramId) const { return processor.getState().getParameter (paramId); }

float Display::plain (const char* paramId) const
{
    auto* p = param (paramId);
    return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f;
}

void Display::setPlain (const char* paramId, float value)
{
    if (auto* p = param (paramId))
    {
        const float v = p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (value));
        if (! juce::exactlyEqual (v, p->getValue()))
            p->setValueNotifyingHost (v);
    }
}

void Display::gestureOn (std::initializer_list<const char*> ids)
{
    for (auto* paramId : ids)
        if (auto* p = param (paramId))
        {
            p->beginChangeGesture();
            gestures.push_back (p);
        }
}

bool Display::beginDrag (Target t)
{
    endDrag();
    if (t == Target::none || ! handlePosition (t))
        return false;

    dragPos = *handlePosition (t);
    dragAxis = axisFor (currentView());
    dragging = t;

    const bool preSync = plain (id::preDelaySync) >= 0.5f, shapeSync = plain (id::shapeSync) >= 0.5f;
    switch (t)
    {
        case Target::preDelay: gestureOn ({ preSync ? id::preDelayNote : id::preDelay }); break;
        case Target::decay: gestureOn ({ id::decay }); break;
        case Target::time: gestureOn ({ shapeSync ? id::shapeNote : id::shapeTime }); break;
        case Target::lowCut: gestureOn ({ id::lowCut }); break;
        case Target::highCut: gestureOn ({ id::highCut }); break;
        case Target::cut1:
        case Target::cut2:
        case Target::cut3:
        {
            const auto i = size_t (cutIndex (t));
            gestureOn ({ id::cutOn[i], id::cutFreq[i], id::cutDepth[i] });
            break;
        }
        case Target::pulseDip: gestureOn ({ id::pulseOn, id::pulseDepth, id::pulseOffset }); break;
        case Target::none: break;
    }
    repaint();
    return true;
}

void Display::dragBy (juce::Point<float> delta)
{
    if (dragging == Target::none)
        return;

    if (dragging == Target::pulseDip)
    {
        if (plain (id::pulseOn) < 0.5f)
        {
            // Dragging the dip while Pulse is off switches it on.
            setPlain (id::pulseOn, 1.0f);
            dragPos = handlePosition (dragging).value_or (dragPos);
        }
        dragPos += delta;
        const auto ps = currentView().snapshot.engine.pulse;
        const double cycle = ps.sync ? ps.cycleQuarters : 1.0;
        double phase = pulseXToPosition (ps, dragPos.x) / cycle - double (dsp::pulseDeepestPhase (ps.shape));
        phase -= std::floor (phase);
        setPlain (id::pulseOffset, float (phase * 360.0));
        setPlain (id::pulseDepth, 100.0f * juce::jlimit (0.0f, 1.0f, juce::jmap (dragPos.y, pulseArea.getBottom(), pulseArea.getY(), 1.0f, 0.0f)));
        repaint();
        return;
    }

    if (isCut (dragging))
    {
        const auto i = size_t (cutIndex (dragging));
        if (plain (id::cutOn[i]) < 0.5f)
        {
            // Dragging a cut that's off switches it on, at its last depth.
            setPlain (id::cutOn[i], 1.0f);
            dragPos = handlePosition (dragging).value_or (dragPos);
        }
        dragPos += delta;
        setPlain (id::cutFreq[i], juce::jlimit (params::cutMinHz, params::cutMaxHz, xToHz (dragPos.x)));
        setPlain (id::cutDepth[i], juce::jlimit (params::cutMinDepthDb, 0.0f, yToEqDb (dragPos.y)));
        repaint();
        return;
    }

    dragPos += delta;
    const auto& a = dragAxis;
    const float t = xToTime (a, dragPos.x);
    switch (dragging)
    {
        case Target::preDelay:
        {
            const float seconds = juce::jmax (0.0f, a.reverse ? -t : t);
            if (plain (id::preDelaySync) >= 0.5f)
                setPlain (id::preDelayNote, float (nearestNote (params::preDelayNotes, seconds, quarterSeconds())));
            else
                setPlain (id::preDelay, seconds * 1000.0f);
            break;
        }
        case Target::decay:
        {
            const float pre = currentView().snapshot.engine.core.preDelaySeconds;
            setPlain (id::decay, a.reverse ? -t - pre : t - pre);
            break;
        }
        case Target::time:
        {
            const float seconds = juce::jmax (0.0f, a.reverse ? -t : t);
            if (plain (id::shapeSync) >= 0.5f)
                setPlain (id::shapeNote, float (nearestNote (params::shapeNotes, seconds, quarterSeconds())));
            else
                setPlain (id::shapeTime, seconds * 1000.0f);
            break;
        }
        case Target::lowCut: setPlain (id::lowCut, xToHz (dragPos.x)); break;
        case Target::highCut: setPlain (id::highCut, xToHz (dragPos.x)); break;
        case Target::none:
        case Target::cut1:
        case Target::cut2:
        case Target::cut3:
        case Target::pulseDip: break;
    }
    repaint();
}

void Display::endDrag()
{
    for (auto* p : gestures)
        p->endChangeGesture();
    gestures.clear();
    if (dragging != Target::none)
    {
        dragging = Target::none;
        repaint();
    }
}

void Display::activate (Target t)
{
    const auto reset = [this] (const char* paramId) {
        if (auto* p = param (paramId))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
    };
    switch (t)
    {
        case Target::preDelay: reset (plain (id::preDelaySync) >= 0.5f ? id::preDelayNote : id::preDelay); break;
        case Target::decay: reset (id::decay); break;
        case Target::time: reset (plain (id::shapeSync) >= 0.5f ? id::shapeNote : id::shapeTime); break;
        case Target::lowCut: reset (id::lowCut); break;
        case Target::highCut: reset (id::highCut); break;
        case Target::cut1:
        case Target::cut2:
        case Target::cut3:
            if (auto* p = param (id::cutOn[size_t (cutIndex (t))]))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getValue() >= 0.5f ? 0.0f : 1.0f);
                p->endChangeGesture();
            }
            break;
        case Target::pulseDip:
            reset (id::pulseDepth);
            reset (id::pulseOffset);
            break;
        case Target::none: break;
    }
    repaint();
}

void Display::nudgeWidth (Target t, float steps)
{
    if (! isCut (t))
        return;
    const auto* qId = id::cutQ[size_t (cutIndex (t))];
    if (auto* p = param (qId))
    {
        p->beginChangeGesture();
        setPlain (qId, plain (qId) * std::pow (1.15f, steps));
        p->endChangeGesture();
    }
    repaint();
}

//==============================================================================
// Mouse.

void Display::mouseMove (const juce::MouseEvent& e)
{
    const auto t = targetAt (e.position);
    if (t != hover)
    {
        hover = t;
        setMouseCursor (t == Target::none ? juce::MouseCursor::NormalCursor
                        : isCut (t)       ? juce::MouseCursor::UpDownLeftRightResizeCursor
                                          : juce::MouseCursor::LeftRightResizeCursor);
        repaint();
    }
}

void Display::mouseExit (const juce::MouseEvent&)
{
    if (hover != Target::none && dragging == Target::none)
    {
        hover = Target::none;
        repaint();
    }
}

void Display::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    lastMouse = e.position;
    beginDrag (targetAt (e.position));
}

void Display::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == Target::none)
        return;
    // Relative, so Shift (fine) can be pressed or released mid-drag.
    const auto delta = (e.position - lastMouse) * (e.mods.isShiftDown() ? 0.2f : 1.0f);
    lastMouse = e.position;
    dragBy (delta);
}

void Display::mouseUp (const juce::MouseEvent& e)
{
    endDrag();
    mouseMove (e);
}

void Display::mouseDoubleClick (const juce::MouseEvent& e) { activate (targetAt (e.position)); }

void Display::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto t = targetAt (e.position);
    if (! isCut (t))
    {
        Component::mouseWheelMove (e, wheel);
        return;
    }
    // About one 15 % step per notch of a mouse wheel; finer on trackpads.
    nudgeWidth (t, juce::jlimit (-2.0f, 2.0f, wheel.deltaY * 8.0f));
}

//==============================================================================
// Painting.

void Display::paint (juce::Graphics& g)
{
    // Glass.
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (colours::ink);
    g.setGradientFill (juce::ColourGradient (colours::navyDeep, bounds.getX(), bounds.getY(), colours::ink, bounds.getX(), bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, 10.0f);

    const auto view = currentView();
    switch (mode)
    {
        case Mode::decay:
        {
            const auto axis = dragging != Target::none ? dragAxis : axisFor (view);
            drawDecayGrid (g, axis);
            drawCurves (g, view, axis);
            drawDecayHandles (g, view);
            break;
        }
        case Mode::eq: drawEq (g, view); break;
        case Mode::pulse: drawPulse (g, view); break;
    }
    drawMeter (g, meterArea);
    drawHeader (g, headerArea, view);

    // Bezel.
    g.setColour (colours::royal.withAlpha (0.7f));
    g.drawRoundedRectangle (bounds.reduced (1.0f), 10.0f, 2.0f);
    g.setColour (colours::white.withAlpha (0.05f));
    g.fillRoundedRectangle (bounds.reduced (3.0f).withHeight (bounds.getHeight() * 0.35f), 8.0f);
}

void Display::drawDecayGrid (juce::Graphics& g, const Axis& a) const
{
    const auto plot = plotArea;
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
    const float span = a.t1 - a.t0;
    float step = 10.0f;
    for (float m : { 0.01f, 0.02f, 0.05f, 0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f })
        if (span / m <= 8.0f)
        {
            step = m;
            break;
        }

    for (float t = std::ceil (a.t0 / step) * step; t <= a.t1 + 1.0e-4f; t += step)
    {
        const float x = timeToX (a, t);
        g.setColour (colours::royal.withAlpha (std::abs (t) < 1.0e-4f ? 0.6f : 0.2f));
        g.drawVerticalLine (int (x), plot.getY(), plot.getBottom());
        g.setColour (colours::muted.withAlpha (0.8f));
        const auto label = std::abs (t) < 1.0e-4f ? juce::String ("0") : formatSeconds (std::abs (t));
        g.drawText ((t < -1.0e-4f ? "-" : "") + label, juce::Rectangle<float> (x - 30.0f, plot.getBottom() + 2.0f, 60.0f, 14.0f),
                    juce::Justification::centred);
    }
}

void Display::drawCurves (juce::Graphics& g, const View& view, const Axis& a) const
{
    const auto plot = plotArea;
    const auto& e = view.snapshot.engine;
    const auto& c = e.core;
    const bool swell = e.shape == dsp::ShapeMode::swell;
    const float pre = c.preDelaySeconds;

    // Level (dB) of each band of the wet signal at time t after a hit.
    auto forwardDb = [&] (float t, float rt) -> float {
        if (c.freeze && ! a.reverse)
            return t < pre ? floorDb - 10.0f : -6.0f;
        if (t < pre)
            return floorDb - 10.0f;
        return -60.0f * (t - pre) / juce::jmax (0.05f, rt);
    };
    auto levelDb = [&] (float t, float rt) -> float {
        if (a.reverse)
        {
            const float back = -t; // time before the hit = time into the forward IR
            if (t > 0.0f || back > a.window)
                return floorDb - 10.0f;
            // The render caps the decay at the window and fades the reversed
            // IR in over its first 15 %.
            float db = forwardDb (back, juce::jmin (rt, a.window));
            const float fadeStart = a.window * 0.85f;
            if (back > fadeStart)
                db += juce::Decibels::gainToDecibels (0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (a.window - back) / (a.window - fadeStart)), -100.0f);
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
            const float t = juce::jmap (float (i), 0.0f, float (points), a.t0, a.t1);
            const float db = juce::jlimit (floorDb, 0.0f, levelDb (t, rt));
            const float x = timeToX (a, t);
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
    if (a.reverse)
    {
        const float x = timeToX (a, 0.0f);
        g.setColour (colours::white);
        g.drawLine (x, plot.getY(), x, plot.getBottom(), 2.0f);
        g.setFont (Fonts::bold (12.0f));
        g.drawText ("HIT", juce::Rectangle<float> (x + 4.0f, plot.getBottom() - 16.0f, 40.0f, 14.0f), juce::Justification::centredLeft);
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

void Display::drawDecayHandles (juce::Graphics& g, const View&) const
{
    struct H
    {
        Target target;
        juce::Colour colour;
        bool line;
    };
    for (const auto& h : { H { Target::preDelay, colours::treble, true }, H { Target::time, colours::redHi, true },
                           H { Target::decay, colours::mid, false } })
    {
        const auto p = handlePosition (h.target);
        if (! p)
            continue;
        const bool active = hover == h.target || dragging == h.target;
        if (h.line)
        {
            juce::Path line;
            line.startNewSubPath (p->x, plotArea.getY());
            line.lineTo (p->x, plotArea.getBottom());
            juce::Path dashed;
            const float dashes[] = { 4.0f, 4.0f };
            juce::PathStrokeType (active ? 2.0f : 1.5f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour (h.colour.withAlpha (active ? 0.9f : 0.55f));
            g.fillPath (dashed);
        }
        const float r = active ? 7.0f : 5.5f;
        g.setColour (colours::ink);
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f + 4.0f, r * 2.0f + 4.0f).withCentre (*p));
        g.setColour (h.colour);
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (*p));
    }
}

void Display::drawEq (juce::Graphics& g, const View& view) const
{
    const auto plot = plotArea;
    const auto& e = view.snapshot.engine;

    // Grid.
    g.setFont (Fonts::body (12.0f));
    for (float db : { 0.0f, -12.0f, -24.0f, -36.0f })
    {
        const float y = eqDbToY (db);
        g.setColour (colours::royal.withAlpha (juce::exactlyEqual (db, 0.0f) ? 0.6f : 0.25f));
        g.drawHorizontalLine (int (y), plot.getX(), plot.getRight());
        g.setColour (colours::muted.withAlpha (0.8f));
        g.drawText (juce::String (int (db)), juce::Rectangle<float> (plot.getX() - 32.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::centredRight);
    }
    for (auto [hz, text] : { std::pair { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" }, { 1000.0f, "1k" },
                             { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
    {
        const float x = hzToX (hz);
        g.setColour (colours::royal.withAlpha (0.2f));
        g.drawVerticalLine (int (x), plot.getY(), plot.getBottom());
        g.setColour (colours::muted.withAlpha (0.8f));
        g.drawText (text, juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 2.0f, 40.0f, 14.0f), juce::Justification::centred);
    }

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt().expanded (0, 2));

    // Live spectrum of the wet signal, on its own scale (0 to -90 dBFS).
    {
        juce::Path p;
        p.startNewSubPath (plot.getX(), plot.getBottom());
        for (int b = 0; b < numBins; ++b)
        {
            const float hz = 25.0f * std::pow (800.0f, (float (b) + 0.5f) / float (numBins));
            const float db = juce::jlimit (-90.0f, 0.0f, spectrumDb[size_t (b)]);
            p.lineTo (hzToX (hz), juce::jmap (db, 0.0f, -90.0f, plot.getY(), plot.getBottom()));
        }
        p.lineTo (plot.getRight(), plot.getBottom());
        p.closeSubPath();
        g.setGradientFill (juce::ColourGradient (colours::red.withAlpha (0.6f), plot.getX(), plot.getY(), colours::royal.withAlpha (0.15f),
                                                 plot.getX(), plot.getBottom(), false));
        g.fillPath (p);
    }

    const int points = juce::jmax (64, int (plot.getWidth()));
    auto curve = [&] (auto&& dbAt) {
        juce::Path p;
        for (int i = 0; i <= points; ++i)
        {
            const float x = juce::jmap (float (i), 0.0f, float (points), plot.getX(), plot.getRight());
            const float y = eqDbToY (juce::jlimit (eqBottomDb - 4.0f, eqTopDb, dbAt (xToHz (x))));
            if (i == 0)
                p.startNewSubPath (x, y);
            else
                p.lineTo (x, y);
        }
        return p;
    };

    // Tail tilt (Bass/Treble): faint and dotted, as it isn't a filter.
    {
        juce::Path dotted;
        const float dashes[] = { 1.5f, 4.0f };
        juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
            .createDashedStroke (dotted, curve ([&] (float f) { return tiltDb (f, e.core); }), dashes, 2);
        g.setColour (colours::treble.withAlpha (0.55f));
        g.fillPath (dotted);
    }

    // The filters: Low Cut, High Cut and the tone cuts.
    {
        const auto path = curve ([&] (float f) { return responseDb (f, e); });
        g.setColour (colours::white.withAlpha (0.2f));
        g.strokePath (path, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colours::white);
        g.strokePath (path, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Low Cut and High Cut edges, with a grip at the top.
    for (auto t : { Target::lowCut, Target::highCut })
    {
        const auto p = handlePosition (t);
        const bool active = hover == t || dragging == t;
        juce::Path line, dashed;
        line.startNewSubPath (p->x, plot.getY());
        line.lineTo (p->x, plot.getBottom());
        const float dashes[] = { 4.0f, 4.0f };
        juce::PathStrokeType (active ? 2.0f : 1.5f).createDashedStroke (dashed, line, dashes, 2);
        g.setColour (colours::muted.withAlpha (active ? 0.9f : 0.5f));
        g.fillPath (dashed);
        g.fillRoundedRectangle (juce::Rectangle<float> (active ? 9.0f : 7.0f, 16.0f).withCentre (*p), 3.0f);
    }
    g.restoreState();

    // The cut points. A selected one shows its width as a bar.
    g.setFont (Fonts::bold (12.0f));
    for (auto t : { Target::cut1, Target::cut2, Target::cut3 })
    {
        const auto& cut = e.cuts[size_t (cutIndex (t))];
        const auto p = *handlePosition (t);
        const bool active = hover == t || dragging == t;
        if (cut.on && active)
        {
            const float half = std::pow (2.0f, 0.5f / (cut.q * 0.7f));
            g.setColour (colours::redHi.withAlpha (0.6f));
            g.drawLine (hzToX (cut.hz / half), p.y, hzToX (cut.hz * half), p.y, 3.0f);
        }
        const float r = active ? 9.5f : 8.0f;
        const auto circle = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p);
        if (cut.on)
        {
            g.setColour (colours::ink);
            g.fillEllipse (circle.expanded (2.0f));
            g.setColour (colours::redHi);
            g.fillEllipse (circle);
            g.setColour (colours::white);
        }
        else
        {
            g.setColour (colours::navyDeep);
            g.fillEllipse (circle);
            juce::Path outline, dashed;
            outline.addEllipse (circle);
            const float dashes[] = { 3.0f, 2.5f };
            juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dashes, 2);
            g.setColour (colours::muted.withAlpha (active ? 1.0f : 0.7f));
            g.fillPath (dashed);
        }
        g.drawText (juce::String (cutIndex (t) + 1), circle, juce::Justification::centred);
    }
}

//==============================================================================
// PULSE.

double Display::pulseWindow (const dsp::PulseSettings& ps) const
{
    // Synced: at least a bar of quarter notes. Free-running: two cycles.
    return ps.sync ? juce::jmax (4.0, ps.cycleQuarters) : 2.0;
}

float Display::pulseX (const dsp::PulseSettings& ps, double position) const
{
    return pulseArea.getX() + float (position / pulseWindow (ps)) * pulseArea.getWidth();
}

double Display::pulseXToPosition (const dsp::PulseSettings& ps, float x) const
{
    return double (juce::jlimit (0.0f, 1.0f, (x - pulseArea.getX()) / pulseArea.getWidth())) * pulseWindow (ps);
}

float Display::pulseGain (const dsp::PulseSettings& ps, double position) const
{
    if (! ps.on)
        return 1.0f;
    double p = position / (ps.sync ? ps.cycleQuarters : 1.0) - double (ps.offset);
    p -= std::floor (p);
    return 1.0f - ps.depth * dsp::pulseDip (ps.shape, float (p));
}

void Display::drawPulse (juce::Graphics& g, const View& view) const
{
    const auto& ps = view.snapshot.engine.pulse;
    const auto& a = pulseArea;
    const double span = pulseWindow (ps);
    const auto gainToY = [&] (float gain) { return juce::jmap (gain, 0.0f, 1.0f, a.getBottom(), a.getY()); };

    // Grid: level lines every 25 %, beats and bars (or quarter cycles).
    g.setFont (Fonts::body (11.0f));
    for (int i = 0; i <= 4; ++i)
    {
        const float y = gainToY (float (i) * 0.25f);
        g.setColour (colours::royal.withAlpha (0.3f));
        g.drawHorizontalLine (juce::roundToInt (y), a.getX(), a.getRight());
        g.setColour (colours::muted);
        g.drawText (juce::String (i * 25), juce::Rectangle<float> (a.getX() - 30.0f, y - 7.0f, 26.0f, 14.0f), juce::Justification::centredRight);
    }
    const double step = ps.sync ? 1.0 : 0.25;
    const bool labelBeats = ps.sync && span <= 8.0;
    for (int i = 0; double (i) * step <= span + 1.0e-9; ++i)
    {
        const double pos = double (i) * step;
        const bool major = i % 4 == 0;
        const float x = pulseX (ps, pos);
        g.setColour (colours::royal.withAlpha (major ? 0.7f : 0.3f));
        g.drawVerticalLine (juce::roundToInt (x), a.getY(), a.getBottom());
        if (pos >= span - 1.0e-9)
            continue;
        juce::String label;
        if (ps.sync)
            label = major ? "BAR " + juce::String (i / 4 + 1) : (labelBeats ? juce::String (i % 4 + 1) : juce::String());
        else if (major)
            label = "CYCLE " + juce::String (i / 4 + 1);
        if (label.isEmpty())
            continue;
        g.setColour (major ? colours::white.withAlpha (0.8f) : colours::muted);
        g.setFont (major ? Fonts::bold (11.0f) : Fonts::body (11.0f));
        g.drawText (label, juce::Rectangle<float> (x + 3.0f, a.getBottom() + 2.0f, 60.0f, 14.0f), juce::Justification::centredLeft);
    }

    // The shape over the span, sampled finely enough for square edges.
    const bool level = ps.target != dsp::PulseTarget::tone, tone = ps.target != dsp::PulseTarget::level;
    const double cycles = span / (ps.sync ? ps.cycleQuarters : 1.0);
    const int points = juce::jmax (int (a.getWidth()) * 2, int (cycles * 64.0));
    const auto toneGain = [] (float gain) { return 0.25f + 0.75f * gain; }; // how far the High Cut falls, roughly
    juce::Path levelPath, tonePath;
    for (int i = 0; i <= points; ++i)
    {
        const double pos = span * double (i) / double (points);
        const float x = pulseX (ps, pos), gain = pulseGain (ps, pos);
        if (i == 0)
        {
            levelPath.startNewSubPath (x, gainToY (gain));
            tonePath.startNewSubPath (x, gainToY (toneGain (gain)));
        }
        else
        {
            levelPath.lineTo (x, gainToY (gain));
            tonePath.lineTo (x, gainToY (toneGain (gain)));
        }
    }
    auto fill = level ? levelPath : tonePath;
    fill.lineTo (a.getRight(), a.getBottom());
    fill.lineTo (a.getX(), a.getBottom());
    fill.closeSubPath();
    g.setColour (colours::red.withAlpha (ps.on ? 0.22f : 0.08f));
    g.fillPath (fill);

    if (tone)
    {
        juce::Path dashed;
        const float dashes[] = { 6.0f, 4.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, tonePath, dashes, 2);
        g.setColour (colours::treble.withAlpha (ps.on ? 0.9f : 0.35f));
        g.fillPath (dashed);
        g.setFont (Fonts::bold (11.0f));
        g.drawText ("HIGH CUT", a.reduced (6.0f, 4.0f), juce::Justification::topRight);
    }
    if (level)
    {
        g.setColour (colours::white.withAlpha (ps.on ? 1.0f : 0.35f));
        g.strokePath (levelPath, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Where the music is now: the song position while the host plays.
    if (ps.on)
    {
        const auto& an = processor.getAnalyser();
        double pos = ps.sync ? an.pulseQuarters.load() : an.pulseCycles.load();
        pos -= std::floor (pos / span) * span;
        const float x = pulseX (ps, pos), gain = pulseGain (ps, pos);
        g.setColour (colours::white.withAlpha (0.45f));
        g.drawVerticalLine (juce::roundToInt (x), a.getY(), a.getBottom());
        g.setColour (colours::white);
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ x, gainToY (level ? gain : toneGain (gain)) }));
    }

    // The dip handle: depth up and down, offset sideways.
    if (const auto p = handlePosition (Target::pulseDip))
    {
        const bool active = hover == Target::pulseDip || dragging == Target::pulseDip;
        const float r = active ? 8.0f : 6.5f;
        g.setColour (colours::ink);
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f + 5.0f, r * 2.0f + 5.0f).withCentre (*p));
        g.setColour (colours::red.withAlpha (ps.on ? 1.0f : 0.45f));
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (*p));
    }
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

juce::String Display::describe (Target t, const View& view) const
{
    const auto& e = view.snapshot.engine;
    const auto& c = e.core;
    const auto noteName = [] (const auto& notes, float index) {
        return juce::String (notes[size_t (juce::jlimit (0, int (notes.size()) - 1, juce::roundToInt (index)))].name);
    };
    const auto dot = juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "));
    switch (t)
    {
        case Target::preDelay:
            return "PRE-DELAY " + (plain (id::preDelaySync) >= 0.5f ? noteName (params::preDelayNotes, plain (id::preDelayNote)) + dot : juce::String())
                   + formatSeconds (c.preDelaySeconds);
        case Target::decay: return "DECAY " + formatSeconds (c.rt60);
        case Target::time:
        {
            const bool rev = e.shape == dsp::ShapeMode::reverse;
            return juce::String (rev ? "REVERSE " : "SWELL ")
                   + (plain (id::shapeSync) >= 0.5f ? noteName (params::shapeNotes, plain (id::shapeNote)) + dot : juce::String())
                   + formatSeconds (view.snapshot.shapeSeconds) + (rev ? " LATENCY" : "");
        }
        case Target::lowCut: return "LOW CUT " + formatHz (e.lowCutHz);
        case Target::highCut: return "HIGH CUT " + formatHz (e.highCutHz);
        case Target::cut1:
        case Target::cut2:
        case Target::cut3:
        {
            const auto& cut = e.cuts[size_t (cutIndex (t))];
            const auto name = "CUT " + juce::String (cutIndex (t) + 1);
            if (! cut.on)
                return name + dot + "OFF";
            return name + dot + formatHz (cut.hz) + dot + juce::String (cut.depthDb, 1) + " dB" + dot + "Q " + juce::String (cut.q, 2);
        }
        case Target::pulseDip:
            return "DIP " + juce::String (juce::roundToInt (e.pulse.depth * 100.0f)) + " %" + dot + "OFFSET "
                   + juce::String (juce::roundToInt (e.pulse.offset * 360.0f) % 360) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"));
        case Target::none: break;
    }
    return {};
}

void Display::drawHeader (juce::Graphics& g, juce::Rectangle<float> area, const View& view) const
{
    const auto& e = view.snapshot.engine;
    const auto& info = dsp::flavourInfo[size_t (e.core.flavour)];
    area = area.withTrimmedRight (166.0f); // the DECAY / EQ / PULSE buttons

    // A handle being dragged or hovered shows its value in place of the
    // flavour's description.
    const auto focus = dragging != Target::none ? dragging : hover;
    if (focus != Target::none)
    {
        g.setColour (colours::white);
        g.setFont (Fonts::bold (14.0f));
        g.drawText (describe (focus, view), area, juce::Justification::centredLeft, true);
        return;
    }

    g.setColour (colours::white);
    g.setFont (Fonts::title (18.0f));
    const auto name = str (info.name).toUpperCase();
    g.drawText (name, area, juce::Justification::centredLeft);
    const float nameW = juce::GlyphArrangement::getStringWidth (Fonts::title (18.0f), name) + 10.0f;

    juce::String status;
    if (e.core.freeze && e.shape != dsp::ShapeMode::reverse)
        status = "FROZEN";
    else if (e.shape == dsp::ShapeMode::reverse)
        status = view.reverseReady ? "REVERSE" : "REVERSE: BAKING...";
    else if (e.shape == dsp::ShapeMode::swell)
        status = "SWELL";
    const float statusW = status.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (Fonts::bold (13.0f), status) + 12.0f;

    g.setColour (colours::muted);
    g.setFont (Fonts::body (14.0f));
    if (mode == Mode::pulse)
    {
        // The PULSE view sums Pulse up in place of the flavour's description.
        const auto& ps = e.pulse;
        const auto dot = juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        juce::String rate;
        if (ps.sync)
        {
            const int feel = juce::jlimit (0, int (params::pulseFeels.size()) - 1, juce::roundToInt (plain (id::pulseFeel)));
            rate = params::pulseNotes[size_t (juce::jlimit (0, int (params::pulseNotes.size()) - 1, juce::roundToInt (plain (id::pulseRate))))].name;
            if (feel > 0)
                rate << " " << juce::String (params::pulseFeels[size_t (feel)].name).toLowerCase();
        }
        else
        {
            rate = formatHz (ps.rateHz);
        }
        const auto text = ps.on ? "PULSE " + rate + dot + str (dsp::pulseShapeNames[size_t (ps.shape)]).toUpperCase() + dot
                                      + juce::String (juce::roundToInt (ps.depth * 100.0f)) + " %" + dot
                                      + str (dsp::pulseTargetNames[size_t (ps.target)]).toUpperCase()
                                : juce::String ("PULSE OFF");
        g.setColour (ps.on ? colours::white : colours::muted);
        g.setFont (Fonts::bold (13.0f));
        g.drawText (text, area.withTrimmedLeft (nameW), juce::Justification::centredLeft, true);
        return;
    }
    g.drawText (str (info.description), area.withTrimmedLeft (nameW).withTrimmedRight (statusW), juce::Justification::centredLeft, true);
    if (status.isNotEmpty())
    {
        g.setColour (colours::redHi);
        g.setFont (Fonts::bold (13.0f));
        g.drawText (status, area, juce::Justification::centredRight);
    }
}
} // namespace sv::gui
