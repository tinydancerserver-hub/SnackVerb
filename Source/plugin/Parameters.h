#pragma once

#include "dsp/Engine.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Parameter IDs are part of every saved session and preset: never rename one.
// Add new parameters with a higher parameterVersion so hosts can tell them
// apart (VST3 and AU use it to order automation).
namespace sv::params
{
inline constexpr int parameterVersion = 1;
inline constexpr int toneCutsVersion = 2; // the three Tone cuts, added in 1.1
inline constexpr int pulseVersion = 3;    // Pulse, added in 1.2

namespace id
{
inline constexpr const char* flavour = "flavour";
inline constexpr const char* mix = "mix";
inline constexpr const char* size = "size";
inline constexpr const char* decay = "decay";
inline constexpr const char* preDelay = "predelay";
inline constexpr const char* preDelaySync = "predelaySync";
inline constexpr const char* preDelayNote = "predelayNote";
inline constexpr const char* bass = "bass";
inline constexpr const char* treble = "treble";
inline constexpr const char* lowCut = "lowCut";
inline constexpr const char* highCut = "highCut";
inline constexpr const char* modulation = "modulation";
inline constexpr const char* diffusion = "diffusion";
inline constexpr const char* width = "width";
inline constexpr const char* duck = "duck";
inline constexpr const char* freeze = "freeze";
inline constexpr const char* shape = "shape";
inline constexpr const char* shapeSync = "shapeSync";
inline constexpr const char* shapeNote = "shapeNote";
inline constexpr const char* shapeTime = "shapeTime";
inline constexpr const char* output = "output";

// Tone cuts 1-3: cut<n>On, cut<n>Freq, cut<n>Depth, cut<n>Q.
static_assert (dsp::numToneCuts == 3, "one set of parameter IDs per tone cut");
inline constexpr std::array<const char*, 3> cutOn { "cut1On", "cut2On", "cut3On" };
inline constexpr std::array<const char*, 3> cutFreq { "cut1Freq", "cut2Freq", "cut3Freq" };
inline constexpr std::array<const char*, 3> cutDepth { "cut1Depth", "cut2Depth", "cut3Depth" };
inline constexpr std::array<const char*, 3> cutQ { "cut1Q", "cut2Q", "cut3Q" };

// Pulse.
inline constexpr const char* pulseOn = "pulseOn";
inline constexpr const char* pulseSync = "pulseSync";
inline constexpr const char* pulseRate = "pulseRate";
inline constexpr const char* pulseFeel = "pulseFeel";
inline constexpr const char* pulseHz = "pulseHz";
inline constexpr const char* pulseDepth = "pulseDepth";
inline constexpr const char* pulseShape = "pulseShape";
inline constexpr const char* pulseOffset = "pulseOffset";
inline constexpr const char* pulseTarget = "pulseTarget";
} // namespace id

// Every automatable parameter, in display order.
inline const juce::StringArray& allIds()
{
    static const juce::StringArray ids = [] {
        juce::StringArray s { id::flavour, id::mix, id::size, id::decay, id::preDelay, id::preDelaySync,
                              id::preDelayNote, id::bass, id::treble, id::lowCut, id::highCut, id::modulation,
                              id::diffusion, id::width, id::duck, id::freeze, id::shape, id::shapeSync,
                              id::shapeNote, id::shapeTime, id::output };
        for (size_t i = 0; i < id::cutOn.size(); ++i)
            s.addArray (juce::StringArray { id::cutOn[i], id::cutFreq[i], id::cutDepth[i], id::cutQ[i] });
        s.addArray (juce::StringArray { id::pulseOn, id::pulseSync, id::pulseRate, id::pulseFeel, id::pulseHz, id::pulseDepth,
                                        id::pulseShape, id::pulseOffset, id::pulseTarget });
        return s;
    }();
    return ids;
}

// Note values, as fractions of a quarter note.
struct NoteValue
{
    const char* name;
    double quarters;
};

inline constexpr std::array<NoteValue, 10> preDelayNotes { {
    { "1/64", 1.0 / 16.0 },
    { "1/32", 1.0 / 8.0 },
    { "1/16T", 1.0 / 6.0 },
    { "1/16", 1.0 / 4.0 },
    { "1/8T", 1.0 / 3.0 },
    { "1/16D", 3.0 / 8.0 },
    { "1/8", 1.0 / 2.0 },
    { "1/4T", 2.0 / 3.0 },
    { "1/8D", 3.0 / 4.0 },
    { "1/4", 1.0 },
} };

inline constexpr std::array<NoteValue, 6> shapeNotes { {
    { "1/16", 1.0 / 4.0 },
    { "1/8", 1.0 / 2.0 },
    { "1/4", 1.0 },
    { "1/2", 2.0 },
    { "1 bar", 4.0 },
    { "2 bars", 8.0 },
} };

inline constexpr std::array<NoteValue, 7> pulseNotes { {
    { "1/16", 1.0 / 4.0 },
    { "1/8", 1.0 / 2.0 },
    { "1/4", 1.0 },
    { "1/2", 2.0 },
    { "1 bar", 4.0 },
    { "2 bars", 8.0 },
    { "4 bars", 16.0 },
} };

// Pulse feels: multiply the note length.
inline constexpr std::array<NoteValue, 3> pulseFeels { {
    { "Straight", 1.0 },
    { "Dotted", 1.5 },
    { "Triplet", 2.0 / 3.0 },
} };

inline constexpr float maxShapeSeconds = 4.0f; // longest reverse window (latency)

// Tone cut ranges and defaults (all off, so older sessions sound the same).
inline constexpr float cutMinHz = 20.0f, cutMaxHz = 20000.0f;
inline constexpr float cutMinDepthDb = -40.0f;
inline constexpr float cutMinQ = 0.5f, cutMaxQ = 16.0f;
inline constexpr std::array<float, 3> cutDefaultHz { 220.0f, 800.0f, 3200.0f };
inline constexpr std::array<float, 3> cutDefaultDepthDb { -18.0f, -12.0f, -12.0f };
inline constexpr std::array<float, 3> cutDefaultQ { 4.0f, 2.0f, 2.0f };

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Reads every parameter (plus tempo for the synced values) into engine settings.
struct Snapshot
{
    dsp::EngineSettings engine;
    float shapeSeconds = 0.5f; // resolved swell time / reverse window
};

class Reader
{
public:
    explicit Reader (juce::AudioProcessorValueTreeState& state);
    Snapshot read (double bpm) const;

private:
    std::atomic<float>* p (const char* paramId) const;

    juce::AudioProcessorValueTreeState& apvts;
    std::atomic<float> *flavour, *mix, *size, *decay, *preDelay, *preDelaySync, *preDelayNote, *bass, *treble, *lowCut,
        *highCut, *modulation, *diffusion, *width, *duck, *freeze, *shape, *shapeSync, *shapeNote, *shapeTime, *output;
    std::array<std::atomic<float>*, 3> cutOn {}, cutFreq {}, cutDepth {}, cutQ {};
    std::atomic<float> *pulseOn, *pulseSync, *pulseRate, *pulseFeel, *pulseHz, *pulseDepth, *pulseShape, *pulseOffset,
        *pulseTarget;
};
} // namespace sv::params
