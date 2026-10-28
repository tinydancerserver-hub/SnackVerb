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

// Accepts plain numbers in the parameter's unit, or a value with a unit suffix
// ("1.2 s", "300 ms", "2.5 kHz") so hosts and text entry round-trip the display text.
float parseWithUnits (const juce::String& text, float unitScaleForK, float unitScaleForMilli)
{
    const auto t = text.trim().toLowerCase();
    auto v = t.getFloatValue();
    if (t.endsWith ("khz"))
        v *= unitScaleForK;
    else if (t.endsWith ("ms"))
        v *= unitScaleForMilli;
    return v;
}

juce::AudioParameterFloatAttributes percent()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })
        .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
}

juce::AudioParameterFloatAttributes milliseconds()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("ms")
        .withStringFromValueFunction ([] (float v, int) {
            return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms";
        })
        .withValueFromStringFunction ([] (const juce::String& text) {
            const auto t = text.trim().toLowerCase();
            const auto v = t.getFloatValue();
            return t.endsWith ("s") && ! t.endsWith ("ms") ? v * 1000.0f : v;
        });
}

juce::AudioParameterFloatAttributes hertz()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("Hz")
        .withStringFromValueFunction ([] (float v, int) {
            return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        })
        .withValueFromStringFunction ([] (const juce::String& t) { return parseWithUnits (t, 1000.0f, 1.0f); });
}

juce::AudioParameterFloatAttributes seconds()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("s")
        .withStringFromValueFunction ([] (float v, int) {
            return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, v < 10.0f ? 2 : 1) + " s";
        })
        .withValueFromStringFunction ([] (const juce::String& t) { return parseWithUnits (t, 1.0f, 0.001f); });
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

    add<juce::AudioParameterChoice> (layout, reverseMode, "Reverse Mode (Experimental)", reverseModeChoices, 0);
    add<juce::AudioParameterBool> (layout, reverseSync, "Reverse Sync", true);
    add<juce::AudioParameterChoice> (layout, reverseDivision, "Reverse Window (Sync)", reverseDivisionChoices, 1);
    add<F> (layout, reverseWindowMs, "Reverse Window (ms)", skewedRange (50.0f, 2000.0f, 400.0f, 1.0f), 500.0f, milliseconds());
    add<juce::AudioParameterChoice> (layout, quality, "Quality", qualityChoices, 1);

    return layout;
}
} // namespace snackverb::params
