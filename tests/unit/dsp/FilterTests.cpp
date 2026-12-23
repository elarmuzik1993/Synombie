// The filter (ENG-02): its response equals the prototype's RBJ biquads (engine.py _biquad, with
// the prototype's Q), the -3 dB point is the cutoff, the cutoff glides under 0.01 octave a sample
// (ENG-07), a mode change fades over 5 ms (R15), and full resonance stays finite (R36).
#include "synombie/dsp/Filter.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <vector>

using namespace synombie::dsp;

namespace
{
constexpr double rate = 48000.0;
constexpr double pi = std::numbers::pi;

// The prototype's biquad magnitude at f: _biquad(kind, fc, q) evaluated on the unit circle, squared
// for lp24's two stages.
double prototypeGain (FilterMode mode, double fc, double resonance, double f)
{
    const auto q = filterQ (mode, resonance);
    fc = std::min (fc, 0.45 * rate);
    const auto w0 = 2.0 * pi * fc / rate, cw = std::cos (w0), sw = std::sin (w0), alpha = sw / (2.0 * q);
    double b[3];
    if (mode == FilterMode::hp12)
        b[0] = (1 + cw) / 2, b[1] = -(1 + cw), b[2] = (1 + cw) / 2;
    else if (mode == FilterMode::bp12)
        b[0] = alpha, b[1] = 0.0, b[2] = -alpha;
    else
        b[0] = (1 - cw) / 2, b[1] = 1 - cw, b[2] = (1 - cw) / 2;
    const double a[3] = { 1 + alpha, -2 * cw, 1 - alpha };
    const auto z = std::polar (1.0, -2.0 * pi * f / rate); // z^-1
    const auto h = (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z);
    return mode == FilterMode::lp24 ? std::norm (h) : std::abs (h);
}

FilterControl::Plan steadyPlan (FilterMode mode, double fc, double resonance)
{
    FilterControl::Plan plan;
    plan.from = plan.to = mode;
    plan.coefficients.fill (SvfCoefficients::make (fc, filterQ (mode, resonance), rate));
    plan.toWeight.fill (1.0f);
    return plan;
}

// Steady-state gain at f: the RMS ratio of a sine through the filter, after it settles.
double measuredGain (FilterMode mode, double fc, double resonance, double f)
{
    VoiceFilter filter;
    const auto plan = steadyPlan (mode, fc, resonance);
    const int n = 48000, settle = 24000;
    double in = 0.0, out = 0.0;
    std::vector<float> l (FilterControl::maxChunk), r (FilterControl::maxChunk);
    for (int start = 0; start < n; start += FilterControl::maxChunk)
    {
        for (int i = 0; i < FilterControl::maxChunk; ++i)
            l[static_cast<std::size_t> (i)] = r[static_cast<std::size_t> (i)] =
                static_cast<float> (std::sin (2.0 * pi * f * (start + i) / rate));
        std::vector<float> x = l;
        filter.process (l.data(), r.data(), FilterControl::maxChunk, plan);
        if (start >= settle)
            for (int i = 0; i < FilterControl::maxChunk; ++i)
            {
                in += static_cast<double> (x[static_cast<std::size_t> (i)] * x[static_cast<std::size_t> (i)]);
                out += static_cast<double> (l[static_cast<std::size_t> (i)] * l[static_cast<std::size_t> (i)]);
            }
    }
    return std::sqrt (out / in);
}

double cutoffOf (const SvfCoefficients& c)
{
    return std::atan (c.a2 / c.a1) * rate / pi; // g = a2 / a1 = tan(pi fc / sr)
}
} // namespace

TEST_CASE ("every mode's response is the prototype's biquad", "[dsp][filter]")
{
    const auto mode = GENERATE (FilterMode::lp12, FilterMode::lp24, FilterMode::hp12, FilterMode::bp12);
    for (const double fc : { 200.0, 2000.0, 12000.0 })
        for (const double res : { 0.0, 0.5, 1.0 })
            for (const double f : { 50.0, 0.5 * fc, fc, 2.0 * fc, 15000.0 })
            {
                if (f >= 0.45 * rate)
                    continue;
                CAPTURE (static_cast<int> (mode), fc, res, f);
                const auto expected = prototypeGain (mode, fc, res, f);
                // 0.1 dB, or -100 dB where the response is that deep
                CHECK_THAT (measuredGain (mode, fc, res, f),
                            Catch::Matchers::WithinRel (expected, 0.012)
                                || Catch::Matchers::WithinAbs (expected, 1e-5));
            }
}

TEST_CASE ("the -3 dB point is the cutoff (ENG-02)", "[dsp][filter]")
{
    // With no resonance lp12 and hp12 are Butterworth: -3 dB at the cutoff. lp24 is two of them,
    // as the prototype builds it: -6 dB there. bp12 peaks at 0 dB at the cutoff.
    for (const double fc : { 100.0, 1000.0, 8000.0 })
    {
        CAPTURE (fc);
        const auto halfPower = 1.0 / std::numbers::sqrt2;
        for (const auto mode : { FilterMode::lp12, FilterMode::hp12 })
        {
            CHECK_THAT (measuredGain (mode, fc, 0.0, fc), Catch::Matchers::WithinRel (halfPower, 0.01));
            // within 5% of the cutoff, the gain is still on the right side of -3 dB
            const auto inside = mode == FilterMode::lp12 ? 0.95 * fc : 1.05 * fc;
            const auto outside = mode == FilterMode::lp12 ? 1.05 * fc : 0.95 * fc;
            CHECK (measuredGain (mode, fc, 0.0, inside) > halfPower);
            CHECK (measuredGain (mode, fc, 0.0, outside) < halfPower);
        }
        CHECK_THAT (measuredGain (FilterMode::lp24, fc, 0.0, fc), Catch::Matchers::WithinRel (0.5, 0.01));
        CHECK_THAT (measuredGain (FilterMode::bp12, fc, 0.0, fc), Catch::Matchers::WithinRel (1.0, 0.01));
    }
}

TEST_CASE ("off passes the signal through untouched", "[dsp][filter]")
{
    CHECK_THAT (measuredGain (FilterMode::off, 200.0, 1.0, 5000.0), Catch::Matchers::WithinRel (1.0, 1e-6));
}

TEST_CASE ("a cutoff jump glides under 0.01 octave a sample (ENG-07)", "[dsp][filter]")
{
    FilterControl control;
    control.prepare (rate);
    FilterSettings s;
    s.cutoffHz = 100.0;
    control.aim (s);
    FilterControl::Plan plan;
    control.plan (plan, 32);
    CHECK_THAT (cutoffOf (plan.coefficients[0]), Catch::Matchers::WithinRel (100.0, 1e-9));

    s.cutoffHz = 10000.0;
    control.aim (s);
    double last = cutoffOf (plan.coefficients[31]), largest = 0.0;
    for (int chunk = 0; chunk < 40; ++chunk)
    {
        control.plan (plan, 32);
        for (const auto& c : plan.coefficients)
        {
            const auto fc = cutoffOf (c);
            largest = std::max (largest, std::abs (std::log2 (fc / last)));
            last = fc;
        }
    }
    CHECK (largest < 0.01);
    CHECK_THAT (last, Catch::Matchers::WithinRel (10000.0, 1e-6)); // there after 20 ms
}

TEST_CASE ("a mode change fades over 5 ms (R15)", "[dsp][filter]")
{
    FilterControl control;
    control.prepare (rate);
    FilterSettings s;
    control.aim (s);
    FilterControl::Plan plan;
    control.plan (plan, 32);
    CHECK (plan.from == FilterMode::lp24);
    CHECK (plan.to == FilterMode::lp24);

    s.type = FilterMode::hp12;
    control.aim (s);
    std::vector<float> weights;
    for (int chunk = 0; chunk < 10; ++chunk)
    {
        control.plan (plan, 32);
        if (chunk == 0)
        {
            CHECK (plan.from == FilterMode::lp24);
            CHECK (plan.to == FilterMode::hp12);
        }
        weights.insert (weights.end(), plan.toWeight.begin(), plan.toWeight.end());
    }
    CHECK (weights[0] == 0.0f);
    CHECK_THAT (static_cast<double> (weights[120]), Catch::Matchers::WithinAbs (0.5, 0.01));
    CHECK (weights[240] == 1.0f);
    for (std::size_t i = 1; i < weights.size(); ++i)
        REQUIRE (weights[i] - weights[i - 1] <= 1.0f / 240.0f + 1e-6f);
    CHECK (plan.from == FilterMode::hp12); // the fade is over

    SECTION ("turning the filter off fades to the dry signal")
    {
        s.enabled = false;
        control.aim (s);
        control.plan (plan, 32);
        CHECK (plan.to == FilterMode::off);
        CHECK (plan.from == FilterMode::hp12);
    }
}

TEST_CASE ("a mode change during a fade waits for its end (R15)", "[dsp][filter]")
{
    FilterControl control;
    control.prepare (rate);
    FilterSettings s;
    control.aim (s);
    FilterControl::Plan plan;
    control.plan (plan, 32);

    // A new mode every 32 samples: what is heard of each still moves by at most a fade's step.
    const FilterMode modes[] { FilterMode::hp12, FilterMode::lp12, FilterMode::bp12, FilterMode::lp24 };
    std::array<float, 5> before {};
    before[static_cast<std::size_t> (FilterMode::lp24)] = 1.0f;
    float largest = 0.0f;
    for (std::size_t chunk = 0; chunk < 200; ++chunk)
    {
        s.type = modes[chunk % 4];
        control.aim (s);
        control.plan (plan, 32);
        for (const auto weight : plan.toWeight)
        {
            std::array<float, 5> now {};
            now[static_cast<std::size_t> (plan.from)] += 1.0f - weight;
            now[static_cast<std::size_t> (plan.to)] += weight;
            for (std::size_t m = 0; m < now.size(); ++m)
                largest = std::max (largest, std::abs (now[m] - before[m]));
            before = now;
        }
    }
    CHECK (largest <= 1.0f / 240.0f + 1e-6f);

    // The last one asked for is where it ends.
    s.type = FilterMode::bp12;
    for (int chunk = 0; chunk < 20; ++chunk)
    {
        control.aim (s);
        control.plan (plan, 32);
    }
    CHECK (plan.from == FilterMode::bp12);
    CHECK (plan.to == FilterMode::bp12);
}

TEST_CASE ("full resonance with a racing cutoff stays finite and bounded (R36)", "[dsp][filter]")
{
    VoiceFilter filter;
    FilterControl::Plan plan;
    plan.from = plan.to = FilterMode::lp12;
    plan.toWeight.fill (1.0f);
    std::vector<float> l (FilterControl::maxChunk), r (FilterControl::maxChunk);
    float largest = 0.0f;
    for (int chunk = 0; chunk < 3000; ++chunk)
    {
        for (int i = 0; i < FilterControl::maxChunk; ++i)
        {
            // the cutoff jumps between 20 Hz and 20 kHz every sample, under a full-scale square
            plan.coefficients[static_cast<std::size_t> (i)] =
                SvfCoefficients::make ((chunk + i) % 2 == 0 ? 20.0 : 20000.0, filterQ (FilterMode::lp12, 1.0), rate);
            l[static_cast<std::size_t> (i)] = r[static_cast<std::size_t> (i)] = (chunk / 4) % 2 == 0 ? 1.0f : -1.0f;
        }
        filter.process (l.data(), r.data(), FilterControl::maxChunk, plan);
        for (const auto v : l)
        {
            REQUIRE (std::isfinite (v));
            largest = std::max (largest, std::abs (v));
        }
    }
    CHECK (largest < 100.0f);
}
