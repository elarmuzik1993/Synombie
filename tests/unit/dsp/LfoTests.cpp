// The LFO (ENG-04): the prototype's lfo() shapes and rates.
#include "synombie/dsp/Lfo.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

using synombie::dsp::Lfo;
using synombie::dsp::LfoShape;
using Catch::Matchers::WithinAbs;

namespace
{
// reference/synthproto/engine.py, lfo().
double prototype (LfoShape shape, double phase)
{
    switch (shape)
    {
        case LfoShape::sine:
            return std::sin (2.0 * std::numbers::pi * phase);
        case LfoShape::triangle:
            return 1.0 - 4.0 * std::abs (phase - 0.5);
        case LfoShape::saw:
            return 2.0 * phase - 1.0;
        case LfoShape::square:
            return phase < 0.5 ? 1.0 : -1.0;
        default:
            return 0.0; // the random ones have their own test
    }
}
} // namespace

TEST_CASE ("every LFO shape follows the prototype, from phase 0", "[dsp][lfo]")
{
    const auto shape = GENERATE (LfoShape::sine, LfoShape::triangle, LfoShape::saw, LfoShape::square);
    Lfo lfo;
    for (int i = 0; i < 64; ++i)
    {
        CHECK_THAT (lfo.value (shape), WithinAbs (prototype (shape, std::fmod (i / 16.0, 1.0)), 1e-12));
        lfo.advance (1.0 / 16.0);
    }
}

TEST_CASE ("an LFO keeps its phase through a shape change and restarts on reset", "[dsp][lfo]")
{
    Lfo lfo;
    lfo.advance (0.25);
    CHECK_THAT (lfo.value (LfoShape::sine), WithinAbs (1.0, 1e-12));
    CHECK_THAT (lfo.value (LfoShape::saw), WithinAbs (-0.5, 1e-12));
    lfo.advance (3.0); // whole cycles change nothing
    CHECK_THAT (lfo.value (LfoShape::saw), WithinAbs (-0.5, 1e-12));
    lfo.start (0);
    CHECK_THAT (lfo.value (LfoShape::saw), WithinAbs (-1.0, 1e-12));
}

TEST_CASE ("an LFO is read at an offset, and can be placed anywhere in its cycle (ENG-18)", "[dsp][lfo]")
{
    Lfo lfo;
    CHECK_THAT (lfo.value (LfoShape::sine, 0.25), WithinAbs (1.0, 1e-12));
    CHECK_THAT (lfo.value (LfoShape::saw, 1.0), WithinAbs (-1.0, 1e-12)); // a whole cycle on
    CHECK_THAT (lfo.place (7.75), WithinAbs (7.75, 1e-12));
    CHECK_THAT (lfo.value (LfoShape::sine), WithinAbs (-1.0, 1e-12));
    lfo.place (-0.75); // a song's lead-in counts from below zero
    CHECK_THAT (lfo.value (LfoShape::sine), WithinAbs (1.0, 1e-12));
}

TEST_CASE ("random levels are the prototype's (ENG-19)", "[dsp][lfo]")
{
    struct Known
    {
        std::uint32_t seed;
        double cycle, level;
    };
    // From random_level() in reference/synthproto/engine.py.
    for (const auto& known : { Known { 16u, 0.0, 0.438188589643687 }, Known { 16u, 1.0, -0.563592195976526 },
                               Known { 16u, -1.0, 0.972163266036659 }, Known { 17u, 0.0, -0.745245965663344 },
                               Known { 0u, 123456.0, -0.596600118093193 } })
    {
        INFO (known.seed << " " << known.cycle);
        Lfo lfo;
        lfo.start (known.seed);
        lfo.place (known.cycle + 0.5);
        CHECK_THAT (lfo.value (LfoShape::randomStep), WithinAbs (known.level, 1e-9));
        CHECK_THAT (lfo.value (LfoShape::randomSmooth, 0.5), WithinAbs (lfo.value (LfoShape::randomStep, 0.5), 1e-9));
    }
}

TEST_CASE ("random levels spread evenly, and the smooth one has no step (ENG-19)", "[dsp][lfo]")
{
    Lfo lfo;
    lfo.start (16);
    std::array<int, 10> counts {};
    for (int i = 0; i < 20000; ++i)
    {
        const auto level = lfo.value (LfoShape::randomStep);
        REQUIRE (std::abs (level) <= 1.0);
        ++counts[static_cast<std::size_t> (std::min (9.0, (level + 1.0) * 5.0))];
        lfo.advance (1.0);
    }
    for (const auto count : counts)
        CHECK (std::abs (count - 2000) < 200);

    lfo.start (16);
    auto before = lfo.value (LfoShape::randomSmooth);
    double largest = 0.0;
    for (int i = 0; i < 20000; ++i)
    {
        lfo.advance (0.01);
        const auto now = lfo.value (LfoShape::randomSmooth);
        REQUIRE (std::abs (now) <= 1.0);
        largest = std::max (largest, std::abs (now - before));
        before = now;
    }
    CHECK (largest <= 2.0 * 1.5 * 0.01 + 1e-9); // the whole range at the curve's steepest
}
