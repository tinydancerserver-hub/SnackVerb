#include "ReverseEngine.h"

namespace sv
{
namespace
{
constexpr int renderBlock = 512;
} // namespace

ReverseEngine::ReverseEngine() : juce::Thread ("SnackVerb reverse IR")
{
}

ReverseEngine::~ReverseEngine()
{
    stopThread (4000);
    delete readyIr.exchange (nullptr);
    freeSpent();
}

void ReverseEngine::freeSpent()
{
    delete spentIr.exchange (nullptr);
}

void ReverseEngine::prepare (double newSampleRate, int maxBlockSize, int maxWindowSamples)
{
    sampleRate = newSampleRate;
    maxWindow = juce::jmax (1, maxWindowSamples);
    renderSampleRate.store (newSampleRate);

    scratch.setSize (2, juce::jmax (1, maxBlockSize));
    dryDelay.setSize (2, maxWindow + juce::jmax (1, maxBlockSize) + 1);

    // JUCE's convolution starts with a unit impulse (a pass-through). Load a
    // silent IR first, so that until the real one is rendered Reverse outputs
    // nothing rather than the dry signal, and crossfades in from silence.
    // (prepare() runs while audio is stopped, so loading here is safe.)
    juce::AudioBuffer<float> silent (2, 1);
    silent.clear();
    convolution.loadImpulseResponse (std::move (silent), sampleRate, juce::dsp::Convolution::Stereo::yes,
                                     juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    convolution.prepare ({ sampleRate, juce::uint32 (juce::jmax (1, maxBlockSize)), 2 });

    // A new sample rate means a new IR, whatever the settings: clearing the
    // requested window makes the next request() count as a change.
    {
        const juce::SpinLock::ScopedLockType lock (requestLock);
        requestedWindow = 0;
    }

    reset();

    if (! isThreadRunning())
        startThread (juce::Thread::Priority::low);
}

void ReverseEngine::reset()
{
    convolution.reset();
    dryDelay.clear();
    scratch.clear();
    dryWritePos = 0;
}

void ReverseEngine::setWindowSamples (int samples) noexcept
{
    window = juce::jlimit (0, maxWindow, samples);
}

void ReverseEngine::resetWet()
{
    convolution.reset();
    scratch.clear();
}

void ReverseEngine::trackDry (const float* left, const float* right, int numSamples) noexcept
{
    const int size = dryDelay.getNumSamples();
    auto* d0 = dryDelay.getWritePointer (0);
    auto* d1 = dryDelay.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        d0[dryWritePos] = left[i];
        d1[dryWritePos] = right[i];
        if (++dryWritePos == size)
            dryWritePos = 0;
    }
}

void ReverseEngine::request (const dsp::CoreSettings& settings, int windowSamples) noexcept
{
    const juce::SpinLock::ScopedTryLockType lock (requestLock);
    if (! lock.isLocked())
        return;
    if (requestedWindow == windowSamples && requestedSettings == settings)
        return;
    requestedSettings = settings;
    requestedWindow = windowSamples;
    requestGeneration.fetch_add (1); // the render thread polls; notify() could block
}

bool ReverseEngine::isReady() const noexcept
{
    return window > 0 && convolution.getCurrentIRSize() == window;
}

void ReverseEngine::process (float* left, float* right, float* wetL, float* wetR, int numSamples) noexcept
{
    jassert (numSamples <= scratch.getNumSamples());

    // Load a freshly rendered IR, if there is one (wait-free).
    if (auto* ir = readyIr.exchange (nullptr))
    {
        convolution.loadImpulseResponse (std::move (*ir), renderSampleRate.load (std::memory_order_relaxed),
                                         juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no,
                                         juce::dsp::Convolution::Normalise::no);
        // The render thread frees it before publishing the next one, so the
        // slot is always empty here.
        spentIr.store (ir);
    }

    auto* s0 = scratch.getWritePointer (0);
    auto* s1 = scratch.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
        s0[i] = s1[i] = 0.5f * (left[i] + right[i]);

    juce::dsp::AudioBlock<float> block (scratch);
    auto sub = block.getSubBlock (0, size_t (numSamples));
    convolution.process (juce::dsp::ProcessContextReplacing<float> (sub));

    std::copy (s0, s0 + numSamples, wetL);
    std::copy (s1, s1 + numSamples, wetR);

    // Delay the dry signal by exactly one window.
    const int size = dryDelay.getNumSamples();
    auto* d0 = dryDelay.getWritePointer (0);
    auto* d1 = dryDelay.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        d0[dryWritePos] = left[i];
        d1[dryWritePos] = right[i];
        int readPos = dryWritePos - window;
        if (readPos < 0)
            readPos += size;
        left[i] = d0[readPos];
        right[i] = d1[readPos];
        if (++dryWritePos == size)
            dryWritePos = 0;
    }
}

void ReverseEngine::run()
{
    std::uint32_t rendered = 0;
    while (! threadShouldExit())
    {
        wait (50);
        const auto generation = requestGeneration.load();
        if (generation == rendered || generation == 0)
            continue;

        dsp::CoreSettings settings;
        int windowSamples = 0;
        {
            const juce::SpinLock::ScopedLockType lock (requestLock);
            settings = requestedSettings;
            windowSamples = requestedWindow;
        }
        rendered = generation;
        if (windowSamples <= 0)
            continue;

        auto ir = std::make_unique<juce::AudioBuffer<float>> (render (settings, windowSamples, renderSampleRate.load()));
        if (threadShouldExit())
            break;
        freeSpent();
        // If the audio thread hasn't picked up the previous IR yet, it's
        // superseded: take it back and free it here.
        delete readyIr.exchange (ir.release());
    }
}

juce::AudioBuffer<float> ReverseEngine::render (const dsp::CoreSettings& requested, int windowSamples, double rate)
{
    if (! juce::exactlyEqual (renderCoreRate, rate))
    {
        renderCore.prepare (float (rate), renderBlock);
        renderCoreRate = rate;
    }

    // Two departures from a literal reversal, both so the swell always builds
    // all the way into the hit:
    //  - the decay is capped at the window length, so the reversed tail rises
    //    by ~60 dB however long Decay is set;
    //  - the tank's build-up time (its first reflections take 20-50 ms to
    //    arrive) is trimmed off, so the loudest part lands right before the
    //    hit. A pre-delay you set is kept as a deliberate gap.
    auto settings = requested;
    settings.freeze = false;
    const float windowSeconds = float (windowSamples / rate);
    settings.rt60 = juce::jmin (settings.rt60, windowSeconds);
    const int preDelay = juce::jlimit (0, windowSamples - 1, juce::roundToInt (settings.preDelaySeconds * rate));
    settings.preDelaySeconds = 0.0f;
    renderCore.setSettings (settings);
    renderCore.reset();

    const int onsetSearch = juce::roundToInt (0.1 * rate);
    const int total = windowSamples + onsetSearch;
    juce::AudioBuffer<float> forward (2, total);
    std::vector<float> inL (size_t (renderBlock), 0.0f), inR (size_t (renderBlock), 0.0f);
    for (int start = 0; start < total; start += renderBlock)
    {
        const int n = juce::jmin (renderBlock, total - start);
        std::fill (inL.begin(), inL.end(), 0.0f);
        std::fill (inR.begin(), inR.end(), 0.0f);
        if (start == 0)
            inL[0] = inR[0] = 1.0f;
        renderCore.process (inL.data(), inR.data(), forward.getWritePointer (0, start), forward.getWritePointer (1, start), n);
    }

    // Onset: first sample within 12 dB of the loudest in the first 100 ms.
    float peak = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        peak = juce::jmax (peak, forward.getMagnitude (ch, 0, onsetSearch));
    int onset = 0;
    for (bool found = false; onset < onsetSearch && ! found; ++onset)
        for (int ch = 0; ch < 2; ++ch)
            found = found || std::abs (forward.getSample (ch, onset)) >= peak * 0.25f;
    onset = juce::jmax (0, onset - 1);

    juce::AudioBuffer<float> ir (2, windowSamples);
    ir.clear();
    for (int ch = 0; ch < 2; ++ch)
        ir.copyFrom (ch, preDelay, forward, ch, onset, windowSamples - preDelay);

    // The forward IR is cut off at the window length. Fade its last 15 % out
    // so the reversed version fades in smoothly instead of starting on a step.
    const int fade = juce::jmax (1, windowSamples * 15 / 100);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = ir.getWritePointer (ch);
        for (int i = 0; i < fade; ++i)
        {
            const float x = float (i) / float (fade); // 0 at the cut, 1 at the start of the fade
            d[windowSamples - 1 - i] *= 0.5f - 0.5f * std::cos (dsp::pi * x);
        }
        std::reverse (d, d + windowSamples);
    }
    return ir;
}
} // namespace sv
