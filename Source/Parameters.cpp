#include "Parameters.h"

namespace snackverb::params
{
namespace
{
using Range = juce::NormalisableRange<float>;

Range skewedRange (float min, float max, float centre, float interval = 0.0f)
{
    Range r { min, max, interval };
    r.setSkewForCentre (centre);
    return r;
}

juce::AudioParameterFloatAttributes percent()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; });
}

juce::AudioParameterFloatAttributes milliseconds()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("ms")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + " ms"; });
}

juce::AudioParameterFloatAttributes hertz()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("Hz")
        .withStringFromValueFunction ([] (float v, int) {
            return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        });
}

juce::AudioParameterFloatAttributes seconds()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("s")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " s"; });
}

template <typename Param, typename... Args>
void add (juce::AudioProcessorValueTreeState::ParameterLayout& layout, const char* id, Args&&... args)
{
    layout.add (std::make_unique<Param> (juce::ParameterID { id, parameterVersion }, std::forward<Args> (args)...));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    using F = juce::AudioParameterFloat;

    add<F> (layout, mix, "Mix", Range { 0.0f, 100.0f, 0.1f }, 30.0f, percent());
    add<F> (layout, preDelay, "Pre-delay", skewedRange (0.0f, 250.0f, 40.0f, 0.1f), 12.0f, milliseconds());
    add<F> (layout, size, "Size", Range { 0.0f, 100.0f, 0.1f }, 55.0f, percent());
    add<F> (layout, decay, "Decay", skewedRange (0.1f, 20.0f, 2.5f, 0.01f), 2.4f, seconds());
    add<F> (layout, damping, "Damping", Range { 0.0f, 100.0f, 0.1f }, 40.0f, percent());
    add<F> (layout, lowCut, "Low Cut", skewedRange (20.0f, 1000.0f, 150.0f, 1.0f), 80.0f, hertz());
    add<F> (layout, highCut, "High Cut", skewedRange (1000.0f, 20000.0f, 6000.0f, 1.0f), 12000.0f, hertz());
    add<F> (layout, width, "Width", Range { 0.0f, 150.0f, 0.1f }, 100.0f, percent());
    add<F> (layout, modulation, "Modulation", Range { 0.0f, 100.0f, 0.1f }, 25.0f, percent());

    add<juce::AudioParameterChoice> (layout, reverseMode, "Reverse Mode", reverseModeChoices, 0);
    add<juce::AudioParameterBool> (layout, reverseSync, "Reverse Sync", true);
    add<juce::AudioParameterChoice> (layout, reverseDivision, "Reverse Window (Sync)", reverseDivisionChoices, 1);
    add<F> (layout, reverseWindowMs, "Reverse Window (ms)", skewedRange (50.0f, 2000.0f, 400.0f, 1.0f), 500.0f, milliseconds());
    add<juce::AudioParameterChoice> (layout, quality, "Quality", qualityChoices, 1);

    return layout;
}
} // namespace snackverb::params
