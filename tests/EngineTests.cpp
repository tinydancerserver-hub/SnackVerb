#include "TestHelpers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace snackverb;
using namespace snackverb::test;

namespace
{
constexpr double fs = 48000.0;
std::size_t seconds (double s, double rate = fs) { return static_cast<std::size_t> (s * rate); }
} // namespace

TEST_CASE ("Impulse response has a sane onset and decays", "[engine][ir]")
{
    auto quality = GENERATE (dsp::Quality::high, dsp::Quality::eco);
    auto p = wetOnly();
    p.quality = quality;
    p.preDelayMs = 50.0f;
    p.decaySeconds = 1.0f;
    p.lowCutHz = 20.0f;

    const auto out = render (p, impulse (seconds (3.0)));
    REQUIRE (allFinite (out));

    // Nothing comes out before the pre-delay has elapsed (dry is fully off).
    CHECK (peak (out, 0, seconds (0.049)) < 1.0e-6f);

    const auto early = energy (out, seconds (0.05), seconds (0.35));
    const auto late = energy (out, seconds (1.6), seconds (1.9));
    CHECK (early > 1.0e-3);
    // RT60 = 1 s means roughly 75 dB between those windows; allow plenty of slack.
    CHECK (toDb (early / late) > 40.0);
    CHECK (peak (out) < 2.0f);
}

TEST_CASE ("Measured RT60 tracks the Decay control", "[engine][ir]")
{
    auto decay = GENERATE (0.5f, 1.0f, 2.5f, 5.0f, 10.0f);
    auto quality = GENERATE (dsp::Quality::high, dsp::Quality::eco);
    auto modulation = GENERATE (0.0f, 0.25f, 1.0f);
    auto size = GENERATE (0.2f, 0.55f, 1.0f);
    auto p = wetOnly();
    p.quality = quality;
    p.modulation = modulation;
    p.size = size;
    p.decaySeconds = decay;
    p.damping = 0.0f;
    p.preDelayMs = 0.0f;
    p.lowCutHz = 20.0f;
    p.highCutHz = 20000.0f;

    const auto out = render (p, impulse (seconds (decay * 2.0)));

    // Schroeder backward integration, then a least-squares line through the
    // -5 dB to -35 dB part of the energy decay curve (T30, as in ISO 3382).
    std::vector<double> edc (out.size());
    double acc = 0.0;
    for (auto i = out.size(); i-- > 0;)
    {
        acc += double (out.l[i]) * out.l[i] + double (out.r[i]) * out.r[i];
        edc[i] = acc;
    }
    double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0, count = 0.0;
    for (std::size_t i = 0; i < edc.size(); ++i)
    {
        const auto db = toDb (edc[i] / edc[0]);
        if (db < -35.0)
            break;
        if (db > -5.0)
            continue;
        const auto t = double (i) / fs;
        sx += t;
        sy += db;
        sxx += t * t;
        sxy += t * db;
        count += 1.0;
    }
    REQUIRE (count > 100.0);
    const auto slope = (count * sxy - sx * sy) / (count * sxx - sx * sx); // dB per second
    const auto rt60 = -60.0 / slope;
    INFO ("decay " << decay << " s, size " << size << ", mod " << modulation << ", measured RT60 " << rt60 << " s");
    CHECK (rt60 > decay * 0.95);
    CHECK (rt60 < decay * 1.05);
}

TEST_CASE ("Longer decay gives a longer tail", "[engine][ir]")
{
    auto p = wetOnly();
    p.preDelayMs = 0.0f;

    p.decaySeconds = 0.8f;
    const auto shortTail = render (p, impulse (seconds (3.0)));
    p.decaySeconds = 6.0f;
    const auto longTail = render (p, impulse (seconds (3.0)));

    const auto window = [] (const Stereo& s) { return energy (s, seconds (2.0), seconds (2.5)); };
    CHECK (toDb (window (longTail) / window (shortTail)) > 30.0);
}

TEST_CASE ("Extreme settings stay stable and finite", "[engine][stability]")
{
    auto quality = GENERATE (dsp::Quality::high, dsp::Quality::eco);
    auto p = wetOnly();
    p.quality = quality;
    p.size = 1.0f;
    p.decaySeconds = 20.0f;
    p.damping = 0.0f;
    p.modulation = 1.0f;
    p.width = 1.5f;
    p.lowCutHz = 20.0f;
    p.highCutHz = 20000.0f;

    const auto out = render (p, noise (seconds (12.0), seconds (2.0)));
    REQUIRE (allFinite (out));
    // A stable network cannot keep growing after the input stops.
    const auto atStop = energy (out, seconds (2.0), seconds (3.0));
    const auto end = energy (out, seconds (11.0), seconds (12.0));
    CHECK (end < atStop);
    CHECK (peak (out) < 8.0f);
}

TEST_CASE ("Random per-block automation never produces NaN or Inf", "[engine][stability]")
{
    FlushDenormals ftz;
    std::mt19937 rng (42);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);

    dsp::SnackVerbEngine engine;
    engine.prepare (fs, 256);
    auto input = noise (seconds (10.0), seconds (10.0), 7);

    for (std::size_t pos = 0; pos < input.size(); pos += 256)
    {
        dsp::EngineParameters p;
        p.mix = u (rng);
        p.preDelayMs = 250.0f * u (rng);
        p.size = u (rng);
        p.decaySeconds = 0.1f + 19.9f * u (rng);
        p.damping = u (rng);
        p.lowCutHz = 20.0f + 980.0f * u (rng);
        p.highCutHz = 1000.0f + 19000.0f * u (rng);
        p.width = 1.5f * u (rng);
        p.modulation = u (rng);
        p.quality = u (rng) < 0.1f ? dsp::Quality::eco : dsp::Quality::high;
        p.reverse.mode = static_cast<dsp::ReverseMode> (static_cast<int> (u (rng) * 2.99f));
        engine.setParameters (p);
        const auto n = static_cast<int> (std::min<std::size_t> (256, input.size() - pos));
        // Odd sub-block sizes exercise the internal chunking.
        const auto split = n / 3;
        engine.process (input.l.data() + pos, input.r.data() + pos, split);
        engine.process (input.l.data() + pos + split, input.r.data() + pos + split, n - split);
    }
    REQUIRE (allFinite (input));
    CHECK (peak (input) < 16.0f);
}

TEST_CASE ("Works across sample rates", "[engine]")
{
    auto rate = GENERATE (44100.0, 88200.0, 96000.0, 192000.0);
    auto p = wetOnly();
    p.preDelayMs = 0.0f;
    const auto out = render (p, impulse (seconds (1.0, rate)), rate, 512);
    REQUIRE (allFinite (out));
    CHECK (energy (out, 0, out.size()) > 1.0e-3);
    CHECK (peak (out) < 2.0f);
}

TEST_CASE ("Zero width collapses the wet signal to mono", "[engine]")
{
    auto p = wetOnly();
    p.width = 0.0f;
    auto in = noise (seconds (1.0), seconds (0.5), 3);
    const auto out = render (p, in);
    // Skip the 20 ms width ramp from its initial value.
    for (auto i = seconds (0.05); i < out.size(); ++i)
        REQUIRE (std::abs (out.l[i] - out.r[i]) < 1.0e-5f);
}

TEST_CASE ("Mix at zero passes the dry signal through", "[engine]")
{
    auto p = wetOnly();
    p.mix = 0.0f;
    const auto in = noise (seconds (0.5), seconds (0.5), 5);
    const auto out = render (p, in);
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        REQUIRE (out.l[i] == in.l[i]);
        REQUIRE (out.r[i] == in.r[i]);
    }
}

TEST_CASE ("Low cut removes DC from the wet path", "[engine][filters]")
{
    auto p = wetOnly();
    p.lowCutHz = 300.0f;
    p.preDelayMs = 0.0f;
    Stereo dc (seconds (3.0));
    std::fill (dc.l.begin(), dc.l.end(), 0.5f);
    std::fill (dc.r.begin(), dc.r.end(), 0.5f);
    const auto out = render (p, dc);
    double mean = 0.0;
    const auto from = seconds (2.0);
    for (auto i = from; i < out.size(); ++i)
        mean += out.l[i] + out.r[i];
    mean /= double (2 * (out.size() - from));
    CHECK (std::abs (mean) < 1.0e-3);
}

TEST_CASE ("Idle detection skips the tail once it is silent, and wakes on input", "[engine][cpu]")
{
    FlushDenormals ftz;
    auto p = wetOnly();
    p.decaySeconds = 0.5f;
    dsp::SnackVerbEngine engine;
    engine.setParameters (p);
    engine.prepare (fs, 128);

    auto burst = noise (seconds (4.0), seconds (0.2), 9);
    for (std::size_t pos = 0; pos < burst.size(); pos += 128)
    {
        engine.setParameters (p);
        engine.process (burst.l.data() + pos, burst.r.data() + pos, 128);
        if (pos < seconds (0.2))
            REQUIRE_FALSE (engine.isIdle());
    }
    CHECK (engine.isIdle());
    // Once idle, a silent block must be output as exact silence.
    CHECK (peak (burst, burst.size() - 128) == 0.0f);

    Stereo click (128);
    click.l[0] = click.r[0] = 1.0f;
    engine.process (click.l.data(), click.r.data(), 128);
    CHECK_FALSE (engine.isIdle());
}

TEST_CASE ("Reported tail covers decay and pre-delay", "[engine]")
{
    dsp::SnackVerbEngine engine;
    auto p = wetOnly();
    p.decaySeconds = 4.0f;
    p.preDelayMs = 200.0f;
    engine.setParameters (p);
    engine.prepare (fs, 128);
    CHECK (engine.getTailLengthSeconds() >= 4.2);
    CHECK (engine.getLatencySamples() == 0);
}

TEST_CASE ("Reverse stage hooks compute tempo-synced windows", "[engine][reverse]")
{
    dsp::ReverseStage stage;
    stage.prepare (fs, 128);
    dsp::ReverseSettings s;
    s.mode = dsp::ReverseMode::trueReverse;
    s.bpm = 120.0;
    s.tempoSync = true;
    s.division = 1; // quarter note at 120 BPM = 500 ms
    stage.setSettings (s);
    CHECK (stage.getWindowSamples() == 24000);
    s.tempoSync = false;
    s.windowMs = 250.0f;
    stage.setSettings (s);
    CHECK (stage.getWindowSamples() == 12000);
}
