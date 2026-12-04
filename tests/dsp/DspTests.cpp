// DSP tests: no JUCE, so they build anywhere with a C++20 compiler.

#include "Measure.h"
#include "dsp/Engine.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <complex>

using namespace sv;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
constexpr float fs = 48000.0f;

dsp::EngineSettings wetOnly (dsp::Flavour f, float rt60, float size = 0.5f)
{
    dsp::EngineSettings s;
    s.core.flavour = f;
    s.core.rt60 = rt60;
    s.core.size = size;
    s.core.preDelaySeconds = 0.0f;
    s.core.trebleMultiplier = 1.0f;
    s.core.bassMultiplier = 1.0f;
    s.mix = 1.0f;
    s.lowCutHz = 10.0f;
    s.highCutHz = 22000.0f;
    return s;
}

// Runs the engine over `in` in blocks of `blockSize` and returns the output.
test::Stereo run (dsp::Engine& e, test::Stereo buf, int blockSize = 128)
{
    for (size_t i = 0; i < buf.size(); i += size_t (blockSize))
    {
        const int n = int (std::min (buf.size() - i, size_t (blockSize)));
        e.process (buf.left.data() + i, buf.right.data() + i, n);
    }
    return buf;
}

test::Stereo impulseResponse (const dsp::EngineSettings& s, float seconds, float sampleRate = fs, int blockSize = 128)
{
    dsp::Engine e;
    e.setSettings (s);
    e.prepare (sampleRate, blockSize);
    test::Stereo buf (size_t (seconds * sampleRate));
    buf.left[0] = buf.right[0] = 1.0f;
    return run (e, std::move (buf), blockSize);
}

test::Stereo noise (float seconds, float level, std::uint32_t seed = 7)
{
    test::Stereo buf (size_t (seconds * fs));
    dsp::Random r (seed);
    for (size_t i = 0; i < buf.size(); ++i)
    {
        buf.left[i] = level * r.bipolar();
        buf.right[i] = level * r.bipolar();
    }
    return buf;
}

std::complex<double> response (double b0, double b1, double a1, double w)
{
    const std::complex<double> z1 = std::polar (1.0, -w);
    return (b0 + b1 * z1) / (1.0 + a1 * z1);
}
} // namespace

//==============================================================================
TEST_CASE ("Shelf filters stay between their DC and Nyquist gains", "[dsp][filters]")
{
    const float g = GENERATE (0.2f, 0.7f, 1.0f, 1.6f, 4.0f);
    const float fc = GENERATE (100.0f, 1000.0f, 8000.0f);

    for (bool low : { true, false })
    {
        dsp::ShelfFilter f;
        if (low)
            f.setLowShelf (fc, g, fs);
        else
            f.setHighShelf (fc, g, fs);

        // Measure the impulse response's spectrum at a few frequencies.
        std::vector<float> h (8192);
        h[0] = f.process (1.0f);
        for (size_t i = 1; i < h.size(); ++i)
            h[i] = f.process (0.0f);

        const float lo = std::min (g, 1.0f) * 0.999f, hi = std::max (g, 1.0f) * 1.001f;
        for (double hz : { 0.0, 20.0, 200.0, 2000.0, 12000.0, 23999.0 })
        {
            std::complex<double> sum = 0.0;
            const double w = 2.0 * std::numbers::pi * hz / fs;
            for (size_t i = 0; i < h.size(); ++i)
                sum += double (h[i]) * std::polar (1.0, -w * double (i));
            const double mag = std::abs (sum);
            INFO ((low ? "low" : "high") << " shelf g=" << g << " fc=" << fc << " at " << hz << " Hz: " << mag);
            CHECK (mag >= lo);
            CHECK (mag <= hi);
        }
    }
}

TEST_CASE ("Absorption filter never exceeds its largest band gain", "[dsp][filters]")
{
    // This is what guarantees the feedback loops are stable.
    for (float gl : { 0.5f, 0.9f, 0.99f })
        for (float gm : { 0.5f, 0.9f, 0.99f })
            for (float gh : { 0.2f, 0.6f, 0.99f })
            {
                if (gh > gm)
                    continue; // treble multiplier is at most 1
                dsp::AbsorptionFilter f;
                f.set (gl, gm, gh, 250.0f, 5000.0f, fs);
                std::vector<float> h (16384);
                h[0] = f.process (1.0f);
                for (size_t i = 1; i < h.size(); ++i)
                    h[i] = f.process (0.0f);
                const float limit = std::max ({ gl, gm, gh }) * 1.0005f;
                for (int k = 0; k <= 64; ++k)
                {
                    const double w = std::numbers::pi * k / 64.0;
                    std::complex<double> sum = 0.0;
                    for (size_t i = 0; i < 4096; ++i)
                        sum += double (h[i]) * std::polar (1.0, -w * double (i));
                    REQUIRE (std::abs (sum) <= limit);
                }
            }
}

TEST_CASE ("Allpass-interpolated delay read is lossless", "[dsp][delay]")
{
    dsp::DelayLine line;
    line.prepare (64);
    float state = 0.0f;
    std::vector<float> h;
    for (int i = 0; i < 4096; ++i)
    {
        line.push (i == 0 ? 1.0f : 0.0f);
        h.push_back (line.readAllpass (10.37f, state));
    }
    REQUIRE_THAT (test::energy (h), WithinRel (1.0, 1.0e-4));
}

TEST_CASE ("Soft clip is bounded and transparent at low level", "[dsp]")
{
    for (float x = -10.0f; x <= 10.0f; x += 0.01f)
        REQUIRE (std::abs (dsp::softClip (x)) <= 1.0f);
    REQUIRE_THAT (dsp::softClip (0.01f), WithinRel (0.01f, 1.0e-3f));
}

//==============================================================================
TEST_CASE ("Decay sets the true RT60 for each flavour", "[dsp][decay]")
{
    struct Case
    {
        dsp::Flavour flavour;
        float tolerance;
        float minRt;
    };
    // Plate, shimmer and lo-fi saturation are less textbook than an FDN.
    const auto c = GENERATE (Case { dsp::Flavour::chewy, 0.06f, 0.5f },
                             Case { dsp::Flavour::crumbly, 0.06f, 0.5f },
                             Case { dsp::Flavour::crisp, 0.12f, 1.5f },
                             Case { dsp::Flavour::fizzy, 0.2f, 1.5f },
                             Case { dsp::Flavour::stale, 0.15f, 1.5f });
    const float rt = GENERATE (0.5f, 1.5f, 4.0f, 10.0f);
    const float size = GENERATE (0.0f, 0.5f, 1.0f);

    if (rt < c.minRt)
        return;

    const auto ir = impulseResponse (wetOnly (c.flavour, rt, size), rt * 1.2f + 0.5f);
    const auto mid = test::bandpass (test::sum (ir), 300.0f, 1200.0f, fs);
    const double measured = test::rt60 (mid, fs);
    INFO (dsp::flavourInfo[size_t (c.flavour)].name << " rt=" << rt << " size=" << size << " measured " << measured);
    CHECK_THAT (measured, WithinRel (double (rt), double (c.tolerance)));
}

TEST_CASE ("Bass and Treble set the low and high band decay", "[dsp][decay]")
{
    const float rt = 3.0f;
    auto s = wetOnly (dsp::Flavour::chewy, rt);
    s.core.bassMultiplier = 1.8f;
    s.core.trebleMultiplier = 0.3f;
    const auto ir = test::sum (impulseResponse (s, rt * 1.8f * 1.2f + 0.5f));

    const double low = test::rt60 (test::bandpass (ir, 40.0f, 110.0f, fs), fs);
    const double mid = test::rt60 (test::bandpass (ir, 400.0f, 1000.0f, fs), fs);
    const double high = test::rt60 (test::bandpass (ir, 10000.0f, 16000.0f, fs), fs);
    INFO ("low " << low << " mid " << mid << " high " << high);

    // First-order shelves have gentle slopes, so the band edges blend.
    CHECK_THAT (low, WithinRel (rt * 1.8, 0.12));
    CHECK_THAT (mid, WithinRel (double (rt), 0.15));
    CHECK_THAT (high, WithinRel (rt * 0.3, 0.2));
}

TEST_CASE ("RT60 holds at other sample rates", "[dsp][decay]")
{
    const float rate = GENERATE (44100.0f, 96000.0f, 192000.0f);
    const auto ir = impulseResponse (wetOnly (dsp::Flavour::chewy, 2.0f), 2.9f, rate, 256);
    const double measured = test::rt60 (test::bandpass (test::sum (ir), 300.0f, 1200.0f, rate), rate);
    INFO ("rate " << rate << " measured " << measured);
    CHECK_THAT (measured, WithinRel (2.0, 0.06));
}

//==============================================================================
TEST_CASE ("Every flavour is stable at extreme settings", "[dsp][stability]")
{
    const int f = GENERATE (range (0, dsp::numFlavours));
    const float rt = GENERATE (0.2f, 30.0f);
    const float size = GENERATE (0.0f, 1.0f);

    auto s = wetOnly (dsp::Flavour (f), rt, size);
    s.core.bassMultiplier = 2.0f;
    s.core.trebleMultiplier = 1.0f;
    s.core.modulation = 1.0f;
    s.core.diffusion = 1.0f;
    s.width = 2.0f;

    dsp::Engine e;
    e.setSettings (s);
    e.prepare (fs, 64);

    // 4 s of noise at +12 dBFS, then 4 s of silence.
    auto buf = noise (8.0f, 4.0f, std::uint32_t (f + 11));
    std::fill (buf.left.begin() + int (4 * fs), buf.left.end(), 0.0f);
    std::fill (buf.right.begin() + int (4 * fs), buf.right.end(), 0.0f);
    const auto out = run (e, std::move (buf), 64);

    INFO (dsp::flavourInfo[size_t (f)].name << " rt=" << rt << " size=" << size);
    REQUIRE (test::allFinite (out.left));
    REQUIRE (test::allFinite (out.right));
    CHECK (test::peak (out.left) < 100.0f);
    if (rt < 1.0f)
        CHECK (test::peak (out.left, size_t (7.5f * fs)) < 1.0e-3f); // short tails must actually end
}

TEST_CASE ("Freeze holds the tail and ignores new input", "[dsp][freeze]")
{
    const int f = GENERATE (range (0, dsp::numFlavours));
    auto s = wetOnly (dsp::Flavour (f), 2.0f);

    dsp::Engine e;
    e.setSettings (s);
    e.prepare (fs, 128);

    auto buf = noise (1.0f, 0.3f);
    run (e, buf);

    s.core.freeze = true;
    e.setSettings (s);
    // Loud new input while frozen: should not get into the tank.
    test::Stereo frozen (size_t (10 * fs));
    for (size_t i = size_t (2 * fs); i < size_t (3 * fs); ++i)
        frozen.left[i] = frozen.right[i] = (i % 200 < 100) ? 1.0f : -1.0f;
    auto out = run (e, frozen);
    // Remove the dry part (mix is 100 % wet so there is none) and compare levels.
    const auto env = test::envelopeDb (out.left, size_t (fs));
    INFO (dsp::flavourInfo[size_t (f)].name << " envelope " << env[1] << " " << env[5] << " " << env[9]);
    CHECK (std::abs (env[9] - env[1]) < 1.5);
    CHECK (env[5] - env[1] < 1.5); // the square wave at 2-3 s didn't pump it up
    CHECK (env[9] > -60.0);
}

TEST_CASE ("Switching flavour never clicks and lets the old tail ring out", "[dsp][flavour]")
{
    auto s = wetOnly (dsp::Flavour::chewy, 4.0f);
    dsp::Engine e;
    e.setSettings (s);
    e.prepare (fs, 128);

    // Smooth input: a 220 Hz sine for 1 s, then silence.
    test::Stereo buf (size_t (3 * fs));
    for (size_t i = 0; i < size_t (fs); ++i)
        buf.left[i] = buf.right[i] = 0.5f * std::sin (dsp::twoPi * 220.0f * float (i) / fs);

    test::Stereo out (buf.size());
    for (size_t i = 0; i < buf.size(); i += 128)
    {
        if (i == size_t (1.5f * fs))
        {
            s.core.flavour = dsp::Flavour::crisp;
            e.setSettings (s);
        }
        std::copy_n (buf.left.begin() + long (i), 128, out.left.begin() + long (i));
        std::copy_n (buf.right.begin() + long (i), 128, out.right.begin() + long (i));
        e.process (out.left.data() + i, out.right.data() + i, 128);
    }

    const size_t sw = size_t (1.5f * fs);
    const float before = test::maxStep (out.left, sw - 4800, sw);
    const float around = test::maxStep (out.left, sw, sw + 4800);
    INFO ("max step before " << before << " around switch " << around);
    CHECK (around < before * 2.0f + 1.0e-3f);
    // The Chewy tail keeps going after the switch rather than being cut.
    const double after = test::energy (out.left, sw + 2400, sw + 7200);
    const double prior = test::energy (out.left, sw - 4800, sw);
    CHECK (after > prior * 0.05);
}

TEST_CASE ("Mix at 0 passes the dry signal through untouched", "[dsp][mix]")
{
    dsp::EngineSettings s;
    s.mix = 0.0f;
    dsp::Engine e;
    e.setSettings (s);
    e.prepare (fs, 128);
    const auto in = noise (0.5f, 0.5f);
    const auto out = run (e, in);
    for (size_t i = 0; i < in.size(); ++i)
        REQUIRE (out.left[i] == in.left[i]);
}

TEST_CASE ("Output doesn't depend on block size", "[dsp]")
{
    auto s = wetOnly (dsp::Flavour::chewy, 1.5f);
    s.mix = 0.5f;
    s.duck = 0.5f;
    const auto in = noise (1.0f, 0.3f);

    auto render = [&] (int block) {
        dsp::Engine e;
        e.setSettings (s);
        e.prepare (fs, 512);
        return run (e, in, block);
    };
    const auto a = render (512), b = render (37), c = render (1);
    float maxDiff = 0.0f;
    for (size_t i = 0; i < a.size(); ++i)
        maxDiff = std::max ({ maxDiff, std::abs (a.left[i] - b.left[i]), std::abs (a.left[i] - c.left[i]) });
    CHECK (maxDiff < 1.0e-3f);
}

TEST_CASE ("Engine goes idle after the tail and wakes on input", "[dsp][cpu]")
{
    auto s = wetOnly (dsp::Flavour::chewy, 0.5f);
    dsp::Engine e;
    e.setSettings (s);
    e.prepare (fs, 128);

    auto buf = noise (0.2f, 0.5f);
    run (e, buf);
    REQUIRE_FALSE (e.isIdle());

    test::Stereo silence (size_t (e.tailSeconds() * fs) + 4096);
    auto out = run (e, silence);
    CHECK (e.isIdle());
    // Nothing audible was cut: the output had decayed below -100 dBFS anyway.
    CHECK (test::peak (out.left, out.size() - 8192) < 1.0e-5f);

    run (e, buf);
    CHECK_FALSE (e.isIdle());
}

TEST_CASE ("The tail is stereo", "[dsp]")
{
    const int f = GENERATE (range (0, dsp::numFlavours));
    const auto ir = impulseResponse (wetOnly (dsp::Flavour (f), 2.0f), 2.0f);
    const double c = test::correlation (ir.left, ir.right, size_t (0.05f * fs));
    INFO (dsp::flavourInfo[size_t (f)].name << " L/R correlation " << c);
    CHECK (std::abs (c) < 0.5);
}

TEST_CASE ("Width 0 collapses the wet signal to mono", "[dsp]")
{
    auto s = wetOnly (dsp::Flavour::chewy, 1.0f);
    s.width = 0.0f;
    const auto ir = impulseResponse (s, 1.0f);
    for (size_t i = 4800; i < ir.size(); ++i)
        REQUIRE_THAT (ir.left[i], WithinAbs (ir.right[i], 1.0e-6));
}

TEST_CASE ("Flavours are level-matched", "[dsp][level]")
{
    std::array<double, dsp::numFlavours> db {};
    for (int f = 0; f < dsp::numFlavours; ++f)
    {
        auto s = wetOnly (dsp::Flavour (f), 2.5f);
        s.core.trebleMultiplier = 0.6f;
        dsp::Engine e;
        e.setSettings (s);
        e.prepare (fs, 256);
        // Darker than white noise, closer to the spectrum of real music.
        auto in = noise (5.0f, 0.5f);
        dsp::OnePoleLowpass lpL, lpR;
        lpL.setCutoff (1500.0f, fs);
        lpR.setCutoff (1500.0f, fs);
        for (size_t i = 0; i < in.size(); ++i)
        {
            in.left[i] = lpL.process (in.left[i]);
            in.right[i] = lpR.process (in.right[i]);
        }
        const double ein = test::energy (in.left, in.size() / 2) + test::energy (in.right, in.size() / 2);
        auto out = run (e, in, 256);
        const double eout = test::energy (out.left, out.size() / 2) + test::energy (out.right, out.size() / 2);
        db[size_t (f)] = 10.0 * std::log10 (eout / ein);
    }
    const auto [lo, hi] = std::minmax_element (db.begin(), db.end());
    INFO ("levels " << db[0] << " " << db[1] << " " << db[2] << " " << db[3] << " " << db[4]);
    CHECK (*hi - *lo < 4.0);
}

//==============================================================================
TEST_CASE ("Swell ducks the tail at a hit and fades it back in", "[dsp][swell]")
{
    dsp::Swell sw;
    sw.prepare (fs);
    sw.setTime (0.5f);

    // Silence, then a loud hit.
    std::vector<float> g;
    for (int i = 0; i < int (1.5f * fs); ++i)
        g.push_back (sw.process (i >= int (0.5f * fs) && i < int (0.5f * fs) + 480 ? 0.8f : 0.0f));

    const size_t hit = size_t (0.5f * fs);
    CHECK (g[hit - 10] > 0.99f);                         // unity before the hit
    CHECK (g[hit + size_t (0.01f * fs)] < 0.02f);        // ducked within 10 ms
    CHECK (g[hit + size_t (0.25f * fs)] < 0.1f);         // still low halfway (-24 dB)
    CHECK (g[hit + size_t (0.25f * fs)] > 0.03f);
    CHECK (g[hit + size_t (0.55f * fs)] > 0.98f);        // back up after the swell time
    for (size_t i = hit + size_t (0.02f * fs); i < hit + size_t (0.5f * fs); ++i)
        REQUIRE (g[i] >= g[i - 1] - 1.0e-6f);            // then a monotonic rise
}

TEST_CASE ("Swell ignores sustained sounds and quiet noise", "[dsp][swell]")
{
    dsp::Swell sw;
    sw.prepare (fs);
    sw.setTime (0.5f);
    // A steady sine fades in over 50 ms; after the first onset it must not retrigger.
    int triggers = 0;
    bool wasRising = false;
    for (int i = 0; i < int (3 * fs); ++i)
    {
        const float env = std::min (1.0f, float (i) / (0.05f * fs));
        sw.process (0.5f * env * std::sin (dsp::twoPi * 200.0f * float (i) / fs));
        if (sw.isRising() && ! wasRising)
            ++triggers;
        wasRising = sw.isRising();
    }
    CHECK (triggers <= 1);
}

TEST_CASE ("Duck lowers the wet signal while the dry is loud", "[dsp][duck]")
{
    dsp::Ducker d;
    d.prepare (fs);
    float g = 1.0f;
    for (int i = 0; i < int (0.2f * fs); ++i)
        g = d.process (0.9f * std::sin (dsp::twoPi * 100.0f * float (i) / fs), 1.0f);
    CHECK (g < dsp::dbToGain (-20.0f));
    for (int i = 0; i < int (1.5f * fs); ++i)
        g = d.process (0.0f, 1.0f);
    CHECK (g > dsp::dbToGain (-1.0f));
}

TEST_CASE ("Octave shifter doubles the pitch", "[dsp][fizzy]")
{
    dsp::OctaveShifter shifter;
    shifter.prepare (fs);
    std::vector<float> out;
    for (int i = 0; i < int (fs); ++i)
        out.push_back (shifter.process (std::sin (dsp::twoPi * 300.0f * float (i) / fs)));

    // Compare energy at 600 Hz vs 300 Hz with a direct DFT over the last half.
    auto bin = [&] (double hz) {
        std::complex<double> s = 0.0;
        for (size_t i = out.size() / 2; i < out.size(); ++i)
            s += double (out[i]) * std::polar (1.0, -2.0 * std::numbers::pi * hz * double (i) / fs);
        return std::abs (s);
    };
    CHECK (bin (600.0) > 5.0 * bin (300.0));
}

//==============================================================================
namespace
{
// Level (dB) of a sine at `hz` after the engine's wet path, fed in as an
// external wet signal (as Reverse does) so the reverb tank is out of the way.
float wetPathLevelDb (const dsp::EngineSettings& s, float hz)
{
    constexpr int block = 256;
    const int n = int (fs);
    dsp::Engine e;
    e.setSettings (s);
    e.prepare (fs, block);
    std::vector<float> l (size_t (n), 0.0f), r (size_t (n), 0.0f), wl (size_t (n), 0.0f), wr (size_t (n), 0.0f);
    for (int i = 0; i < n; ++i)
        wl[size_t (i)] = wr[size_t (i)] = 0.5f * std::sin (2.0f * dsp::pi * hz * float (i) / fs);
    for (int i = 0; i < n; i += block)
        e.process (l.data() + i, r.data() + i, std::min (block, n - i), wl.data() + i, wr.data() + i);
    double sum = 0.0;
    for (int i = n / 2; i < n; ++i)
        sum += double (l[size_t (i)]) * l[size_t (i)];
    return float (10.0 * std::log10 (sum / double (n - n / 2) + 1.0e-20));
}
} // namespace

TEST_CASE ("Tone cuts cut at their frequency and leave the rest alone", "[dsp][cuts]")
{
    const auto plain = wetOnly (dsp::Flavour::chewy, 1.0f);
    const float depth = GENERATE (-6.0f, -24.0f, -40.0f);
    auto cut = plain;
    cut.cuts[1] = { true, 1000.0f, depth, 4.0f };
    INFO (depth << " dB");
    CHECK_THAT (wetPathLevelDb (cut, 1000.0f) - wetPathLevelDb (plain, 1000.0f), WithinAbs (depth, 0.5));
    CHECK (std::abs (wetPathLevelDb (cut, 4000.0f) - wetPathLevelDb (plain, 4000.0f)) < 1.0f);
    CHECK (std::abs (wetPathLevelDb (cut, 250.0f) - wetPathLevelDb (plain, 250.0f)) < 1.0f);
}

TEST_CASE ("Three cuts add up, and a cut that's off does nothing", "[dsp][cuts]")
{
    const auto plain = wetOnly (dsp::Flavour::chewy, 1.0f);
    auto cuts = plain;
    cuts.cuts = { dsp::ToneCut { true, 220.0f, -18.0f, 4.0f }, dsp::ToneCut { true, 220.0f, -12.0f, 4.0f },
                  dsp::ToneCut { false, 220.0f, -40.0f, 4.0f } };
    CHECK_THAT (wetPathLevelDb (cuts, 220.0f) - wetPathLevelDb (plain, 220.0f), WithinAbs (-30.0, 0.7));
}

TEST_CASE ("A cut switched off fades out and drops out of the signal path", "[dsp][cuts]")
{
    constexpr int block = 128;
    const auto plain = wetOnly (dsp::Flavour::crumbly, 0.8f);
    auto on = plain;
    on.cuts[0] = { true, 300.0f, -30.0f, 2.0f };

    dsp::Engine a, b;
    a.setSettings (plain);
    a.prepare (fs, block);
    b.setSettings (on);
    b.prepare (fs, block);

    auto in = noise (2.0f, 0.3f);
    std::vector<float> wl (in.left), wr (in.right);
    test::Stereo outA (in.size()), outB (in.size());
    bool switched = false;
    for (size_t i = 0; i < in.size(); i += block)
    {
        if (! switched && i >= in.size() / 4)
        {
            b.setSettings (plain); // switch the cut off a quarter of the way in
            switched = true;
        }
        const int n = int (std::min (in.size() - i, size_t (block)));
        a.process (outA.left.data() + i, outA.right.data() + i, n, wl.data() + i, wr.data() + i);
        b.process (outB.left.data() + i, outB.right.data() + i, n, wl.data() + i, wr.data() + i);
    }
    // Once faded out (well within a second), b sounds the same as a. Not
    // bit-identical: with MSVC's /fp:fast the last bit can depend on buffer
    // alignment. A cut still in the path would differ by far more (it was
    // cutting 30 dB at 300 Hz from noise).
    for (size_t i = in.size() * 3 / 4; i < in.size(); ++i)
    {
        REQUIRE_THAT (outB.left[i], WithinAbs (outA.left[i], 1.0e-6));
        REQUIRE_THAT (outB.right[i], WithinAbs (outA.right[i], 1.0e-6));
    }
}

//==============================================================================
// Pulse.

TEST_CASE ("Every Pulse shape dips fully at its deepest point and stays in range", "[dsp][pulse]")
{
    for (size_t i = 0; i < dsp::pulseShapeNames.size(); ++i)
    {
        const auto shape = dsp::PulseShape (i);
        INFO (dsp::pulseShapeNames[i]);
        CHECK_THAT (dsp::pulseDip (shape, dsp::pulseDeepestPhase (shape)), WithinAbs (1.0, 0.01));
        float lowest = 1.0f;
        for (int k = 0; k < 1000; ++k)
        {
            const float d = dsp::pulseDip (shape, float (k) / 1000.0f);
            CHECK (d >= 0.0f);
            CHECK (d <= 1.0f);
            lowest = std::min (lowest, d);
        }
        CHECK (lowest < 0.01f); // and it lets go completely somewhere
    }
}

TEST_CASE ("Pulse dips on the beat, follows the song position and moves with Offset", "[dsp][pulse]")
{
    dsp::Pulse p;
    p.prepare (fs);
    dsp::PulseSettings s;
    s.on = true;
    s.cycleQuarters = 1.0; // a dip every quarter note
    s.depth = 0.6f;
    s.shape = dsp::PulseShape::square;
    p.setSettings (s);

    // 120 BPM: 2 quarters a second, 24000 samples per quarter.
    const auto dipAt = [&] (double quarters, int samplesLater) {
        p.setClock (quarters, 2.0);
        float d = 0.0f;
        for (int i = 0; i < samplesLater; ++i)
            d = p.next();
        return d;
    };
    CHECK_THAT (dipAt (0.0, 2400), WithinAbs (0.6, 1e-4));    // 1/10 of the beat in: down
    CHECK_THAT (dipAt (0.0, 12000), WithinAbs (0.0, 1e-4));   // half way: up
    CHECK_THAT (dipAt (7.5, 2400), WithinAbs (0.0, 1e-4));    // the host jumped: follows it
    CHECK_THAT (dipAt (7.9, 4800), WithinAbs (0.6, 1e-4));    // past beat 9
    CHECK_THAT (p.getPosition(), WithinAbs (8.1, 1e-6));

    s.offset = 0.5f; // the dip moves half a beat later
    p.setSettings (s);
    CHECK_THAT (dipAt (0.0, 2400), WithinAbs (0.0, 1e-4));
    CHECK_THAT (dipAt (0.4, 2400), WithinAbs (0.6, 1e-4));

    // Free-running (no song position) keeps counting from where it was.
    p.setClock (std::nullopt, 2.0);
    for (int i = 0; i < 24000; ++i)
        p.next();
    CHECK_THAT (p.getPosition(), WithinAbs (1.5, 1e-6));
}

namespace
{
// RMS level (dB) of the wet output of an engine fed a sine on the wet path,
// between two song positions (in quarter notes at 120 BPM, from position 0).
struct PulseRun
{
    std::vector<float> out;
    float levelDb (double fromQuarters, double toQuarters) const
    {
        const auto a = size_t (fromQuarters * 24000.0), b = size_t (toQuarters * 24000.0);
        double sum = 0.0;
        for (size_t i = a; i < b; ++i)
            sum += double (out[i]) * out[i];
        return float (10.0 * std::log10 (sum / double (b - a) + 1.0e-20));
    }
};

PulseRun runPulse (const dsp::EngineSettings& s, float hz, double quarters = 4.0)
{
    constexpr int block = 256;
    const auto n = size_t (quarters * 24000.0);
    dsp::Engine e;
    e.setSettings (s);
    e.prepare (fs, block);
    e.setClock (0.0, 2.0);
    std::vector<float> l (n, 0.0f), r (n, 0.0f), wl (n), wr (n);
    for (size_t i = 0; i < n; ++i)
        wl[i] = wr[i] = 0.5f * std::sin (2.0f * dsp::pi * hz * float (i) / fs);
    for (size_t i = 0; i < n; i += block)
    {
        e.setClock (std::nullopt, 2.0);
        e.process (l.data() + i, r.data() + i, int (std::min (size_t (block), n - i)), wl.data() + i, wr.data() + i);
    }
    return { l };
}

dsp::EngineSettings withPulse (dsp::PulseTarget target, float depth)
{
    auto s = wetOnly (dsp::Flavour::chewy, 1.0f);
    s.pulse.on = true;
    s.pulse.cycleQuarters = 1.0;
    s.pulse.depth = depth;
    s.pulse.shape = dsp::PulseShape::square;
    s.pulse.target = target;
    return s;
}
} // namespace

TEST_CASE ("Pulse's Level target dips the reverb in time", "[dsp][pulse]")
{
    const auto plain = runPulse (wetOnly (dsp::Flavour::chewy, 1.0f), 1000.0f);
    const auto half = runPulse (withPulse (dsp::PulseTarget::level, 0.5f), 1000.0f);
    const auto full = runPulse (withPulse (dsp::PulseTarget::level, 1.0f), 1000.0f);
    // Beat 3: down for the first quarter of the beat, up in the middle.
    CHECK_THAT (half.levelDb (2.05, 2.2) - plain.levelDb (2.05, 2.2), WithinAbs (-6.02, 0.1));
    CHECK (full.levelDb (2.05, 2.2) - plain.levelDb (2.05, 2.2) < -60.0f);
    CHECK_THAT (full.levelDb (2.3, 2.7) - plain.levelDb (2.3, 2.7), WithinAbs (0.0, 0.01));
}

TEST_CASE ("Pulse's Tone target darkens the reverb in time", "[dsp][pulse]")
{
    const auto plainHi = runPulse (wetOnly (dsp::Flavour::chewy, 1.0f), 6000.0f);
    const auto toneHi = runPulse (withPulse (dsp::PulseTarget::tone, 1.0f), 6000.0f);
    const auto plainLo = runPulse (wetOnly (dsp::Flavour::chewy, 1.0f), 150.0f);
    const auto toneLo = runPulse (withPulse (dsp::PulseTarget::tone, 1.0f), 150.0f);
    CHECK (toneHi.levelDb (2.05, 2.2) - plainHi.levelDb (2.05, 2.2) < -20.0f); // highs cut in the dip
    CHECK (std::abs (toneLo.levelDb (2.05, 2.2) - plainLo.levelDb (2.05, 2.2)) < 1.0f); // lows left alone
    CHECK (std::abs (toneHi.levelDb (2.3, 2.7) - plainHi.levelDb (2.3, 2.7)) < 0.5f); // back up between dips
}

TEST_CASE ("Pulse switched off fades out and leaves the signal as it was", "[dsp][pulse]")
{
    constexpr int block = 128;
    const auto plain = wetOnly (dsp::Flavour::crumbly, 0.8f);
    auto on = withPulse (dsp::PulseTarget::both, 0.8f);
    on.core = plain.core;

    dsp::Engine a, b;
    a.setSettings (plain);
    a.prepare (fs, block);
    b.setSettings (on);
    b.prepare (fs, block);

    auto in = noise (2.0f, 0.3f);
    std::vector<float> wl (in.left), wr (in.right);
    test::Stereo outA (in.size()), outB (in.size());
    bool switched = false;
    for (size_t i = 0; i < in.size(); i += block)
    {
        if (! switched && i >= in.size() / 4)
        {
            b.setSettings (plain);
            switched = true;
        }
        a.setClock (std::nullopt, 2.0);
        b.setClock (std::nullopt, 2.0);
        const int n = int (std::min (in.size() - i, size_t (block)));
        a.process (outA.left.data() + i, outA.right.data() + i, n, wl.data() + i, wr.data() + i);
        b.process (outB.left.data() + i, outB.right.data() + i, n, wl.data() + i, wr.data() + i);
    }
    for (size_t i = in.size() * 3 / 4; i < in.size(); ++i)
    {
        REQUIRE_THAT (outB.left[i], WithinAbs (outA.left[i], 1e-5));
        REQUIRE_THAT (outB.right[i], WithinAbs (outA.right[i], 1e-5));
    }
}

TEST_CASE ("Pulse's Square and Pump edges are smoothed, so they don't click", "[dsp][pulse]")
{
    const auto shape = GENERATE (dsp::PulseShape::square, dsp::PulseShape::pump, dsp::PulseShape::ramp);
    INFO (dsp::pulseShapeNames[size_t (shape)]);
    dsp::Pulse p;
    p.prepare (fs);
    dsp::PulseSettings s;
    s.on = true;
    s.cycleQuarters = 0.25; // 1/16 notes at 174 BPM: the fastest edges there are
    s.depth = 1.0f;
    s.shape = shape;
    p.setSettings (s);
    p.setClock (0.0, 174.0 / 60.0);
    float last = p.next(), biggestStep = 0.0f;
    for (int i = 0; i < int (fs); ++i)
    {
        const float d = p.next();
        biggestStep = std::max (biggestStep, std::abs (d - last));
        last = d;
    }
    CHECK (biggestStep < 0.01f); // no jump of more than 1 % of full scale in one sample
}

TEST_CASE ("Pulse at Depth 0 changes nothing", "[dsp][pulse]")
{
    auto zero = withPulse (dsp::PulseTarget::both, 0.0f);
    const auto plain = runPulse (wetOnly (dsp::Flavour::chewy, 1.0f), 3000.0f);
    const auto none = runPulse (zero, 3000.0f);
    for (size_t i = 0; i < plain.out.size(); ++i)
        REQUIRE_THAT (none.out[i], WithinAbs (plain.out[i], 1e-7));
}
