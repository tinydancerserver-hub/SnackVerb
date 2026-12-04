#include "PluginProcessor.h"

#include "gui/PluginEditor.h"

namespace sv
{
namespace
{
constexpr double defaultBpm = 120.0;

int windowSamplesFor (float seconds, double sampleRate)
{
    return juce::jmax (1, juce::roundToInt (double (seconds) * sampleRate));
}
} // namespace

SnackVerbProcessor::SnackVerbProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SnackVerb", params::createLayout()),
      reader (apvts),
      presets (apvts)
{
    shapeParam = apvts.getRawParameterValue (params::id::shape);
    shapeSyncParam = apvts.getRawParameterValue (params::id::shapeSync);
    shapeNoteParam = apvts.getRawParameterValue (params::id::shapeNote);
    shapeTimeParam = apvts.getRawParameterValue (params::id::shapeTime);
}

SnackVerbProcessor::~SnackVerbProcessor()
{
    cancelPendingUpdate();
}

bool SnackVerbProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    // Mono in / stereo out is fine too: a mono source into a stereo reverb.
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void SnackVerbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxBlock = juce::jmax (1, samplesPerBlock);
    currentSampleRate.store (sampleRate);
    monoRight.assign (size_t (maxBlock), 0.0f);
    wetL.assign (size_t (maxBlock), 0.0f);
    wetR.assign (size_t (maxBlock), 0.0f);

    // Use the last tempo the host reported, not a fixed default. With Shape
    // Sync on, the reverse window (= latency) depends on the tempo: starting
    // from 120 BPM in a session at another tempo changed the latency on the
    // first block, hosts that restart the plug-in on a latency change called
    // prepareToPlay() again, which went back to 120 BPM, and so on: Reverse
    // never got to finish rendering its impulse response (issue #3).
    const auto snapshot = reader.read (hostBpm.load());
    lastSettings = snapshot.engine;
    haveSettings = true;
    engine.setSettings (snapshot.engine);
    engine.prepare (float (sampleRate), maxBlock);
    reverse.prepare (sampleRate, maxBlock, windowSamplesFor (params::maxShapeSeconds, sampleRate) + 1);

    lockedWindow = windowSamplesFor (snapshot.shapeSeconds, sampleRate);
    tempoSeen = false;
    lastShapeParams = { shapeParam->load(), shapeSyncParam->load(), shapeNoteParam->load(), shapeTimeParam->load() };

    switchFade.reset (float (sampleRate), 0.005f);
    switchFade.snap (1.0f);
    switching = false;
    applyActiveMode (snapshot.engine.shape == dsp::ShapeMode::reverse, lockedWindow);

    // Latency set here is picked up by the host along with prepareToPlay.
    setLatencySamples (reportedLatency.load());
    tailSeconds.store (engine.tailSeconds() + (activeReverse ? double (activeWindow) / sampleRate : 0.0));
}

void SnackVerbProcessor::applyActiveMode (bool reverseOn, int window)
{
    activeReverse = reverseOn;
    activeWindow = reverseOn ? window : 0;
    reverse.setWindowSamples (activeWindow);
    reverse.resetWet();
    engine.reset();
    reportedLatency.store (activeWindow);
}

void SnackVerbProcessor::handleAsyncUpdate()
{
    setLatencySamples (reportedLatency.load());
}

void SnackVerbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();
    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);
    if (numOut == 0 || numSamples == 0)
        return;

    double bpm = defaultBpm;
    bool playing = false;
    std::optional<double> ppq;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
        {
            if (const auto b = pos->getBpm())
                bpm = *b;
            playing = pos->getIsPlaying();
            if (const auto q = pos->getPpqPosition())
                ppq = *q;
        }
    hostBpm.store (bpm, std::memory_order_relaxed);

    // Mono input to stereo output: copy the input to the right channel first.
    if (numIn == 1 && numOut > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    auto* left = buffer.getWritePointer (0);
    const bool stereo = numOut > 1;

    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, numSamples - start);
        float* l = left + start;
        float* r = stereo ? buffer.getWritePointer (1) + start : monoRight.data();
        if (! stereo)
            std::copy (l, l + n, r);

        // Pulse follows the song position while the host plays.
        const auto quarters = playing && ppq ? std::optional<double> (*ppq + double (start) * bpm / 60.0 / currentSampleRate.load())
                                             : std::nullopt;
        processChunk (l, r, n, bpm, playing, quarters);

        if (! stereo)
            for (int i = 0; i < n; ++i)
                l[i] = 0.5f * (l[i] + r[i]);
    }
}

void SnackVerbProcessor::processChunk (float* left, float* right, int numSamples, double bpm, bool playing,
                                       std::optional<double> quarters)
{
    const auto sampleRate = currentSampleRate.load (std::memory_order_relaxed);
    const auto snapshot = reader.read (bpm);

    // Reverse window (= latency). While the transport runs, a tempo change
    // doesn't move it (latency changes mid-playback upset hosts); it's picked
    // up when the transport stops, or right away if a Shape control changes.
    // The first block after prepareToPlay() always takes the host's tempo:
    // until then the window was only a guess.
    const std::array<float, 4> shapeNow { shapeParam->load(), shapeSyncParam->load(), shapeNoteParam->load(), shapeTimeParam->load() };
    const bool shapeChanged = shapeNow != lastShapeParams;
    lastShapeParams = shapeNow;
    if (! playing || shapeChanged || ! tempoSeen)
        lockedWindow = windowSamplesFor (snapshot.shapeSeconds, sampleRate);
    tempoSeen = true;

    const bool wantReverse = snapshot.engine.shape == dsp::ShapeMode::reverse;
    const int wantWindow = wantReverse ? lockedWindow : 0;
    if (! switching && (wantReverse != activeReverse || wantWindow != activeWindow))
    {
        switching = true;
        switchFade.setTarget (0.0f);
    }
    if (switching && juce::exactlyEqual (switchFade.getCurrent(), 0.0f) && ! switchFade.isSmoothing())
    {
        applyActiveMode (wantReverse, wantWindow);
        triggerAsyncUpdate();
        switching = false;
        switchFade.setTarget (1.0f);
    }

    auto settings = snapshot.engine;
    if (activeReverse)
        settings.shape = dsp::ShapeMode::reverse;
    else if (settings.shape == dsp::ShapeMode::reverse)
        settings.shape = dsp::ShapeMode::off; // still fading out of / into Reverse
    if (! haveSettings || ! (settings == lastSettings))
    {
        engine.setSettings (settings);
        lastSettings = settings;
        haveSettings = true;
    }

    // Pulse's clock. The song position is that of this block's input; the
    // output we write is `activeWindow` samples (the reported latency) older,
    // and that's what the host lines up with the grid, so Pulse runs that
    // far behind.
    const double quartersPerSecond = juce::jlimit (20.0, 999.0, bpm) / 60.0;
    if (quarters)
        quarters = *quarters - double (activeWindow) / sampleRate * quartersPerSecond;
    engine.setClock (quarters, quartersPerSecond);

    float inPeak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
        inPeak = juce::jmax (inPeak, std::abs (left[i]), std::abs (right[i]));

    if (activeReverse)
    {
        reverse.request (settings.core, activeWindow);
        reverse.process (left, right, wetL.data(), wetR.data(), numSamples);
        engine.process (left, right, numSamples, wetL.data(), wetR.data());
        reverseReady.store (reverse.isReady(), std::memory_order_relaxed);
    }
    else
    {
        reverse.trackDry (left, right, numSamples);
        engine.process (left, right, numSamples);
    }

    if (switching || switchFade.isSmoothing())
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = switchFade.next();
            left[i] *= g;
            right[i] *= g;
        }

    // Editor feeds.
    const float* wl = engine.lastWetLeft();
    const float* wr = engine.lastWetRight();
    float wetPeak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
        wetPeak = juce::jmax (wetPeak, std::abs (wl[i]), std::abs (wr[i]));
    analyser.push (wl, wr, numSamples);
    analyser.setLevels (inPeak, wetPeak);
    analyser.swellProgress.store (engine.swellProgress(), std::memory_order_relaxed);
    analyser.idle.store (engine.isIdle(), std::memory_order_relaxed);
    analyser.pulseQuarters.store (engine.getPulse().getPosition(), std::memory_order_relaxed);
    analyser.pulseCycles.store (engine.getPulse().getCycles(), std::memory_order_relaxed);

    tailSeconds.store (engine.tailSeconds() + double (activeWindow) / sampleRate, std::memory_order_relaxed);
}

//==============================================================================
juce::AudioProcessorEditor* SnackVerbProcessor::createEditor()
{
    return new SnackVerbEditor (*this);
}

void SnackVerbProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", presets.getCurrentName(), nullptr);
    state.setProperty ("mixLock", presets.isMixLocked(), nullptr);
    state.setProperty ("editorScale", editorScale, nullptr);
    state.setProperty (stateVersionKey, SNACKVERB_VERSION, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SnackVerbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);

    // A session saved by an older version may lack newer parameters: give
    // them their defaults explicitly rather than keeping whatever was set.
    for (const auto& id : params::allIds())
    {
        if (tree.getChildWithProperty ("id", id).isValid())
            continue;
        if (auto* p = apvts.getParameter (id))
        {
            juce::ValueTree child ("PARAM");
            child.setProperty ("id", id, nullptr);
            child.setProperty ("value", p->convertFrom0to1 (p->getDefaultValue()), nullptr);
            tree.appendChild (child, nullptr);
        }
    }

    apvts.replaceState (tree);
    presets.setMixLock (bool (tree.getProperty ("mixLock", false)));
    editorScale = juce::jlimit (0.75f, 2.0f, float (double (tree.getProperty ("editorScale", 1.0))));
    presets.restoreCurrent (tree.getProperty ("preset", "").toString());
}
} // namespace sv

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new sv::SnackVerbProcessor();
}
