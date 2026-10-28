#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace p = snackverb::params;

SnackVerbProcessor::SnackVerbProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", p::createLayout())
{
    auto get = [this] (const char* id) {
        auto* v = apvts.getRawParameterValue (id);
        jassert (v != nullptr);
        return v;
    };
    raw.mix = get (p::mix);
    raw.preDelay = get (p::preDelay);
    raw.size = get (p::size);
    raw.decay = get (p::decay);
    raw.damping = get (p::damping);
    raw.lowCut = get (p::lowCut);
    raw.highCut = get (p::highCut);
    raw.width = get (p::width);
    raw.modulation = get (p::modulation);
    raw.reverseMode = get (p::reverseMode);
    raw.reverseSync = get (p::reverseSync);
    raw.reverseDivision = get (p::reverseDivision);
    raw.reverseWindowMs = get (p::reverseWindowMs);
    raw.quality = get (p::quality);
}

snackverb::dsp::EngineParameters SnackVerbProcessor::readParameters() const noexcept
{
    using namespace snackverb::dsp;
    constexpr auto relaxed = std::memory_order_relaxed;

    EngineParameters e;
    e.mix = raw.mix->load (relaxed) * 0.01f;
    e.preDelayMs = raw.preDelay->load (relaxed);
    e.size = raw.size->load (relaxed) * 0.01f;
    e.decaySeconds = raw.decay->load (relaxed);
    e.damping = raw.damping->load (relaxed) * 0.01f;
    e.lowCutHz = raw.lowCut->load (relaxed);
    e.highCutHz = raw.highCut->load (relaxed);
    e.width = raw.width->load (relaxed) * 0.01f;
    e.modulation = raw.modulation->load (relaxed) * 0.01f;
    e.quality = raw.quality->load (relaxed) >= 0.5f ? Quality::high : Quality::eco;
    e.reverse.mode = static_cast<ReverseMode> (juce::jlimit (0, 2, juce::roundToInt (raw.reverseMode->load (relaxed))));
    e.reverse.tempoSync = raw.reverseSync->load (relaxed) >= 0.5f;
    e.reverse.division = juce::jlimit (0, 3, juce::roundToInt (raw.reverseDivision->load (relaxed)));
    e.reverse.windowMs = raw.reverseWindowMs->load (relaxed);
    e.reverse.bpm = hostBpm;
    e.reverse.hostPlaying = hostPlaying;
    return e;
}

void SnackVerbProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParameters (readParameters());
    engine.prepare (sampleRate, samplesPerBlock);
    monoScratch.assign (static_cast<std::size_t> (juce::jmax (1, samplesPerBlock)), 0.0f);
    setLatencySamples (engine.getLatencySamples());
    tailSeconds = engine.getTailLengthSeconds();
}

void SnackVerbProcessor::reset()
{
    engine.reset();
}

bool SnackVerbProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void SnackVerbProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numIn = getTotalNumInputChannels();
    const auto numOut = getTotalNumOutputChannels();
    const auto n = buffer.getNumSamples();
    for (auto ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, n);
    if (numOut == 0 || n == 0)
        return;

    hostPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())
                hostBpm = *bpm;
            hostPlaying = pos->getIsPlaying();
        }

    engine.setParameters (readParameters());

    auto* left = buffer.getWritePointer (0);
    if (numOut >= 2)
    {
        auto* right = buffer.getWritePointer (1);
        if (numIn == 1)
            std::copy (left, left + n, right);
        engine.process (left, right, n);
    }
    else
    {
        // Mono: run the stereo engine with a duplicated channel and fold down.
        auto* right = monoScratch.data();
        const auto chunk = static_cast<int> (monoScratch.size());
        for (int offset = 0; offset < n; offset += chunk)
        {
            const auto len = std::min (chunk, n - offset);
            auto* l = left + offset;
            std::copy (l, l + len, right);
            engine.process (l, right, len);
            for (int i = 0; i < len; ++i)
                l[i] = 0.5f * (l[i] + right[i]);
        }
    }

    displayBpm.store (hostBpm, std::memory_order_relaxed);
    const auto peak = engine.getWetPeak();
    if (peak > wetPeakHold.load (std::memory_order_relaxed))
        wetPeakHold.store (peak, std::memory_order_relaxed);

    const auto latency = engine.getLatencySamples();
    if (latency != getLatencySamples())
        setLatencySamples (latency);
    tailSeconds.store (engine.getTailLengthSeconds(), std::memory_order_relaxed);
}

double SnackVerbProcessor::getTailLengthSeconds() const
{
    return tailSeconds.load (std::memory_order_relaxed);
}

juce::AudioProcessorEditor* SnackVerbProcessor::createEditor()
{
    return new SnackVerbEditor (*this);
}

void SnackVerbProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (new juce::XmlElement (stateTag));
    xml->setAttribute ("version", stateVersion);
    xml->addChildElement (state.createXml().release());
    copyXmlToBinary (*xml, destData);
}

void SnackVerbProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (stateTag))
        return;
    if (auto* params = xml->getChildByName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*params));
        presets.markCurrentAsClean();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SnackVerbProcessor();
}
