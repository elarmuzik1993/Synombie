// The amp envelope (ENG-03) against the prototype's adsr(), whose formula is written out below:
// the same attack, decay and release, sample for sample.
#include "synombie/dsp/Adsr.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using synombie::dsp::Adsr;

namespace
{
constexpr double rate = 48000.0;

// engine.py's adsr(n_total, n_gate, a_ms, d_ms, s, r_ms, sr).
std::vector<double> prototype (int total, int gate, const Adsr::Params& p)
{
    auto length = [] (double ms) { return std::max (1.0, std::floor (ms * rate / 1000.0)); };
    const auto a = length (p.attackMs), d = length (p.decayMs), r = length (p.releaseMs);
    auto held = [&] (int i)
    {
        if (i < a)
            return i / a;
        return p.sustain + (1.0 - p.sustain) * std::exp (-5.0 * std::max (0.0, (i - a) / d));
    };
    std::vector<double> env (static_cast<std::size_t> (total));
    const auto atGate = held (std::min (gate, total - 1));
    for (int i = 0; i < total; ++i)
        env[static_cast<std::size_t> (i)] = i < gate ? held (i) : atGate * std::exp (-6.9 * (i - gate) / r);
    return env;
}

std::vector<double> run (int total, int gate, const Adsr::Params& p)
{
    Adsr env;
    const auto c = Adsr::coefficients (p, rate);
    env.noteOn();
    std::vector<double> out (static_cast<std::size_t> (total));
    for (int i = 0; i < total; ++i)
    {
        if (i == gate)
            env.noteOff();
        out[static_cast<std::size_t> (i)] = static_cast<double> (env.next (c));
    }
    return out;
}
} // namespace

TEST_CASE ("the envelope follows the prototype's adsr()", "[dsp][envelope]")
{
    const auto p = GENERATE (Adsr::Params { 5, 300, 0.8, 200 }, Adsr::Params { 0.5, 1, 0.0, 1 },
                             Adsr::Params { 100, 50, 0.3, 500 }, Adsr::Params { 40, 2000, 1.0, 20 });
    for (const int gate : { 100, 2400, 24000 }) // released in the attack, the decay, the sustain
    {
        CAPTURE (p.attackMs, p.decayMs, p.sustain, p.releaseMs, gate);
        const auto expected = prototype (48000, gate, p);
        const auto actual = run (48000, gate, p);
        double worst = 0.0;
        for (std::size_t i = 0; i < expected.size(); ++i)
            worst = std::max (worst, std::abs (expected[i] - actual[i]));
        CHECK (worst < Adsr::silence * 1.01); // the prototype goes on below -80 dB; the voice stops
    }
}

TEST_CASE ("attack and decay times are the knob values (ENG-03)", "[dsp][envelope]")
{
    const Adsr::Params p { 50, 400, 0.25, 100 };
    const auto env = run (48000, 48000, p);
    // Full level at the attack time; 1 - (1 - s)(1 - e^-5) of the way to sustain at the decay time.
    CHECK_THAT (env[2400], Catch::Matchers::WithinAbs (1.0, 1e-9));
    CHECK_THAT (env[2400 + 19200], Catch::Matchers::WithinAbs (0.25 + 0.75 * std::exp (-5.0), 1e-6));
}

TEST_CASE ("the envelope ends at -80 dB and frees the voice", "[dsp][envelope]")
{
    Adsr env;
    const auto c = Adsr::coefficients ({ 1, 10, 1.0, 10 }, rate);
    CHECK_FALSE (env.isActive());
    CHECK (env.next (c) == 0.0f);

    env.noteOn();
    for (int i = 0; i < 1000; ++i)
        (void) env.next (c);
    env.noteOff();
    CHECK (env.isReleasing());
    int samples = 0;
    while (env.isActive() && samples < 48000)
    {
        (void) env.next (c);
        ++samples;
    }
    // -60 dB at the release time (480 samples), -80 dB a third later.
    CHECK (samples >= 638);
    CHECK (samples <= 643);
    CHECK (env.next (c) == 0.0f);
}

TEST_CASE ("a note played again attacks from where it is", "[dsp][envelope]")
{
    Adsr env;
    const auto c = Adsr::coefficients ({ 10, 100, 0.5, 100 }, rate);
    env.noteOn();
    for (int i = 0; i < 48000; ++i)
        (void) env.next (c);
    env.noteOff();
    for (int i = 0; i < 2400; ++i)
        (void) env.next (c);
    const auto before = env.next (c);
    env.noteOn();
    (void) env.next (c); // the level the release left
    const auto after = env.next (c);
    CHECK (after > before);
    CHECK (after - before < 0.01f); // one attack step of 480, not a jump to zero
}
