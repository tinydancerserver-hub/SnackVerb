#pragma once

#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

class SnackVerbProcessor;

namespace snackverb::gui
{
// The glowing CRT display: draws the tail envelope implied by the current
// parameters (on a 60 dB scale so RT60 reads as a straight slope), a sweep beam,
// and the processor's real wet output level. Swells in Swell mode and flips
// around the dry hit in True Reverse.
//
// CPU: a 30 Hz timer (10 Hz while nothing is playing or changing) that stops
// whenever the component is not showing, a fixed number of envelope points,
// and background/overlay layers cached as images and only re-rendered on resize.
class ScopeDisplay final : public juce::Component, private juce::Timer
{
public:
    static constexpr int kFrameRateHz = 30;
    // Used after a couple of seconds with no wet signal and no parameter changes.
    static constexpr int kIdleFrameRateHz = 10;

    explicit ScopeDisplay (SnackVerbProcessor&);
    ~ScopeDisplay() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { updateTimer(); }
    void parentHierarchyChanged() override { updateTimer(); }

    // Advances the animation by `seconds` without a timer (used for snapshots).
    void advance (float seconds);
    bool isAnimating() const { return isTimerRunning(); }
    // Restarts the animation if the editor became visible again without a
    // visibility callback (e.g. a host window restored from minimised).
    void wake() { updateTimer(); }

private:
    static constexpr int N = 180;

    void timerCallback() override;
    void updateTimer();
    void renderLayers();

    struct Snapshot
    {
        float mix, preDelayMs, size, decay, damping, highCut, width, modulation;
        int mode;
        double windowSeconds;

        bool differsFrom (const Snapshot& o) const noexcept
        {
            const float a[] { mix, preDelayMs, size, decay, damping, highCut, width, modulation, static_cast<float> (mode), static_cast<float> (windowSeconds) };
            const float b[] { o.mix, o.preDelayMs, o.size, o.decay, o.damping, o.highCut, o.width, o.modulation, static_cast<float> (o.mode),
                              static_cast<float> (o.windowSeconds) };
            for (std::size_t i = 0; i < std::size (a); ++i)
                if (std::abs (a[i] - b[i]) > 1.0e-6f)
                    return true;
            return false;
        }
    };
    Snapshot readParameters() const;

    SnackVerbProcessor& processor;
    juce::AudioProcessorValueTreeState& state;

    juce::Image background, overlay;
    float layerScale = 0.0f;

    juce::Random rng { 7 };
    float noise[N] {}, noiseR[N] {};
    float erSeeds[24][2] {};
    float modeWeight[3] { 1.0f, 0.0f, 0.0f };
    float span = 2.0f, sweep = 0.0f, meter = 0.0f;
    double lastTime = 0.0;
    Snapshot lastSnapshot {};
    float quietSeconds = 0.0f;
};
} // namespace snackverb::gui
