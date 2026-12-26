// The delay (ENG-06): the prototype's feedback comb sample for sample, glides without clicks (R13),
// and a bounded line (R30, R36).
#include "synombie/dsp/Delay.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

using synombie::dsp::Delay;
using synombie::dsp::DelaySettings;
using Catch::Matchers::WithinAbs;

namespace
{
constexpr double sampleRate = 48000.0;

std::vector<float> noise (std::size_t length, std::uint32_t seed)
{
    std::vector<float> x (length);
    for (auto& v : x)
    {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        v = static_cast<float> (static_cast<double> (seed) / 4294967296.0 - 0.5);
    }
    return x;
}

// reference/synthproto/engine.py, render()'s delay.
std::vector<double> prototype (const std::vector<float>& x, std::size_t d, double feedback, double mix)
{
    std::vector<double> kept (x.size()), out (x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const auto in = static_cast<double> (x[i]);
        const auto echo = i >= d ? kept[i - d] : 0.0;
        kept[i] = in + feedback * echo;
        out[i] = in * (1.0 - mix * 0.5) + echo * mix;
    }
    return out;
}

void process (Delay& delay, const DelaySettings& s, std::vector<float>& l, std::vector<float>& r, std::size_t from,
              std::size_t to)
{
    for (auto at = from; at < to; at += 100)
        delay.process (s, l.data() + at, r.data() + at, static_cast<int> (std::min<std::size_t> (100, to - at)));
}
} // namespace

TEST_CASE ("the delay is the prototype's, on each channel", "[dsp][delay]")
{
    const auto ms = GENERATE (1.0, 10.3, 375.0, 2000.0);
    CAPTURE (ms);
    const auto l = noise (110000, 1), r = noise (110000, 2);
    auto outL = l, outR = r;
    Delay delay;
    delay.prepare (sampleRate);
    process (delay, { ms, 0.6, 0.4 }, outL, outR, 0, l.size());

    const auto d = static_cast<std::size_t> (ms * sampleRate / 1000.0);
    const auto expectedL = prototype (l, d, 0.6, 0.4), expectedR = prototype (r, d, 0.6, 0.4);
    double worst = 0.0;
    for (std::size_t i = 0; i < l.size(); ++i)
        worst = std::max ({ worst, std::abs (static_cast<double> (outL[i]) - expectedL[i]),
                            std::abs (static_cast<double> (outR[i]) - expectedR[i]) });
    CHECK (worst < 1e-5);
}

TEST_CASE ("at mix 0 the delay passes the signal through, and still listens", "[dsp][delay]")
{
    const auto x = noise (9600, 3);
    auto l = x, r = x;
    Delay delay;
    delay.prepare (sampleRate);
    process (delay, { 100.0, 0.0, 0.0 }, l, r, 0, x.size());
    CHECK (l == x);

    std::vector<float> quietL (9600), quietR (9600);
    process (delay, { 100.0, 0.0, 1.0 }, quietL, quietR, 0, quietL.size());
    CHECK_THAT (static_cast<double> (quietL[2000]), WithinAbs (static_cast<double> (x[4800 + 2000]), 1e-6));
}

TEST_CASE ("every delay knob glides (R13)", "[dsp][delay]")
{
    std::vector<float> l (48000);
    for (std::size_t i = 0; i < l.size(); ++i)
        l[i] =
            static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * 50.0 * static_cast<double> (i) / sampleRate));
    auto r = l;
    Delay delay;
    delay.prepare (sampleRate);
    process (delay, { 200.0, 0.0, 0.0 }, l, r, 0, 24000);
    process (delay, { 240.0, 0.8, 1.0 }, l, r, 24000, 48000);

    // The time moves 1920 samples in 960, so the echo runs at up to about three times its speed;
    // a jump would step by up to 0.5.
    const auto slope = 0.5 * 2.0 * std::numbers::pi * 50.0 / sampleRate;
    float step = 0.0f;
    for (std::size_t i = 24001; i < 26000; ++i)
        step = std::max (step, std::abs (l[i] - l[i - 1]));
    CHECK (static_cast<double> (step) < 6.0 * slope);
}

TEST_CASE ("reset clears the echoes", "[dsp][delay]")
{
    auto l = noise (4800, 4), r = l;
    Delay delay;
    delay.prepare (sampleRate);
    process (delay, { 50.0, 0.9, 1.0 }, l, r, 0, l.size());
    delay.reset();
    std::fill (l.begin(), l.end(), 0.0f);
    std::fill (r.begin(), r.end(), 0.0f);
    process (delay, { 50.0, 0.9, 1.0 }, l, r, 0, l.size());
    CHECK (std::all_of (l.begin(), l.end(), [] (float v) { return ! (v < 0.0f || v > 0.0f); }));
}

TEST_CASE ("full feedback stays bounded, and a bad sample does not live on (R36)", "[dsp][delay]")
{
    const auto rate = GENERATE (8000.0, 192000.0);
    Delay delay;
    delay.prepare (rate);
    std::vector<float> l (400000, 1.0f), r (400000, 1.0f);
    process (delay, { 2.0, 5.0, 1.0 }, l, r, 0, l.size()); // the feedback is held at 0.95
    CHECK (std::all_of (l.begin(), l.end(), [] (float v) { return std::abs (v) <= 21.0f; }));

    std::vector<float> bad (4000, 0.0f), other (4000, 0.0f);
    bad[0] = std::numeric_limits<float>::quiet_NaN();
    process (delay, { 2.0, 0.5, 1.0 }, bad, other, 0, bad.size());
    CHECK (std::all_of (bad.begin() + 1, bad.end(), [] (float v) { return std::isfinite (v); }));
}
