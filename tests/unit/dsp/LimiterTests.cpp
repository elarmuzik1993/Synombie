// The output limiter (ENG-16): nothing over the ceiling, nothing touched below it, and a loud bass
// turned down instead of bent out of shape.
#include "synombie/dsp/Limiter.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

using synombie::dsp::Limiter;

namespace
{
std::vector<float> sine (double hz, double peak, double sampleRate, std::size_t length)
{
    std::vector<float> x (length);
    for (std::size_t i = 0; i < length; ++i)
        x[i] =
            static_cast<float> (peak * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / sampleRate));
    return x;
}

float largest (const std::vector<float>& x)
{
    float peak = 0.0f;
    for (const auto v : x)
        peak = std::max (peak, std::abs (v));
    return peak;
}
} // namespace

TEST_CASE ("below the ceiling the limiter changes nothing", "[dsp][limiter]")
{
    Limiter limiter;
    limiter.prepare (48000.0);
    const auto x = sine (65.4, 0.96, 48000.0, 48000);
    auto l = x, r = x;
    limiter.process (l.data(), r.data(), static_cast<int> (l.size()));
    CHECK (l == x);
    CHECK (r == x);
}

TEST_CASE ("nothing leaves the limiter over the ceiling, and both channels turn down together", "[dsp][limiter]")
{
    const auto sampleRate = GENERATE (44100.0, 96000.0);
    Limiter limiter;
    limiter.prepare (sampleRate);
    auto l = sine (65.4, 4.0, sampleRate, 96000);
    auto r = l;
    for (auto& v : r)
        v *= 0.5f;
    limiter.process (l.data(), r.data(), static_cast<int> (l.size()));
    CHECK (largest (l) <= Limiter::ceiling * 1.00001f);
    CHECK (largest (l) > 0.95f);
    for (std::size_t i = 0; i < l.size(); i += 97)
        CHECK (std::abs (r[i] - 0.5f * l[i]) < 1.0e-6f);
}

TEST_CASE ("a loud bass keeps its shape", "[dsp][limiter]")
{
    const auto hz = GENERATE (32.7, 65.4, 130.8);
    Limiter limiter;
    limiter.prepare (48000.0);
    const auto x = sine (hz, 3.0, 48000.0, 96000);
    auto y = x;
    limiter.process (y.data(), nullptr, static_cast<int> (y.size()));

    // What is left of the output after taking out the best scaled copy of the input, once settled.
    double xx = 0.0, xy = 0.0, yy = 0.0;
    for (std::size_t i = 24000; i < x.size(); ++i)
    {
        const auto a = static_cast<double> (x[i]), b = static_cast<double> (y[i]);
        xx += a * a;
        xy += a * b;
        yy += b * b;
    }
    CHECK (std::sqrt (std::max (0.0, 1.0 - xy * xy / (xx * yy))) < 0.01);
}

TEST_CASE ("after a loud moment the level comes back", "[dsp][limiter]")
{
    Limiter limiter;
    limiter.prepare (48000.0);
    auto loud = sine (100.0, 4.0, 48000.0, 4800);
    limiter.process (loud.data(), nullptr, static_cast<int> (loud.size()));
    auto quiet = sine (100.0, 0.5, 48000.0, 48000);
    const auto x = quiet;
    limiter.process (quiet.data(), nullptr, static_cast<int> (quiet.size()));
    CHECK (std::abs (quiet[481]) < 0.5f * std::abs (x[481]) + 1.0e-3f);
    CHECK (std::equal (x.end() - 4800, x.end(), quiet.end() - 4800));
}

TEST_CASE ("the limiter's output is finite whatever comes in (R36)", "[dsp][limiter]")
{
    Limiter limiter;
    limiter.prepare (48000.0);
    std::vector<float> l { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 1.0e30f,
                           0.1f };
    auto r = l;
    limiter.process (l.data(), r.data(), 4);
    for (const auto v : l)
        CHECK ((std::isfinite (v) && std::abs (v) <= Limiter::ceiling * 1.00001f));
    std::vector<float> after (48000 * 20, 0.1f);
    limiter.process (after.data(), nullptr, static_cast<int> (after.size()));
    CHECK (std::abs (after.back() - 0.1f) < 1.0e-6f);
}
