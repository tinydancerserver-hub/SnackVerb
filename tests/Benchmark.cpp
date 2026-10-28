// CPU benchmark: per-instance cost of SnackVerb at 48 kHz with 128-sample blocks.
// Usage: SnackVerbBenchmark [seconds-of-audio-per-case]

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

namespace p = snackverb::params;

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 128;
constexpr double kTargetPercent = 1.0;

void set (SnackVerbProcessor& proc, const char* id, float plain)
{
    auto* param = proc.getValueTreeState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (plain));
}

struct Result
{
    double meanPercent, p99Percent, nsPerBlock;
};

Result run (const std::function<void (SnackVerbProcessor&)>& configure, bool silentInput, double seconds)
{
    SnackVerbProcessor proc;
    configure (proc);
    proc.prepareToPlay (kSampleRate, kBlock);

    juce::AudioBuffer<float> buffer (2, kBlock);
    juce::MidiBuffer midi;
    juce::Random rng (1234);
    const auto blocks = static_cast<int> (seconds * kSampleRate / kBlock);

    std::vector<double> times;
    times.reserve (static_cast<std::size_t> (blocks));
    const double blockSeconds = kBlock / kSampleRate;

    // Warm-up so caches and the tail are in steady state.
    for (int b = -200; b < blocks; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            for (int i = 0; i < kBlock; ++i)
                d[i] = silentInput ? 0.0f : (rng.nextFloat() - 0.5f) * 0.5f;
        }
        const auto t0 = std::chrono::steady_clock::now();
        proc.processBlock (buffer, midi);
        const auto t1 = std::chrono::steady_clock::now();
        if (b >= 0)
            times.push_back (std::chrono::duration<double> (t1 - t0).count());
    }

    double total = 0.0;
    for (auto t : times)
        total += t;
    std::sort (times.begin(), times.end());
    const auto mean = total / static_cast<double> (times.size());
    const auto p99 = times[static_cast<std::size_t> (0.99 * static_cast<double> (times.size() - 1))];
    return { 100.0 * mean / blockSeconds, 100.0 * p99 / blockSeconds, mean * 1.0e9 };
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double seconds = argc > 1 ? std::atof (argv[1]) : 30.0;

    struct Case
    {
        const char* name;
        std::function<void (SnackVerbProcessor&)> configure;
        bool silent;
    };

    const std::vector<Case> cases {
        { "High, defaults", [] (SnackVerbProcessor&) {}, false },
        { "High, size 100 / decay 20 s / mod 100", [] (SnackVerbProcessor& pr) {
              set (pr, p::size, 100.0f);
              set (pr, p::decay, 20.0f);
              set (pr, p::modulation, 100.0f);
          }, false },
        { "Eco, defaults", [] (SnackVerbProcessor& pr) { set (pr, p::quality, 0.0f); }, false },
        { "High, Swell (1/4 @ 120 BPM)", [] (SnackVerbProcessor& pr) { set (pr, p::reverseMode, 1.0f); }, false },
        { "High, True Reverse (1/4 @ 120 BPM)", [] (SnackVerbProcessor& pr) { set (pr, p::reverseMode, 2.0f); }, false },
        { "High, True Reverse (1 bar @ 120 BPM)", [] (SnackVerbProcessor& pr) {
              set (pr, p::reverseMode, 2.0f);
              set (pr, p::reverseDivision, 3.0f);
          }, false },
        { "Eco, True Reverse (1/4 @ 120 BPM)", [] (SnackVerbProcessor& pr) {
              set (pr, p::quality, 0.0f);
              set (pr, p::reverseMode, 2.0f);
          }, false },
        { "High, silent input (idle)", [] (SnackVerbProcessor&) {}, true },
        { "High, True Reverse, silent input (idle)", [] (SnackVerbProcessor& pr) { set (pr, p::reverseMode, 2.0f); }, true },
    };

    std::printf ("SnackVerb CPU benchmark: %.0f Hz, %d-sample blocks, stereo, %.0f s of audio per case\n",
                 kSampleRate, kBlock, seconds);
    std::printf ("%-42s %12s %12s %14s\n", "case", "mean % core", "p99 % core", "ns / block");

    bool withinTarget = true;
    for (const auto& c : cases)
    {
        const auto r = run (c.configure, c.silent, seconds);
        std::printf ("%-42s %11.3f%% %11.3f%% %14.0f\n", c.name, r.meanPercent, r.p99Percent, r.nsPerBlock);
        withinTarget = withinTarget && r.meanPercent < kTargetPercent;
    }
    std::printf ("Target: under %.1f%% of one core per instance -> %s\n", kTargetPercent, withinTarget ? "PASS" : "FAIL");

    // Editor display: software-render the animated scope (what its 30 Hz timer
    // repaints) at 100 % and 200 %, including the faceplate behind it.
    std::printf ("\nEditor display render (software renderer, %d Hz timer)\n", snackverb::gui::ScopeDisplay::kFrameRateHz);
    for (auto mode : { 0.0f, 2.0f })
    {
        for (auto scale : { 1.0f, 2.0f })
        {
            SnackVerbProcessor proc;
            set (proc, p::reverseMode, mode);
            auto editor = std::unique_ptr<SnackVerbEditor> (dynamic_cast<SnackVerbEditor*> (proc.createEditor()));
            editor->setUiScale (scale);
            auto& scope = editor->getFaceplate().getScope();
            const auto area = editor->getLocalArea (&scope, scope.getLocalBounds());
            juce::Image frame (juce::Image::RGB, area.getWidth(), area.getHeight(), true);
            constexpr int frames = 120;
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < frames; ++i)
            {
                scope.advance (1.0f / snackverb::gui::ScopeDisplay::kFrameRateHz);
                juce::Graphics g (frame);
                g.addTransform (juce::AffineTransform::scale (scale));
                scope.paintEntireComponent (g, true);
            }
            const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / frames;
            std::printf ("%-28s %3.0f %%  %7.2f ms / frame  %6.2f%% core\n", mode > 0.5f ? "True Reverse" : "Off (tail)", scale * 100.0f, ms,
                         ms * snackverb::gui::ScopeDisplay::kFrameRateHz / 10.0);
        }
    }
    return withinTarget ? 0 : 1;
}
