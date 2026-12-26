// The wavetable oscillator (ENG-01): pitch, tune, level, unison and spread, as the prototype's
// render() plays them; deterministic from its seed (R37). Its allocation check comes with the
// voice, in the processor's processBlock tests.
#include "synombie/dsp/WavetableOscillator.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

using synombie::dsp::Wavetable;
using synombie::dsp::WavetableOscillator;

namespace
{
constexpr double rate = 48000.0;

const Wavetable& sineTable()
{
    static const Wavetable table = []
    {
        std::vector<float> x (Wavetable::frameSize);
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] =
                static_cast<float> (std::sin (2.0 * std::numbers::pi * static_cast<double> (i) / Wavetable::frameSize));
        return Wavetable (x, 1);
    }();
    return table;
}

struct Stereo
{
    std::vector<float> left, right;
};

Stereo play (const Wavetable* table, const WavetableOscillator::Settings& s, double hertz, int n,
             std::uint32_t seed = 1)
{
    WavetableOscillator osc;
    osc.prepare (rate);
    osc.start (hertz, seed);
    Stereo out { std::vector<float> (static_cast<std::size_t> (n)), std::vector<float> (static_cast<std::size_t> (n)) };
    for (int at = 0; at < n; at += 64) // in blocks, as the voice will call it
        osc.process (table, s, out.left.data() + at, out.right.data() + at, std::min (64, n - at));
    return out;
}

// Frequency from rising zero crossings, interpolated, across the whole signal.
double frequency (const std::vector<float>& x)
{
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (std::size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const auto t = static_cast<double> (i - 1) + static_cast<double> (-x[i - 1] / (x[i] - x[i - 1]));
            if (first < 0.0)
                first = t;
            else
                ++crossings;
            last = t;
        }
    return crossings > 0 ? crossings * rate / (last - first) : 0.0;
}

double rms (const std::vector<float>& x)
{
    double s = 0.0;
    for (auto v : x)
        s += static_cast<double> (v) * static_cast<double> (v);
    return std::sqrt (s / static_cast<double> (x.size()));
}
} // namespace

TEST_CASE ("the oscillator plays the note's pitch, tuned by semitones and cents", "[dsp][oscillator]")
{
    WavetableOscillator::Settings s;
    CHECK_THAT (frequency (play (&sineTable(), s, 440.0, 48000).left), Catch::Matchers::WithinRel (440.0, 1e-4));

    s.semitones = 12;
    CHECK_THAT (frequency (play (&sineTable(), s, 440.0, 48000).left), Catch::Matchers::WithinRel (880.0, 1e-4));

    s.semitones = -7;
    s.fineCents = 50.0;
    const auto expected = 440.0 * std::exp2 (-6.5 / 12.0);
    CHECK_THAT (frequency (play (&sineTable(), s, 440.0, 48000).left), Catch::Matchers::WithinRel (expected, 1e-4));
}

TEST_CASE ("one centred voice plays level times one on both sides", "[dsp][oscillator]")
{
    // The prototype's gain: level / sqrt(1) * sqrt(2), panned at the centre by equal power: level.
    WavetableOscillator::Settings s;
    s.level = 0.5;
    const auto out = play (&sineTable(), s, 220.0, 48000);
    CHECK_THAT (rms (out.left), Catch::Matchers::WithinRel (0.5 / std::numbers::sqrt2, 1e-3));
    CHECK (out.left == out.right);

    s.level = 0.0;
    CHECK (rms (play (&sineTable(), s, 220.0, 4800).left) == 0.0);
}

TEST_CASE ("unison voices spread across the stereo field and keep the level", "[dsp][oscillator]")
{
    WavetableOscillator::Settings s;
    s.unisonVoices = 7;
    s.unisonDetuneCents = 30.0;
    s.stereoSpread = 1.0;
    const auto wide = play (&sineTable(), s, 220.0, 96000);
    CHECK (wide.left != wide.right);

    // Detuned voices add as noise does: the mean power stays near one voice's.
    const auto power = rms (wide.left) * rms (wide.left) + rms (wide.right) * rms (wide.right);
    CHECK_THAT (power, Catch::Matchers::WithinRel (2.0 * 0.7 * 0.7 / 2.0, 0.25));

    s.stereoSpread = 0.0;
    const auto narrow = play (&sineTable(), s, 220.0, 4800);
    CHECK (narrow.left == narrow.right);
}

TEST_CASE ("the same seed gives the same samples, another seed other phases", "[dsp][oscillator]")
{
    WavetableOscillator::Settings s;
    s.unisonVoices = 5;
    CHECK (play (&sineTable(), s, 330.0, 2048, 7).left == play (&sineTable(), s, 330.0, 2048, 7).left);
    CHECK (play (&sineTable(), s, 330.0, 2048, 7).left != play (&sineTable(), s, 330.0, 2048, 8).left);
}

TEST_CASE ("the oscillator adds into the buffers and is silent without a table", "[dsp][oscillator]")
{
    WavetableOscillator osc;
    osc.prepare (rate);
    osc.start (440.0, 3);
    std::vector<float> left (256, 1.0f), right (256, 1.0f);
    osc.process (nullptr, {}, left.data(), right.data(), 256);
    CHECK (std::all_of (left.begin(), left.end(), [] (float v) { return v == 1.0f; }));

    osc.process (&sineTable(), {}, left.data(), right.data(), 256);
    CHECK (std::any_of (left.begin(), left.end(), [] (float v) { return v != 1.0f; }));
}

TEST_CASE ("a high note keeps its harmonics under Nyquist", "[dsp][oscillator]")
{
    // A saw at 5 kHz: only harmonics 1 to 4 fit under 0.45 of the rate. A saw with every harmonic
    // would fold back below the fundamental; this one has nothing there.
    std::vector<float> saw (Wavetable::frameSize);
    for (std::size_t i = 0; i < saw.size(); ++i)
        saw[i] = 2.0f * static_cast<float> (i) / Wavetable::frameSize - 1.0f;
    const Wavetable table (saw, 1);
    const auto out = play (&table, {}, 5000.0, 48000).left;

    // Energy at 1 kHz, below the fundamental, by a single-bin DFT: zero but for leakage.
    auto bin = [&] (double hz)
    {
        double re = 0.0, im = 0.0;
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const auto w = 2.0 * std::numbers::pi * hz * static_cast<double> (i) / rate;
            re += static_cast<double> (out[i]) * std::cos (w);
            im += static_cast<double> (out[i]) * std::sin (w);
        }
        return std::hypot (re, im) * 2.0 / static_cast<double> (out.size());
    };
    CHECK (bin (5000.0) > 0.1);
    CHECK (bin (1000.0) < 1e-3);
    CHECK (bin (4000.0) < 1e-3); // 48 - 11 * 4 = 4 kHz: where harmonic 11 would fold
}

TEST_CASE ("a pitch above the sample rate folds down, and one that is no number is silent (R36)", "[dsp][oscillator]")
{
    WavetableOscillator::Settings s;
    s.unisonVoices = 1;
    const auto folded = play (&sineTable(), s, 3.25 * rate, 4800); // 3.25 cycles a sample sound as 0.25
    CHECK_THAT (frequency (folded.left), Catch::Matchers::WithinRel (0.25 * rate, 1e-3));

    for (const auto hertz : { std::nan (""), HUGE_VAL })
    {
        const auto none = play (&sineTable(), s, hertz, 256);
        CHECK (std::all_of (none.left.begin(), none.left.end(), [] (float x) { return ! (x < 0.0f || x > 0.0f); }));
        CHECK (std::none_of (none.left.begin(), none.left.end(), [] (float x) { return std::isnan (x); }));
    }
}
