// The drawn LFO shape (ENG-20): its line, how closely a note follows it, its jumps, and a new drawing
// while a note plays. And an LFO that plays once (ENG-21), measured the same way. Numbers from the prototype's drawn()
// (reference/synthproto/engine.py).
#include "synombie/dsp/VoicePool.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <utility>
#include <vector>

using namespace synombie::dsp;
using Catch::Matchers::WithinAbs;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr double base = 0.5, amount = 0.4; // the level, and how far the LFO moves it

LfoCurve curveOf (std::initializer_list<LfoCurve::Point> points)
{
    LfoCurve curve;
    curve.count = points.size();
    std::copy (points.begin(), points.end(), curve.points.begin());
    return curve;
}

LfoCurve wavy()
{
    return curveOf ({ { 0.0, -1.0, 0.5 }, { 0.25, 1.0 }, { 0.25, 0.0 }, { 0.75, 0.5, -1.0 }, { 1.0, -0.5 } });
}

LfoCurve flat (double y)
{
    return curveOf ({ { 0.0, y }, { 1.0, y } });
}

VoiceSettings moved (LfoShape shape, double rateHz, const LfoCurve& curve)
{
    static const Wavetable sine = []
    {
        std::vector<float> x (Wavetable::frameSize);
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] =
                static_cast<float> (std::sin (2.0 * std::numbers::pi * static_cast<double> (i) / Wavetable::frameSize));
        return Wavetable (x, 1);
    }();
    VoiceSettings s;
    s.filter.enabled = false;
    s.oscillators[0].enabled = true;
    s.oscillators[0].table = &sine;
    s.oscillators[0].settings.level = base;
    s.amp = { 0.5, 1.0, 1.0, 1.0 };
    s.lfos[2] = { shape, rateHz };
    s.curves[2] = curve;
    s.routes.at (ModSource::lfo3, ModTarget::osc1Level) = amount;
    return s;
}

struct Moment
{
    int sample;
    double value; // the LFO's, -1 to 1
};

/** What the LFO did, read from a note: its samples over the same note's with the level still, wherever
    the wave is far enough from 0. `then` takes over from sample `change`, or the note is played again there. */
std::vector<Moment> heard (const VoiceSettings& first, int numSamples, int block, int change = 0,
                           const VoiceSettings* then = nullptr, bool playAgain = false)
{
    auto still = first;
    still.routes = {};
    const auto play = [&] (const VoiceSettings& a, const VoiceSettings& b)
    {
        VoicePool voices;
        voices.prepare (sampleRate);
        voices.noteOn (93, 1.0f);
        std::vector<float> left (static_cast<std::size_t> (numSamples)), right (left.size());
        for (int at = 0; at < numSamples;)
        {
            if (playAgain && at == change)
                voices.noteOn (93, 1.0f);
            const auto n = std::min (block, (at < change ? change : numSamples) - at);
            voices.process (at < change ? a : b, left.data() + at, right.data() + at, n);
            at += n;
        }
        return left;
    };
    const auto wave = play (still, still);
    const auto out = play (first, then != nullptr ? *then : first);
    std::vector<Moment> moments;
    for (int i = 480; i < numSamples; ++i)
        if (const auto w = static_cast<double> (wave[static_cast<std::size_t> (i)]); std::abs (w) > 0.2)
            moments.push_back (
                { i, (static_cast<double> (out[static_cast<std::size_t> (i)]) / w - 1.0) * base / amount });
    REQUIRE (moments.size() > static_cast<std::size_t> (numSamples / 3));
    return moments;
}
} // namespace

TEST_CASE ("a drawn shape goes through its points, bends and jumps as the prototype's does", "[dsp][lfo]")
{
    const auto curve = wavy();
    CHECK_THAT (curve.value (0.0), WithinAbs (-1.0, 1e-12));
    CHECK_THAT (curve.value (0.125), WithinAbs (0.45, 1e-12)); // halfway, a bend of 0.5 is 0.725 there
    CHECK_THAT (curve.value (0.25 - 1e-9), WithinAbs (1.0, 1e-6));
    CHECK_THAT (curve.value (0.25), WithinAbs (0.0, 1e-12));
    CHECK_THAT (curve.value (0.5), WithinAbs (0.25, 1e-12));
    CHECK_THAT (curve.value (0.875), WithinAbs (0.45, 1e-12));
    CHECK_THAT (curve.value (1.0), WithinAbs (-0.5, 1e-12));
}

TEST_CASE ("an undrawn shape is a triangle", "[dsp][lfo]")
{
    Lfo lfo;
    for (int i = 0; i < 64; ++i)
    {
        CHECK_THAT (lfo.value (LfoShape::drawn), WithinAbs (lfo.value (LfoShape::triangle), 1e-12));
        lfo.advance (0.0371);
    }
}

TEST_CASE ("a drawn shape uses all of its points: 16 held steps", "[dsp][lfo]")
{
    LfoCurve curve;
    curve.count = LfoCurve::maxPoints;
    const auto levelOf = [] (std::size_t step) { return static_cast<double> (step * 7 % 16) / 7.5 - 1.0; };
    for (std::size_t i = 0; i < 16; ++i)
        for (std::size_t end = 0; end < 2; ++end)
            curve.points[2 * i + end] = { static_cast<double> (i + end) / 16.0, levelOf (i) };
    for (std::size_t i = 0; i < 16; ++i)
        for (const auto within : { 0.0, 0.5, 0.999 })
            CHECK_THAT (curve.value ((static_cast<double> (i) + within) / 16.0), WithinAbs (levelOf (i), 1e-12));
}

TEST_CASE ("a note follows a drawn shape within 1%, bends too, at any block size (ENG-20)", "[dsp][modulation]")
{
    const auto block = GENERATE (1, 32, 100, 512, 24000);
    CAPTURE (block);
    const auto curve = wavy();
    double worst = 0.0;
    for (const auto& [sample, value] : heard (moved (LfoShape::drawn, 2.0, curve), 24000, block))
    {
        // A jump is a ramp of up to 32 samples, and so is the line past a corner.
        const auto at = std::fmod (2.0 * sample / sampleRate, 1.0);
        const auto chunk = 33.0 * 2.0 / sampleRate;
        if (std::abs (at - 0.25) > chunk)
            worst = std::max (worst, std::abs (value - curve.value (at)));
    }
    CHECK (worst < 0.02); // 1% of -1 to 1
}

TEST_CASE ("a drawn jump takes no longer than a saw's (ENG-20)", "[dsp][modulation]")
{
    // 6 Hz: the cycle ends at sample 8000, the middle of a chunk of 32.
    const auto lengthOf = [] (LfoShape shape, const LfoCurve& curve)
    {
        int length = 0;
        for (const auto& [sample, value] : heard (moved (shape, 6.0, curve), 9000, 512))
            if (sample > 7900 && sample < 8100 && std::abs (value) < 0.95)
                ++length;
        return length;
    };
    const auto saw = lengthOf (LfoShape::saw, {});
    CHECK (saw > 0);
    CHECK (lengthOf (LfoShape::drawn, curveOf ({ { 0.0, -1.0 }, { 1.0, 1.0 } })) <= saw);
}

TEST_CASE ("a new drawing while a note plays fades in over 5 ms (ENG-20)", "[dsp][modulation]")
{
    const auto before = moved (LfoShape::drawn, 1.0, flat (1.0));
    const auto after = moved (LfoShape::drawn, 1.0, flat (-1.0));
    constexpr int change = 9600;
    const auto block = GENERATE (16, 128, 4800);
    CAPTURE (block);

    double last = 1.0;
    int at = 0;
    for (const auto& [sample, value] : heard (before, 14400, block, change, &after))
    {
        const auto done = std::clamp ((sample - change) / 240.0, 0.0, 1.0);
        INFO (sample);
        if (sample - change > 224 && sample - change < 256)
            continue; // the chunk the fade ends in is one line
        if (std::abs (value - (1.0 - 2.0 * done)) > 0.02 || (at > 0 && value > last + 0.01))
            FAIL_CHECK (value << " where " << 1.0 - 2.0 * done << " was due");
        last = value;
        at = sample;
    }
    CHECK (at > change + 4000);
}

TEST_CASE ("an LFO that plays once stays at its end, every shape (ENG-21)", "[dsp][lfo]")
{
    const auto curve = wavy();
    const std::vector<std::pair<LfoShape, double>> ends { { LfoShape::sine, 0.0 },
                                                          { LfoShape::triangle, -1.0 },
                                                          { LfoShape::saw, 1.0 },
                                                          { LfoShape::square, -1.0 },
                                                          { LfoShape::drawn, -0.5 } };
    for (const auto& [shape, end] : ends)
    {
        CAPTURE (static_cast<int> (shape));
        Lfo lfo;
        lfo.start (0);
        for (int i = 0; i < 100; ++i)
        {
            if (i < 40) // 0.975 of the cycle: as ever
                CHECK_THAT (lfo.valueOnce (shape, 0.0, curve), WithinAbs (lfo.value (shape, 0.0, curve), 1e-12));
            else if (i > 40)
                CHECK_THAT (lfo.valueOnce (shape, 0.0, curve), WithinAbs (end, 1e-12));
            lfo.advance (0.025);
        }
    }

    // The start point is where it sets off, so there is less of the cycle left.
    Lfo late;
    late.start (0);
    CHECK_THAT (late.valueOnce (LfoShape::saw, 0.75), WithinAbs (0.5, 1e-12));
    late.advance (0.3);
    CHECK_THAT (late.valueOnce (LfoShape::saw, 0.75), WithinAbs (1.0, 1e-12));

    // The random ones: a held level, and a glide that ends where the second cycle would begin.
    Lfo random, next;
    random.start (7);
    next.start (7);
    next.advance (1.0);
    const auto first = random.value (LfoShape::randomStep), second = next.value (LfoShape::randomStep);
    random.advance (5.5);
    CHECK_THAT (random.valueOnce (LfoShape::randomStep), WithinAbs (first, 1e-12));
    CHECK_THAT (random.valueOnce (LfoShape::randomSmooth), WithinAbs (second, 1e-12));
}

TEST_CASE ("a note plays a shape once and holds its last value, at any block size (ENG-21)", "[dsp][modulation]")
{
    const auto block = GENERATE (1, 100, 512, 24000);
    CAPTURE (block);
    const auto curve = wavy();
    auto s = moved (LfoShape::drawn, 4.0, curve);
    s.lfos[2].start = LfoStart::once;
    double worst = 0.0;
    for (const auto& [sample, value] : heard (s, 36000, block)) // three cycles' time
    {
        const auto at = std::min (4.0 * sample / sampleRate, 1.0);
        if (std::abs (at - 0.25) > 33.0 * 4.0 / sampleRate)
            worst = std::max (worst, std::abs (value - curve.value (at)));
    }
    CHECK (worst < 0.02);
}

TEST_CASE ("a note played again starts its LFO again, without a jump (ENG-21)", "[dsp][modulation]")
{
    const auto up = curveOf ({ { 0.0, -1.0 }, { 1.0, 1.0 } });
    auto s = moved (LfoShape::drawn, 10.0, up);
    s.lfos[2].start = LfoStart::once;
    constexpr int again = 9600; // the cycle took 4800
    double last = 1.0;
    int at = again;
    for (const auto& [sample, value] : heard (s, 19200, 128, again, nullptr, true))
    {
        INFO (sample);
        const auto into = sample - again;
        if (into < 0)
        {
            if (sample > 4840)
                CHECK_THAT (value, WithinAbs (1.0, 0.01));
            continue;
        }
        // 2 to fall in 240 samples is 0.0084 a sample.
        CHECK (std::abs (value - last) <= 0.0095 * (sample - at) + 0.002);
        if (into > 256)
            CHECK_THAT (value, WithinAbs (std::min (into / 2400.0 - 1.0, 1.0), 0.02));
        last = value;
        at = sample;
    }

    // One that restarts with each note but goes on keeps its place, as it always has.
    s.lfos[2].start = LfoStart::note;
    for (const auto& [sample, value] : heard (s, 14000, 128, 7200, nullptr, true))
        if (sample > 7300 && sample < 9500)
            CHECK_THAT (value, WithinAbs ((sample - 4800) / 2400.0 - 1.0, 0.02));
}
