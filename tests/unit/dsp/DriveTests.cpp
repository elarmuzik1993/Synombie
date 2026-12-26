// The drive (ENG-06): the prototype's curve, off at 0 bit for bit, and no click on the way (R13, R15).
#include "synombie/dsp/Drive.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

using synombie::dsp::Drive;
using synombie::dsp::DriveSettings;
using Catch::Matchers::WithinAbs;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int block = 32;

std::vector<float> sine (std::size_t length, double peak = 0.5)
{
    std::vector<float> x (length);
    for (std::size_t i = 0; i < length; ++i)
        x[i] = static_cast<float> (peak
                                   * std::sin (2.0 * std::numbers::pi * 220.0 * static_cast<double> (i) / sampleRate));
    return x;
}

/** Runs x through the drive in blocks, the settings chosen by each block's first sample. */
template<typename SettingsAt>
std::vector<float> run (Drive& drive, std::vector<float> x, SettingsAt&& settingsAt, Drive::Modulation modulation = {})
{
    auto right = x;
    for (std::size_t at = 0; at < x.size(); at += block)
        drive.process (settingsAt (at), modulation, x.data() + at, right.data() + at,
                       static_cast<int> (std::min<std::size_t> (block, x.size() - at)));
    CHECK (x == right);
    return x;
}

double largestStep (const std::vector<float>& x)
{
    float step = 0.0f;
    for (std::size_t i = 1; i < x.size(); ++i)
        step = std::max (step, std::abs (x[i] - x[i - 1]));
    return static_cast<double> (step);
}
} // namespace

TEST_CASE ("the drive plays the prototype's curve", "[dsp][drive]")
{
    const auto amount = GENERATE (0.01, 0.3, 1.0);
    const auto mix = GENERATE (0.0, 0.5, 1.0);
    CAPTURE (amount, mix);
    Drive drive;
    drive.prepare (sampleRate);
    const auto x = sine (4800);
    const auto y = run (drive, x, [&] (std::size_t) { return DriveSettings { amount, mix }; });
    const auto g = 0.06 * std::pow (350.0, amount);
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const auto dry = static_cast<double> (x[i]);
        REQUIRE_THAT (static_cast<double> (y[i]),
                      WithinAbs (dry * (1.0 - mix) + std::tanh (dry * g) / std::tanh (g) * mix, 1e-6));
    }
}

TEST_CASE ("a touch of drive warms a hot bass, and a full one flattens it", "[dsp][drive]")
{
    // Peaking 9 dB over full scale, as a Reese does. The first curve turned over a third of it into
    // distortion at 0.1, which the user heard as filth (2026-12-24).
    const auto x = sine (48000, 2.8);
    const auto distortion = [&] (double amount)
    {
        Drive drive;
        drive.prepare (sampleRate);
        const auto y = run (drive, x, [&] (std::size_t) { return DriveSettings { amount, 1.0 }; });
        double xx = 0.0, xy = 0.0, yy = 0.0;
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const auto a = static_cast<double> (x[i]), b = static_cast<double> (y[i]);
            xx += a * a;
            xy += a * b;
            yy += b * b;
        }
        return std::sqrt (std::max (0.0, 1.0 - xy * xy / (xx * yy)));
    };
    CHECK (distortion (0.1) < 0.01);
    CHECK (distortion (0.3) > distortion (0.1));
    CHECK (distortion (0.3) < 0.08);
    CHECK (distortion (0.6) > 0.15);
    CHECK (distortion (1.0) > 0.35);
}

TEST_CASE ("at 0 the drive passes the signal through untouched", "[dsp][drive]")
{
    Drive drive;
    drive.prepare (sampleRate);
    const auto x = sine (4800);
    CHECK (run (drive, x, [] (std::size_t) { return DriveSettings {}; }) == x);
}

TEST_CASE ("turning the drive on and off does not click", "[dsp][drive]")
{
    Drive drive;
    drive.prepare (sampleRate);
    const auto x = sine (14400);
    const auto y =
        run (drive, x, [] (std::size_t at) { return DriveSettings { at >= 4800 && at < 9600 ? 0.001 : 0.0, 1.0 }; });
    // Just above 0 the curve already bends this sine a little, spread over 240 samples.
    const auto slope = 0.5 * 2.0 * std::numbers::pi * 220.0 / sampleRate;
    CHECK (largestStep (y) < 1.01 * slope);
    CHECK (std::equal (x.end() - 2400, x.end(), y.end() - 2400)); // off again
}

TEST_CASE ("modulation adds to the amount and stops at the knob's ends", "[dsp][drive]")
{
    const auto x = sine (4800);
    const auto play = [&] (double amount, double offset)
    {
        Drive drive;
        drive.prepare (sampleRate);
        return run (drive, x, [&] (std::size_t) { return DriveSettings { amount, 1.0 }; },
                    { offset, offset, std::abs (offset) > 0.0 });
    };
    CHECK (play (0.25, 0.25) == play (0.5, 0.0));
    CHECK (play (0.5, 3.0) == play (1.0, 0.0));
    CHECK (play (0.5, -3.0) == x); // never above 0, as the prototype's np.any (drive > 0)
}

TEST_CASE ("a routed drive stays on while its modulation passes through 0", "[dsp][drive]")
{
    // The prototype asks once for the whole note; toggling would pump the level each LFO cycle.
    Drive drive;
    drive.prepare (sampleRate);
    std::vector<float> l (block, 0.5f), r (block, 0.5f);
    drive.process ({}, { 0.2, 0.2, true }, l.data(), r.data(), block);
    for (int i = 0; i < 50; ++i)
    {
        std::fill (l.begin(), l.end(), 0.5f);
        std::fill (r.begin(), r.end(), 0.5f);
        drive.process ({}, { 0.0, 0.0, true }, l.data(), r.data(), block);
    }
    CHECK_THAT (static_cast<double> (l.back()), WithinAbs (std::tanh (0.5 * 0.06) / std::tanh (0.06), 1e-6));
}

TEST_CASE ("the drive's output is finite whatever comes in (R36)", "[dsp][drive]")
{
    Drive drive;
    drive.prepare (sampleRate);
    std::vector<float> l { 1.0e30f, -1.0e30f, std::numeric_limits<float>::infinity(), 0.0f }, r = l;
    drive.process ({ 1.0, 0.5 }, {}, l.data(), r.data(), 4);
    CHECK (std::all_of (l.begin(), l.end(), [] (float v) { return std::isfinite (v); }));
}
