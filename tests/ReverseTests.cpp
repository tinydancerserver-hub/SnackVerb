#include "PluginProcessor.h"
#include "TestHelpers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace snackverb;
using namespace snackverb::test;
namespace p = snackverb::params;

namespace
{
constexpr double fs = 48000.0;
constexpr float kPi = std::numbers::pi_v<float>;
std::size_t seconds (double s) { return static_cast<std::size_t> (s * fs); }

dsp::EngineParameters reverseParams (dsp::ReverseMode mode, float windowMs)
{
    auto prm = wetOnly();
    prm.reverse.mode = mode;
    prm.reverse.tempoSync = false;
    prm.reverse.windowMs = windowMs;
    return prm;
}

// Mean energy per 10 ms frame.
std::vector<double> envelope (const Stereo& s, std::size_t frame = 480)
{
    std::vector<double> env;
    for (std::size_t i = 0; i + frame <= s.size(); i += frame)
        env.push_back (energy (s, i, i + frame) / double (frame));
    return env;
}

float maxStep (const std::vector<float>& x, std::size_t from)
{
    float m = 0.0f;
    for (auto i = std::max<std::size_t> (from, 1); i < x.size(); ++i)
        m = std::max (m, std::abs (x[i] - x[i - 1]));
    return m;
}

struct FakePlayHead final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setIsPlaying (playing);
        return info;
    }
    double bpm = 120.0;
    bool playing = false;
};

void setParam (SnackVerbProcessor& proc, const char* id, float plainValue)
{
    auto* param = proc.getValueTreeState().getParameter (id);
    REQUIRE (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (plainValue));
}

void runSilence (SnackVerbProcessor& proc, int blocks)
{
    juce::AudioBuffer<float> buffer (2, 128);
    juce::MidiBuffer midi;
    for (int b = 0; b < blocks; ++b)
    {
        buffer.clear();
        proc.processBlock (buffer, midi);
    }
}
} // namespace

TEST_CASE ("True reverse grains sum to unity on a steady signal", "[reverse]")
{
    dsp::ReverseEngine rev;
    rev.prepare (fs, seconds (4.0));
    rev.setWindow (9600);
    std::vector<float> l (seconds (1.0), 0.25f), r (seconds (1.0), -0.5f);
    rev.process (l.data(), r.data(), static_cast<int> (l.size()));
    for (auto i = std::size_t (2 * 9600); i < l.size(); ++i)
    {
        REQUIRE (std::abs (l[i] - 0.25f) < 1.0e-4f);
        REQUIRE (std::abs (r[i] + 0.5f) < 1.0e-4f);
    }
}

TEST_CASE ("True reverse has no clicks at window boundaries", "[reverse][clicks]")
{
    auto window = GENERATE (2400, 12000, 48000);
    dsp::ReverseEngine rev;
    rev.prepare (fs, seconds (4.0));
    rev.setWindow (window);

    constexpr float amp = 0.5f, freq = 220.0f;
    const auto n = seconds (3.0);
    std::vector<float> l (n), r (n);
    for (std::size_t i = 0; i < n; ++i)
        l[i] = r[i] = amp * std::sin (2.0f * kPi * freq * float (i) / float (fs));
    rev.process (l.data(), r.data(), static_cast<int> (n));

    // A reversed sine has the same slope as the original; the crossfade between
    // the two grains adds at most 2*pi*amp/W per sample.
    const auto sineSlope = amp * 2.0f * kPi * freq / float (fs);
    const auto bound = 1.5f * sineSlope + 2.0f * kPi * amp / float (window);
    INFO ("window " << window);
    CHECK (maxStep (l, static_cast<std::size_t> (2 * window)) < bound);
}

TEST_CASE ("True reverse plays a decaying tail as a rising one", "[reverse][shape]")
{
    auto quality = GENERATE (dsp::Quality::high, dsp::Quality::eco);
    auto prm = reverseParams (dsp::ReverseMode::trueReverse, 1000.0f);
    prm.quality = quality;
    prm.decaySeconds = 1.5f;
    prm.preDelayMs = 0.0f;
    prm.lowCutHz = 20.0f;

    const auto out = render (prm, impulse (seconds (3.0)));
    REQUIRE (allFinite (out));

    const auto env = envelope (out);
    const auto peakFrame = static_cast<std::size_t> (std::max_element (env.begin(), env.end()) - env.begin());
    INFO ("peak at " << peakFrame * 10 << " ms");
    // The reversed copy of a decay that started at t = 0 builds up over the window.
    REQUIRE (peakFrame >= 40);
    CHECK (env[peakFrame - 30] < env[peakFrame - 15]);
    CHECK (env[peakFrame - 15] < env[peakFrame - 2]);
    CHECK (toDb (env[peakFrame] / env[peakFrame - 30]) > 6.0);
    // Nothing reversed can arrive before the first window has been recorded.
    CHECK (energy (out, 0, seconds (0.5)) < 1.0e-6 * energy (out, 0, out.size()));
}

TEST_CASE ("Swell ducks the tail at an onset and rises over the window", "[reverse][swell]")
{
    auto makeBurst = [] { return noise (seconds (2.0), seconds (0.03), 11); };
    auto base = reverseParams (dsp::ReverseMode::off, 500.0f);
    base.decaySeconds = 4.0f;
    base.preDelayMs = 0.0f;

    const auto off = render (base, makeBurst());
    auto swellPrm = base;
    swellPrm.reverse.mode = dsp::ReverseMode::swell;
    const auto swell = render (swellPrm, makeBurst());
    REQUIRE (allFinite (swell));

    const auto ratio = [&] (double from, double to) {
        return toDb (energy (swell, seconds (from), seconds (to)) / energy (off, seconds (from), seconds (to)));
    };
    CHECK (ratio (0.02, 0.12) < -15.0);       // ducked right after the hit
    CHECK (ratio (0.30, 0.40) > ratio (0.02, 0.12) + 10.0); // rising
    CHECK (std::abs (ratio (0.60, 1.50)) < 0.5); // fully open after the window

    // A longer window gives a slower rise.
    auto slow = swellPrm;
    slow.reverse.windowMs = 1500.0f;
    const auto slowOut = render (slow, makeBurst());
    CHECK (energy (slowOut, seconds (0.3), seconds (0.4)) < energy (swell, seconds (0.3), seconds (0.4)));
}

TEST_CASE ("Swell adds no latency and does not click", "[reverse][swell][clicks]")
{
    // Repeated hits re-trigger the duck while the tail is loud.
    Stereo in (seconds (3.0));
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> u (-0.5f, 0.5f);
    for (double hit = 0.0; hit < 2.5; hit += 0.37)
        for (auto i = seconds (hit); i < seconds (hit + 0.02); ++i)
            in.l[i] = in.r[i] = u (rng);

    auto prm = reverseParams (dsp::ReverseMode::swell, 300.0f);
    prm.decaySeconds = 3.0f;
    {
        dsp::SnackVerbEngine engine;
        engine.setParameters (prm);
        engine.prepare (fs, 128);
        CHECK (engine.getLatencySamples() == 0);
    }
    const auto swell = render (prm, in);
    prm.reverse.mode = dsp::ReverseMode::off;
    const auto off = render (prm, in);
    REQUIRE (allFinite (swell));

    // The swell gain moves by at most 1/480 per sample (10 ms fall at 48 kHz), so
    // it cannot add more than that times the signal level to any sample step.
    const auto gainSlope = 1.0f / (dsp::SwellEnvelope::kFallSeconds * float (fs));
    CHECK (maxStep (swell.l, 0) <= maxStep (off.l, 0) + 1.1f * gainSlope * peak (off));
    CHECK (peak (swell) <= peak (off) + 1.0e-6f);
}

TEST_CASE ("Engine dry path is delayed by exactly the reported latency", "[reverse][latency]")
{
    auto windowMs = GENERATE (50.0f, 250.0f, 1000.0f, 2000.0f);
    auto prm = reverseParams (dsp::ReverseMode::trueReverse, windowMs);
    prm.mix = 0.0f;

    dsp::SnackVerbEngine engine;
    engine.setParameters (prm);
    engine.prepare (fs, 128);
    const auto latency = engine.getLatencySamples();
    CHECK (latency == static_cast<int> (std::lround (windowMs * 0.001 * fs)));

    Stereo in (static_cast<std::size_t> (latency) + 4096);
    in.l[100] = in.r[100] = 1.0f;
    for (std::size_t pos = 0; pos < in.size(); pos += 128)
        engine.process (in.l.data() + pos, in.r.data() + pos, static_cast<int> (std::min<std::size_t> (128, in.size() - pos)));

    for (std::size_t i = 0; i < in.size(); ++i)
    {
        const auto expected = i == static_cast<std::size_t> (latency) + 100 ? 1.0f : 0.0f;
        REQUIRE (std::abs (in.l[i] - expected) < 1.0e-6f);
    }
}

TEST_CASE ("Compensated reversed wet stays within one window of the hit", "[reverse][latency]")
{
    auto prm = reverseParams (dsp::ReverseMode::trueReverse, 500.0f);
    prm.decaySeconds = 0.1f;
    prm.preDelayMs = 0.0f;
    prm.lowCutHz = 20.0f;
    const auto window = seconds (0.5);
    const auto hit = seconds (0.3);

    auto in = Stereo (seconds (3.0));
    in.l[hit] = in.r[hit] = 1.0f;
    const auto out = render (prm, in);
    const auto total = energy (out, 0, out.size());
    // After the host shifts the output back by the latency (= window), the
    // reversed energy should sit within [hit - window, hit + window + short tail].
    const auto latency = window;
    const auto inside = energy (out, hit + latency - window, hit + latency + window + seconds (0.15));
    CHECK (inside / total > 0.999);
}

TEST_CASE ("Changing the reverse window fades instead of clicking", "[reverse][clicks]")
{
    FlushDenormals ftz;
    auto prm = reverseParams (dsp::ReverseMode::trueReverse, 400.0f);
    prm.mix = 0.0f; // dry only, so the jump in dry delay would be audible
    dsp::SnackVerbEngine engine;
    engine.setParameters (prm);
    engine.prepare (fs, 128);

    constexpr float amp = 0.5f, freq = 110.0f;
    const auto n = seconds (3.0);
    Stereo in (n);
    for (std::size_t i = 0; i < n; ++i)
        in.l[i] = in.r[i] = amp * std::sin (2.0f * kPi * freq * float (i) / float (fs));

    for (std::size_t pos = 0; pos < n; pos += 128)
    {
        if (pos >= seconds (1.5))
            prm.reverse.windowMs = 900.0f;
        engine.setParameters (prm);
        engine.process (in.l.data() + pos, in.r.data() + pos, 128);
    }
    CHECK (engine.getLatencySamples() == static_cast<int> (seconds (0.9)));

    const auto fadeSlope = amp / float (dsp::SnackVerbEngine::kTransitionSeconds * fs);
    const auto sineSlope = amp * 2.0f * kPi * freq / float (fs);
    CHECK (maxStep (in.l, seconds (0.5)) < 1.2f * (fadeSlope + sineSlope));
}

TEST_CASE ("True reverse engine goes idle after the tail and wakes on input", "[reverse][cpu]")
{
    FlushDenormals ftz;
    auto prm = reverseParams (dsp::ReverseMode::trueReverse, 300.0f);
    prm.decaySeconds = 0.4f;
    dsp::SnackVerbEngine engine;
    engine.setParameters (prm);
    engine.prepare (fs, 128);

    auto burst = noise (seconds (5.0), seconds (0.1), 4);
    bool wasIdleTooEarly = false;
    for (std::size_t pos = 0; pos < burst.size(); pos += 128)
    {
        engine.process (burst.l.data() + pos, burst.r.data() + pos, 128);
        // Reversed audio is still playing up to two windows after the input stops.
        if (pos < seconds (0.1 + 0.6))
            wasIdleTooEarly = wasIdleTooEarly || engine.isIdle();
    }
    CHECK_FALSE (wasIdleTooEarly);
    CHECK (engine.isIdle());

    Stereo click (128);
    click.l[0] = 1.0f;
    engine.process (click.l.data(), click.r.data(), 128);
    CHECK_FALSE (engine.isIdle());
}

TEST_CASE ("Processor reports the window as latency for each setting", "[reverse][latency][processor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    SnackVerbProcessor proc;
    FakePlayHead head;
    proc.setPlayHead (&head);
    proc.prepareToPlay (fs, 128);
    CHECK (proc.getLatencySamples() == 0);

    setParam (proc, p::reverseMode, 1.0f); // Swell
    runSilence (proc, 4);
    CHECK (proc.getLatencySamples() == 0);

    setParam (proc, p::reverseMode, 2.0f); // True Reverse, 1/4 at 120 BPM
    runSilence (proc, 4);
    CHECK (proc.getLatencySamples() == 24000);

    setParam (proc, p::reverseDivision, 3.0f); // 1 bar
    runSilence (proc, 4);
    CHECK (proc.getLatencySamples() == 96000);

    setParam (proc, p::reverseSync, 0.0f);
    setParam (proc, p::reverseWindowMs, 333.0f);
    runSilence (proc, 4);
    CHECK (proc.getLatencySamples() == 15984);

    // prepareToPlay must already report the right latency before any audio runs.
    SnackVerbProcessor fresh;
    setParam (fresh, p::reverseMode, 2.0f);
    fresh.prepareToPlay (fs, 128);
    CHECK (fresh.getLatencySamples() == 24000);
}

TEST_CASE ("Latency stays fixed while the transport plays through tempo changes", "[reverse][latency][processor]")
{
    juce::ScopedJuceInitialiser_GUI init;
    SnackVerbProcessor proc;
    FakePlayHead head;
    proc.setPlayHead (&head);
    setParam (proc, p::reverseMode, 2.0f);
    proc.prepareToPlay (fs, 128);
    REQUIRE (proc.getLatencySamples() == 24000);

    head.playing = true;
    for (double bpm : { 120.0, 121.5, 90.0, 140.0, 119.99 })
    {
        head.bpm = bpm;
        runSilence (proc, 10);
        CHECK (proc.getLatencySamples() == 24000);
    }

    // Once stopped, the new tempo is picked up (1/4 at 140 BPM).
    head.bpm = 140.0;
    head.playing = false;
    runSilence (proc, 10);
    CHECK (proc.getLatencySamples() == 20570);

    // A user change during playback is applied immediately.
    head.playing = true;
    setParam (proc, p::reverseDivision, 2.0f); // 1/2 at 140 BPM
    runSilence (proc, 10);
    CHECK (proc.getLatencySamples() == 41142);
}
