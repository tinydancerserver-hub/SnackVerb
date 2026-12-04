// CPU benchmark: cost of one SnackVerb instance as a percentage of one core,
// at 48 kHz with 128-sample blocks, for each flavour and Shape mode.
//
//   SnackVerbBenchmark [seconds-of-audio] [max-percent]
//
// Exits non-zero if any case is above max-percent (default 3).

#include "plugin/PluginProcessor.h"

#include <juce_events/juce_events.h>

#include <chrono>
#include <cstdio>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;
    const double seconds = argc > 1 ? std::atof (argv[1]) : 10.0;
    // Budget per instance, in % of one core. Reverse adds a stereo convolution
    // with a window-length IR on top of the tank, so it gets twice the budget.
    const double limit = argc > 2 ? std::atof (argv[2]) : 3.0;
    constexpr double rate = 48000.0;
    constexpr int block = 128;

    const char* shapes[] = { "Off", "Swell", "Reverse (1/4 @ 120)" };
    bool ok = true;
    std::printf ("%-10s %-22s %8s\n", "Flavour", "Shape", "% core");

    for (int flavour = 0; flavour < sv::dsp::numFlavours; ++flavour)
        for (int shape = 0; shape < 3; ++shape)
        {
            sv::SnackVerbProcessor p;
            auto set = [&] (const char* id, float v) {
                auto* param = p.getState().getParameter (id);
                param->setValueNotifyingHost (param->convertTo0to1 (v));
            };
            set (sv::params::id::flavour, float (flavour));
            set (sv::params::id::shape, float (shape));
            set (sv::params::id::decay, 3.0f);
            p.prepareToPlay (rate, block);

            juce::AudioBuffer<float> buffer (2, block);
            juce::MidiBuffer midi;
            juce::Random r (1);

            // Warm up (and let Reverse render its impulse response).
            for (int i = 0; i < int (rate / block); ++i)
            {
                buffer.clear();
                p.processBlock (buffer, midi);
            }
            if (shape == 2)
                for (int tries = 0; tries < 2000 && ! p.isReverseReady(); ++tries)
                {
                    juce::Thread::sleep (2);
                    p.processBlock (buffer, midi);
                }

            const int blocks = int (seconds * rate / block);
            double elapsed = 0.0;
            for (int b = 0; b < blocks; ++b)
            {
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < block; ++i)
                        buffer.setSample (ch, i, (r.nextFloat() - 0.5f) * 0.5f);
                const auto t0 = std::chrono::steady_clock::now();
                p.processBlock (buffer, midi);
                elapsed += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            }
            const double percent = 100.0 * elapsed / (blocks * block / rate);
            const bool pass = percent < (shape == 2 ? limit * 2.0 : limit);
            ok = ok && pass;
            std::printf ("%-10s %-22s %7.2f%s\n", std::string (sv::dsp::flavourInfo[size_t (flavour)].name).c_str(), shapes[shape],
                         percent, pass ? "" : "  <-- over limit");
        }
    return ok ? 0 : 1;
}
