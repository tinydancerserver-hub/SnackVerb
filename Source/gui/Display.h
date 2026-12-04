#pragma once

#include "Theme.h"
#include "plugin/PluginProcessor.h"

#include <juce_dsp/juce_dsp.h>

namespace sv::gui
{
// The big screen in the middle of the faceplate:
//  - decay curves for the bass, mid and treble bands on a 60 dB scale (so
//    the slope reads straight off as RT60), shaped by Swell, mirrored for
//    Reverse and held flat by Freeze
//  - a live spectrum of the wet signal along the bottom
//  - a wet level meter down the right edge
//
// It repaints at 30 Hz while something is happening, drops to 10 Hz after two
// quiet seconds, and stops when the editor is hidden.
class Display final : public juce::Component, private juce::Timer
{
public:
    explicit Display (SnackVerbProcessor& processor);
    ~Display() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void parentHierarchyChanged() override;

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

    void timerCallback() override;
    void updateTimer();
    void updateSpectrum();
    View currentView() const;

    void drawGrid (juce::Graphics&, juce::Rectangle<float> plot, float spanSeconds, bool reverse) const;
    void drawCurves (juce::Graphics&, juce::Rectangle<float> plot, const View&, float spanSeconds) const;
    void drawSpectrum (juce::Graphics&, juce::Rectangle<float> area) const;
    void drawMeter (juce::Graphics&, juce::Rectangle<float> area) const;
    void drawHeader (juce::Graphics&, juce::Rectangle<float> area, const View&) const;

    SnackVerbProcessor& processor;
    params::Reader reader;
    View lastView;
    juce::uint32 lastActivityMs = 0;

    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder, numBins = 96;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { size_t (fftSize), juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> ring {};
    int ringPos = 0;
    std::array<float, fftSize * 2> fftData {};
    std::array<float, numBins> spectrumDb {};
    std::array<float, 4096> pullBuffer {};
    float meterDb = -90.0f;

    juce::Rectangle<float> plotArea, spectrumArea, meterArea, headerArea;
};
} // namespace sv::gui
