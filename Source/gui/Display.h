#pragma once

#include "Theme.h"
#include "Widgets.h"
#include "plugin/PluginProcessor.h"

#include <juce_dsp/juce_dsp.h>

#include <optional>

namespace sv::gui
{
// The big screen in the middle of the faceplate, with two views:
//
// DECAY: decay curves for the bass, mid and treble bands on a 60 dB scale
// (so the slope reads straight off as RT60), shaped by Swell, mirrored for
// Reverse and held flat by Freeze. The pre-delay, decay and swell/reverse
// time are handles you drag; with Sync on, they snap to note lengths.
//
// EQ: the live spectrum of the wet signal, the Low Cut and High Cut edges
// and the three Tone cuts as points you drag (frequency and depth), scroll
// (width) and double-click (on/off). A faint dotted line shows roughly how
// Bass and Treble tilt the tail.
//
// PULSE: one cycle of Pulse's shape over the beat grid (at least a bar),
// with a dot that follows the song position. Drag the red dip point up and
// down for Depth and sideways for Offset; the rest of Pulse's controls sit
// in a row underneath.
//
// A wet level meter runs down the right edge. The display repaints at 30 Hz
// while something is happening, drops to 10 Hz after two quiet seconds, and
// stops when the editor is hidden.
class Display final : public juce::Component, private juce::Timer
{
public:
    enum class Mode
    {
        decay,
        eq,
        pulse
    };

    // Everything that can be dragged.
    enum class Target
    {
        none,
        preDelay,
        decay,
        time,
        lowCut,
        highCut,
        cut1,
        cut2,
        cut3,
        pulseDip
    };

    explicit Display (SnackVerbProcessor& processor);
    ~Display() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void parentHierarchyChanged() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    Mode getMode() const noexcept { return mode; }
    void setMode (Mode newMode);

    // The interaction, without mouse events (the mouse handlers call these;
    // so do the editor tests). Positions are in this component's pixels.
    Target targetAt (juce::Point<float> position) const;
    std::optional<juce::Point<float>> handlePosition (Target) const;
    bool beginDrag (Target);
    void dragBy (juce::Point<float> delta);
    void endDrag();
    void activate (Target); // double-click: reset a handle, switch a cut on/off
    void nudgeWidth (Target, float steps); // scroll on a cut: + narrower, - wider

    // Exposed for the editor tests.
    int getTimerRate() const { return isTimerRunning() ? 1000 / juce::jmax (1, getTimerInterval()) : 0; }

private:
    struct View
    {
        params::Snapshot snapshot;
        int reverseWindow = 0;
        bool reverseReady = false;
        bool operator== (const View& o) const
        {
            return snapshot.engine == o.snapshot.engine && juce::exactlyEqual (snapshot.shapeSeconds, o.snapshot.shapeSeconds)
                   && reverseWindow == o.reverseWindow && reverseReady == o.reverseReady;
        }
    };

    // The DECAY view's time axis: t0..t1 seconds across the plot. In Reverse,
    // 0 is the hit and the swell runs from -window to 0.
    struct Axis
    {
        float t0 = 0.0f, t1 = 1.0f, window = 0.5f;
        bool reverse = false;
    };

    void timerCallback() override;
    void updateTimer();
    void updateSpectrum();
    View currentView() const;
    Axis axisFor (const View&) const;
    float timeToX (const Axis&, float t) const;
    float xToTime (const Axis&, float x) const;
    float hzToX (float hz) const;
    float xToHz (float x) const;
    float eqDbToY (float db) const;
    float yToEqDb (float y) const;
    static int cutIndex (Target t) { return int (t) - int (Target::cut1); }
    static bool isCut (Target t) { return t == Target::cut1 || t == Target::cut2 || t == Target::cut3; }

    juce::RangedAudioParameter* param (const char* id) const;
    float plain (const char* id) const;
    void setPlain (const char* id, float value);
    void gestureOn (std::initializer_list<const char*> ids);
    double quarterSeconds() const;

    void drawDecayGrid (juce::Graphics&, const Axis&) const;
    void drawCurves (juce::Graphics&, const View&, const Axis&) const;
    void drawDecayHandles (juce::Graphics&, const View&) const;
    void drawEq (juce::Graphics&, const View&) const;
    void drawPulse (juce::Graphics&, const View&) const;
    // Pulse view: the window shown (quarter notes when synced, cycles when
    // not) and its mapping to pixels.
    double pulseWindow (const dsp::PulseSettings&) const;
    float pulseX (const dsp::PulseSettings&, double position) const;
    double pulseXToPosition (const dsp::PulseSettings&, float x) const;
    float pulseGain (const dsp::PulseSettings&, double position) const;
    void updatePulseControls();
    void drawMeter (juce::Graphics&, juce::Rectangle<float> area) const;
    void drawHeader (juce::Graphics&, juce::Rectangle<float> area, const View&) const;
    juce::String describe (Target, const View&) const;

    SnackVerbProcessor& processor;
    params::Reader reader;
    View lastView;
    juce::uint32 lastActivityMs = 0;

    Mode mode = Mode::decay;
    juce::TextButton decayButton { "DECAY" }, eqButton { "EQ" }, pulseButton { "PULSE" };

    // Pulse's controls, shown in the PULSE view.
    ToggleChip pulseOn, pulseSync;
    ChoiceBox pulseRate, pulseFeel, pulseShape, pulseTarget;
    juce::Slider pulseHz { juce::Slider::LinearBar, juce::Slider::TextBoxLeft };
    APVTS::SliderAttachment pulseHzAttachment;

    Target hover = Target::none, dragging = Target::none;
    juce::Point<float> dragPos, lastMouse;
    Axis dragAxis; // frozen while dragging, so the scale doesn't run away
    std::vector<juce::RangedAudioParameter*> gestures;

    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder, numBins = 96;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { size_t (fftSize), juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> ring {};
    int ringPos = 0;
    std::array<float, fftSize * 2> fftData {};
    std::array<float, numBins> spectrumDb {};
    std::array<float, 4096> pullBuffer {};
    float meterDb = -90.0f;

    juce::Rectangle<float> plotArea, meterArea, headerArea, pulseArea, pulseControls;
};
} // namespace sv::gui
