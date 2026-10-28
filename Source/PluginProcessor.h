#pragma once

#include "Parameters.h"
#include "dsp/SnackVerbEngine.h"
#include "presets/PresetManager.h"

#include <juce_audio_processors/juce_audio_processors.h>

class SnackVerbProcessor final : public juce::AudioProcessor
{
public:
    SnackVerbProcessor();
    ~SnackVerbProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts; }
    snackverb::PresetManager& getPresetManager() noexcept { return presets; }
    bool isEngineIdle() const noexcept { return engine.isIdle(); }
    double getHostBpm() const noexcept { return displayBpm.load (std::memory_order_relaxed); }
    // Highest wet output peak since the last call (message thread, for the display meter).
    float consumeWetPeak() noexcept { return wetPeakHold.exchange (0.0f, std::memory_order_relaxed); }
    int getReportedLatencySamples() const noexcept { return getLatencySamples(); }

    static constexpr const char* stateTag = "SnackVerbState";
    static constexpr int stateVersion = 1;

private:
    snackverb::dsp::EngineParameters readParameters() const noexcept;

    juce::AudioProcessorValueTreeState apvts;
    snackverb::PresetManager presets { apvts };
    snackverb::dsp::SnackVerbEngine engine;

    struct RawParams
    {
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* preDelay = nullptr;
        std::atomic<float>* size = nullptr;
        std::atomic<float>* decay = nullptr;
        std::atomic<float>* damping = nullptr;
        std::atomic<float>* lowCut = nullptr;
        std::atomic<float>* highCut = nullptr;
        std::atomic<float>* width = nullptr;
        std::atomic<float>* modulation = nullptr;
        std::atomic<float>* reverseMode = nullptr;
        std::atomic<float>* reverseSync = nullptr;
        std::atomic<float>* reverseDivision = nullptr;
        std::atomic<float>* reverseWindowMs = nullptr;
        std::atomic<float>* quality = nullptr;
    } raw;

    std::vector<float> monoScratch = std::vector<float> (512, 0.0f);
    std::atomic<double> tailSeconds { 5.0 };
    double hostBpm = 120.0;
    std::atomic<double> displayBpm { 120.0 };
    std::atomic<float> wetPeakHold { 0.0f };
    bool hostPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SnackVerbProcessor)
};
