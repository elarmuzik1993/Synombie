// The LFO (ENG-04): the prototype's lfo() shapes and rates.
#include "synombie/dsp/Lfo.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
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
    }
    return 0.0;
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
    lfo.reset();
    CHECK_THAT (lfo.value (LfoShape::saw), WithinAbs (-1.0, 1e-12));
}
