#pragma once

#include "Analyser.h"
#include "Parameters.h"
#include "PresetManager.h"
#include "ReverseEngine.h"
#include "dsp/Engine.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sv
{
class SnackVerbProcessor final : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    SnackVerbProcessor();
    ~SnackVerbProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SnackVerb"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds.load(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::AudioProcessorValueTreeState& getState() noexcept { return apvts; }
    PresetManager& getPresets() noexcept { return presets; }
    Analyser& getAnalyser() noexcept { return analyser; }

    bool isMixLocked() const noexcept { return presets.isMixLocked(); }
    void setMixLocked (bool locked) { presets.setMixLock (locked); }

    // Editor zoom, saved with the session.
    float getEditorScale() const noexcept { return editorScale; }
    void setEditorScale (float s) noexcept { editorScale = s; }

    // Reverse status for the editor.
    int getReverseWindowSamples() const noexcept { return reportedLatency.load(); }
    bool isReverseReady() const noexcept { return reverseReady.load(); }
    double getCurrentSampleRate() const noexcept { return currentSampleRate.load(); }
    double getHostBpm() const noexcept { return hostBpm.load(); }

    static constexpr const char* stateVersionKey = "snackverbVersion";

private:
    void processChunk (float* left, float* right, int numSamples, double bpm, bool playing, std::optional<double> quarters);
    void handleAsyncUpdate() override;
    void applyActiveMode (bool reverse, int window);

    juce::AudioProcessorValueTreeState apvts;
    params::Reader reader;
    PresetManager presets;
    Analyser analyser;

    dsp::Engine engine;
    ReverseEngine reverse;
    dsp::EngineSettings lastSettings;
    bool haveSettings = false;

    std::vector<float> monoRight, wetL, wetR;
    int maxBlock = 0;
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<double> hostBpm { 120.0 };

    // Mode switching. Changing between Reverse and the other modes, or the
    // reverse window, changes the latency: the output fades out for 5 ms,
    // the switch happens in silence, and it fades back in.
    bool activeReverse = false;
    int activeWindow = 0;
    int lockedWindow = 0;
    bool tempoSeen = false; // a block has run since prepareToPlay()
    bool switching = false;
    dsp::LinearSmoother switchFade;
    std::array<float, 4> lastShapeParams {};
    std::atomic<float> *shapeParam = nullptr, *shapeSyncParam = nullptr, *shapeNoteParam = nullptr, *shapeTimeParam = nullptr;

    std::atomic<int> reportedLatency { 0 };
    std::atomic<bool> reverseReady { false };
    std::atomic<double> tailSeconds { 5.0 };

    float editorScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SnackVerbProcessor)
};
} // namespace sv
