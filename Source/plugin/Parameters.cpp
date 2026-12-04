#include "Parameters.h"

namespace sv::params
{
namespace
{
using Range = juce::NormalisableRange<float>;
using Float = juce::AudioParameterFloat;
using Attributes = juce::AudioParameterFloatAttributes;

Range skewed (float lo, float hi, float centre, float step = 0.0f)
{
    Range r { lo, hi, step };
    r.setSkewForCentre (centre);
    return r;
}

// Text-to-value parsers accept what the value-to-text functions print, plus
// plain numbers, so typing into a host's parameter field round-trips.
float parseNumber (const juce::String& text) { return text.retainCharacters ("0123456789.-+eE").getFloatValue(); }

Attributes percent()
{
    return Attributes()
        .withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })
        .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); });
}

Attributes seconds()
{
    return Attributes()
        .withLabel ("s")
        .withStringFromValueFunction ([] (float v, int) {
            if (v < 1.0f)
                return juce::String (juce::roundToInt (v * 1000.0f)) + " ms";
            return juce::String (v, v < 10.0f ? 2 : 1) + " s";
        })
        .withValueFromStringFunction ([] (const juce::String& t) {
            const auto v = parseNumber (t);
            return t.trim().endsWithIgnoreCase ("ms") ? v * 0.001f : v;
        });
}

Attributes milliseconds()
{
    return Attributes()
        .withLabel ("ms")
        .withStringFromValueFunction ([] (float v, int) {
            if (v >= 1000.0f)
                return juce::String (v / 1000.0f, 2) + " s";
            return juce::String (v < 10.0f ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " ms";
        })
        .withValueFromStringFunction ([] (const juce::String& t) {
            const auto s = t.trim().toLowerCase();
            const auto v = parseNumber (s);
            return (s.endsWith ("s") && ! s.endsWith ("ms")) ? v * 1000.0f : v;
        });
}

Attributes hertz()
{
    return Attributes()
        .withLabel ("Hz")
        .withStringFromValueFunction ([] (float v, int) {
            if (v >= 1000.0f)
                return juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz";
            return juce::String (juce::roundToInt (v)) + " Hz";
        })
        .withValueFromStringFunction ([] (const juce::String& t) {
            const auto v = parseNumber (t);
            return t.trim().endsWithIgnoreCase ("khz") || t.trim().endsWithIgnoreCase ("k") ? v * 1000.0f : v;
        });
}

Attributes multiplier()
{
    return Attributes()
        .withLabel ("x")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + "x"; })
        .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); });
}

Attributes decibels()
{
    return Attributes()
        .withLabel ("dB")
        .withStringFromValueFunction ([] (float v, int) {
            return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB";
        })
        .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); });
}

template <typename Param, typename... Args>
void addVersioned (juce::AudioProcessorValueTreeState::ParameterLayout& layout, int version, const char* paramId, Args&&... args)
{
    layout.add (std::make_unique<Param> (juce::ParameterID { paramId, version }, std::forward<Args> (args)...));
}

template <typename Param, typename... Args>
void add (juce::AudioProcessorValueTreeState::ParameterLayout& layout, const char* paramId, Args&&... args)
{
    addVersioned<Param> (layout, parameterVersion, paramId, std::forward<Args> (args)...);
}

Attributes degrees()
{
    return Attributes()
        .withLabel ("deg")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")); })
        .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); });
}

Attributes quality()
{
    return Attributes()
        .withLabel ("Q")
        .withStringFromValueFunction ([] (float v, int) { return "Q " + juce::String (v, v < 10.0f ? 2 : 1); })
        .withValueFromStringFunction ([] (const juce::String& t) { return parseNumber (t); });
}

template <size_t N>
juce::StringArray names (const std::array<NoteValue, N>& notes)
{
    juce::StringArray s;
    for (const auto& n : notes)
        s.add (n.name);
    return s;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    juce::StringArray flavourNames;
    for (const auto& f : dsp::flavourInfo)
        flavourNames.add (juce::String (f.name.data(), f.name.size()));

    add<juce::AudioParameterChoice> (layout, id::flavour, "Flavour", flavourNames, int (dsp::Flavour::chewy));
    add<Float> (layout, id::mix, "Mix", Range { 0.0f, 100.0f, 0.1f }, 30.0f, percent());
    add<Float> (layout, id::size, "Size", Range { 0.0f, 100.0f, 0.1f }, 50.0f, percent());
    add<Float> (layout, id::decay, "Decay", skewed (0.2f, 30.0f, 3.0f, 0.01f), 2.5f, seconds());
    add<Float> (layout, id::preDelay, "Pre-delay", skewed (0.0f, 500.0f, 60.0f, 0.1f), 10.0f, milliseconds());
    add<juce::AudioParameterBool> (layout, id::preDelaySync, "Pre-delay Sync", false);
    add<juce::AudioParameterChoice> (layout, id::preDelayNote, "Pre-delay Note", names (preDelayNotes), 3);
    add<Float> (layout, id::bass, "Bass Decay", skewed (0.5f, 2.0f, 1.0f, 0.01f), 1.0f, multiplier());
    add<Float> (layout, id::treble, "Treble Decay", Range { 0.1f, 1.0f, 0.01f }, 0.6f, multiplier());
    add<Float> (layout, id::lowCut, "Low Cut", skewed (20.0f, 1000.0f, 150.0f, 1.0f), 80.0f, hertz());
    add<Float> (layout, id::highCut, "High Cut", skewed (1000.0f, 20000.0f, 6000.0f, 1.0f), 14000.0f, hertz());
    add<Float> (layout, id::modulation, "Modulation", Range { 0.0f, 100.0f, 0.1f }, 30.0f, percent());
    add<Float> (layout, id::diffusion, "Diffusion", Range { 0.0f, 100.0f, 0.1f }, 75.0f, percent());
    add<Float> (layout, id::width, "Width", Range { 0.0f, 200.0f, 0.1f }, 100.0f, percent());
    add<Float> (layout, id::duck, "Duck", Range { 0.0f, 100.0f, 0.1f }, 0.0f, percent());
    add<juce::AudioParameterBool> (layout, id::freeze, "Freeze", false);
    add<juce::AudioParameterChoice> (layout, id::shape, "Shape", juce::StringArray { "Off", "Swell", "Reverse" }, 0);
    add<juce::AudioParameterBool> (layout, id::shapeSync, "Shape Sync", true);
    add<juce::AudioParameterChoice> (layout, id::shapeNote, "Shape Note", names (shapeNotes), 2);
    add<Float> (layout, id::shapeTime, "Shape Time", skewed (50.0f, 4000.0f, 500.0f, 1.0f), 500.0f, milliseconds());
    add<Float> (layout, id::output, "Output", Range { -24.0f, 12.0f, 0.1f }, 0.0f, decibels());

    for (size_t i = 0; i < id::cutOn.size(); ++i)
    {
        const auto name = "Cut " + juce::String (int (i) + 1);
        addVersioned<juce::AudioParameterBool> (layout, toneCutsVersion, id::cutOn[i], name, false);
        addVersioned<Float> (layout, toneCutsVersion, id::cutFreq[i], name + " Freq",
                             skewed (cutMinHz, cutMaxHz, 632.0f, 1.0f), cutDefaultHz[i], hertz());
        addVersioned<Float> (layout, toneCutsVersion, id::cutDepth[i], name + " Depth",
                             Range { cutMinDepthDb, 0.0f, 0.1f }, cutDefaultDepthDb[i], decibels());
        addVersioned<Float> (layout, toneCutsVersion, id::cutQ[i], name + " Q",
                             skewed (cutMinQ, cutMaxQ, 2.83f, 0.01f), cutDefaultQ[i], quality());
    }

    juce::StringArray shapeNames, targetNames;
    for (auto n : dsp::pulseShapeNames)
        shapeNames.add (juce::String (n.data(), n.size()));
    for (auto n : dsp::pulseTargetNames)
        targetNames.add (juce::String (n.data(), n.size()));
    const auto v = pulseVersion;
    addVersioned<juce::AudioParameterBool> (layout, v, id::pulseOn, "Pulse", false);
    addVersioned<juce::AudioParameterBool> (layout, v, id::pulseSync, "Pulse Sync", true);
    addVersioned<juce::AudioParameterChoice> (layout, v, id::pulseRate, "Pulse Rate", names (pulseNotes), 2);
    addVersioned<juce::AudioParameterChoice> (layout, v, id::pulseFeel, "Pulse Feel", names (pulseFeels), 0);
    addVersioned<Float> (layout, v, id::pulseHz, "Pulse Rate Hz", skewed (0.05f, 20.0f, 2.0f, 0.01f), 2.0f, hertz());
    addVersioned<Float> (layout, v, id::pulseDepth, "Pulse Depth", Range { 0.0f, 100.0f, 0.1f }, 70.0f, percent());
    addVersioned<juce::AudioParameterChoice> (layout, v, id::pulseShape, "Pulse Shape", shapeNames, int (dsp::PulseShape::pump));
    addVersioned<Float> (layout, v, id::pulseOffset, "Pulse Offset", Range { 0.0f, 360.0f, 1.0f }, 0.0f, degrees());
    addVersioned<juce::AudioParameterChoice> (layout, v, id::pulseTarget, "Pulse Target", targetNames, int (dsp::PulseTarget::level));

    return layout;
}

//==============================================================================
Reader::Reader (juce::AudioProcessorValueTreeState& state)
    : apvts (state),
      flavour (p (id::flavour)), mix (p (id::mix)), size (p (id::size)), decay (p (id::decay)), preDelay (p (id::preDelay)),
      preDelaySync (p (id::preDelaySync)), preDelayNote (p (id::preDelayNote)), bass (p (id::bass)), treble (p (id::treble)),
      lowCut (p (id::lowCut)), highCut (p (id::highCut)), modulation (p (id::modulation)), diffusion (p (id::diffusion)),
      width (p (id::width)), duck (p (id::duck)), freeze (p (id::freeze)), shape (p (id::shape)), shapeSync (p (id::shapeSync)),
      shapeNote (p (id::shapeNote)), shapeTime (p (id::shapeTime)), output (p (id::output))
{
    for (size_t i = 0; i < cutOn.size(); ++i)
    {
        cutOn[i] = p (id::cutOn[i]);
        cutFreq[i] = p (id::cutFreq[i]);
        cutDepth[i] = p (id::cutDepth[i]);
        cutQ[i] = p (id::cutQ[i]);
    }
    pulseOn = p (id::pulseOn);
    pulseSync = p (id::pulseSync);
    pulseRate = p (id::pulseRate);
    pulseFeel = p (id::pulseFeel);
    pulseHz = p (id::pulseHz);
    pulseDepth = p (id::pulseDepth);
    pulseShape = p (id::pulseShape);
    pulseOffset = p (id::pulseOffset);
    pulseTarget = p (id::pulseTarget);
}

std::atomic<float>* Reader::p (const char* paramId) const
{
    auto* v = apvts.getRawParameterValue (paramId);
    jassert (v != nullptr);
    return v;
}

Snapshot Reader::read (double bpm) const
{
    const auto load = [] (const std::atomic<float>* a) { return a->load (std::memory_order_relaxed); };
    const double quarterSeconds = 60.0 / juce::jlimit (20.0, 999.0, bpm);

    Snapshot s;
    auto& e = s.engine;
    auto& c = e.core;

    c.flavour = dsp::Flavour (juce::jlimit (0, dsp::numFlavours - 1, juce::roundToInt (load (flavour))));
    c.size = load (size) * 0.01f;
    c.rt60 = load (decay);
    c.bassMultiplier = load (bass);
    c.trebleMultiplier = load (treble);
    c.modulation = load (modulation) * 0.01f;
    c.diffusion = load (diffusion) * 0.01f;
    c.freeze = load (freeze) >= 0.5f;

    if (load (preDelaySync) >= 0.5f)
    {
        const auto i = size_t (juce::jlimit (0, int (preDelayNotes.size()) - 1, juce::roundToInt (load (preDelayNote))));
        c.preDelaySeconds = float (preDelayNotes[i].quarters * quarterSeconds);
    }
    else
    {
        c.preDelaySeconds = load (preDelay) * 0.001f;
    }
    c.preDelaySeconds = juce::jmin (c.preDelaySeconds, dsp::ReverbCore::maxPreDelaySeconds);

    e.mix = load (mix) * 0.01f;
    e.outputDb = load (output);
    e.lowCutHz = load (lowCut);
    e.highCutHz = load (highCut);
    for (size_t i = 0; i < e.cuts.size(); ++i)
    {
        auto& cut = e.cuts[i];
        cut.on = load (cutOn[i]) >= 0.5f;
        cut.hz = load (cutFreq[i]);
        cut.depthDb = load (cutDepth[i]);
        cut.q = load (cutQ[i]);
    }
    e.width = load (width) * 0.01f;
    e.duck = load (duck) * 0.01f;
    e.shape = dsp::ShapeMode (juce::jlimit (0, 2, juce::roundToInt (load (shape))));

    if (load (shapeSync) >= 0.5f)
    {
        const auto i = size_t (juce::jlimit (0, int (shapeNotes.size()) - 1, juce::roundToInt (load (shapeNote))));
        s.shapeSeconds = float (shapeNotes[i].quarters * quarterSeconds);
    }
    else
    {
        s.shapeSeconds = load (shapeTime) * 0.001f;
    }
    s.shapeSeconds = juce::jlimit (0.05f, maxShapeSeconds, s.shapeSeconds);

    auto& pulse = e.pulse;
    const auto index = [&] (const std::atomic<float>* a, int count) { return juce::jlimit (0, count - 1, juce::roundToInt (load (a))); };
    pulse.on = load (pulseOn) >= 0.5f;
    pulse.sync = load (pulseSync) >= 0.5f;
    pulse.cycleQuarters = pulseNotes[size_t (index (pulseRate, int (pulseNotes.size())))].quarters
                          * pulseFeels[size_t (index (pulseFeel, int (pulseFeels.size())))].quarters;
    pulse.rateHz = load (pulseHz);
    pulse.depth = load (pulseDepth) * 0.01f;
    pulse.shape = dsp::PulseShape (index (pulseShape, int (dsp::pulseShapeNames.size())));
    pulse.offset = load (pulseOffset) / 360.0f;
    pulse.target = dsp::PulseTarget (index (pulseTarget, int (dsp::pulseTargetNames.size())));
    e.shapeSeconds = s.shapeSeconds;
    return s;
}
} // namespace sv::params
