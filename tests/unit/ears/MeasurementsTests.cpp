// The ears on signals whose answer is known exactly (TEST-PLAN "ears accuracy"), the cases of
// reference/tests/test_ears_accuracy.py, and against the prototype on one rich sound:
// tests/fixtures/ears/measurements.txt is written by `python tests/fixtures/ears/generate.py`.
#include "synombie/ears/Measurements.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <map>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace synombie;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
constexpr double rate = 48000.0;
constexpr double tau = 2.0 * std::numbers::pi;

/** `value` of the time in seconds, sampled. */
template<typename Function>
std::vector<float> signal (double seconds, Function&& value, double sampleRate = rate)
{
    std::vector<float> out (static_cast<std::size_t> (seconds * sampleRate));
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<float> (value (static_cast<double> (i) / sampleRate));
    return out;
}

ears::Measurements measureMono (const std::vector<float>& s, double hold = 1.0, double sampleRate = rate)
{
    return ears::measure ({ s, s }, hold, sampleRate);
}

std::vector<float> tone (double hz = 440.0)
{
    return signal (2.0, [hz] (double t) { return std::sin (tau * hz * t); });
}
} // namespace

TEST_CASE ("the attack of a linear ramp is 90 % of its length", "[ears]")
{
    const auto attack = GENERATE (20.0, 100.0, 400.0);
    const auto s = signal (2.0, [attack] (double t)
                           { return std::min (1.0, t / (attack / 1000.0)) * std::sin (tau * 440.0 * t); });
    CHECK_THAT (measureMono (s).attackMs, WithinAbs (0.9 * attack, 5.0) || WithinRel (0.9 * attack, 0.05));
    CHECK (measureMono (tone()).attackMs < 10.0);
}

TEST_CASE ("the release is the time to -40 dB", "[ears]")
{
    const auto release = GENERATE (100.0, 500.0, 900.0);
    const auto s = signal (2.2,
                           [release] (double t)
                           {
                               const auto level = t < 1.0 ? 1.0 : std::pow (0.01, (t - 1.0) / (release / 1000.0));
                               return level * std::sin (tau * 440.0 * t);
                           });
    const auto m = measureMono (s);
    CHECK_FALSE (m.releaseTruncated);
    CHECK_THAT (m.releaseMs, WithinAbs (release, 5.0) || WithinRel (release, 0.05));
    CHECK (measureMono (tone()).releaseTruncated); // it never falls
}

TEST_CASE ("a pure tone's centroid is its frequency", "[ears]")
{
    const auto hz = GENERATE (250.0, 1000.0, 4000.0);
    CHECK_THAT (measureMono (tone (hz)).centroidHz, WithinRel (hz, 0.03));
}

TEST_CASE ("pitch is within 1 % from 41 Hz to 1.76 kHz", "[ears]")
{
    const auto sampleRate = GENERATE (44100.0, 48000.0);
    const auto hz = GENERATE (41.2, 55.0, 65.4, 130.8, 220.0, 880.0, 1760.0);
    const auto s = signal (2.0, [hz] (double t) { return std::sin (tau * hz * t); }, sampleRate);
    const auto m = measureMono (s, 1.0, sampleRate);
    REQUIRE (m.pitchHz.has_value());
    CHECK_THAT (*m.pitchHz, WithinRel (hz, 0.01));
}

TEST_CASE ("pitch holds when detuned voices cancel the fundamental for a moment", "[ears]")
{
    // Right where the pitch is measured, under a resonant eighth harmonic, without and with a saw an
    // octave down: what a Reese bass on C2 did (it read 546 Hz).
    const auto sampleRate = GENERATE (44100.0, 48000.0);
    const auto hz = GENERATE (41.2, 65.4, 73.4, 98.0);
    const auto sub = GENERATE (0.0, 0.2);
    CAPTURE (sampleRate, hz, sub);
    const auto s = signal (
        2.0,
        [hz, sub] (double t)
        {
            const auto beat = std::sin (0.5 * tau * (t - 0.44));
            return (beat + sub) * std::sin (tau * hz * t) + 0.35 * std::sin (tau * 8.0 * hz * t)
                + sub * std::sin (0.5 * tau * hz * t);
        },
        sampleRate);
    const auto m = measureMono (s, 1.5, sampleRate);
    REQUIRE (m.pitchHz.has_value());
    CHECK_THAT (*m.pitchHz, WithinRel (hz, 0.02) || WithinRel (0.5 * hz, 0.02));
}

TEST_CASE ("the balance is the share of lows and highs, in the middle and at the sides", "[ears]")
{
    const auto low = tone (60.0), high = tone (2000.0);
    auto left = low, right = low; // the high tone is only in the side
    for (std::size_t i = 0; i < low.size(); ++i)
    {
        left[i] += high[i];
        right[i] -= high[i];
    }
    const auto m = ears::measure ({ left, right }, 1.0, rate);
    CHECK_THAT (m.lowEndDb, WithinAbs (-3.0, 0.15));
    CHECK_THAT (m.highEndDb, WithinAbs (-3.0, 0.15));
    CHECK_THAT (measureMono (low).lowEndDb, WithinAbs (0.0, 0.05));
    CHECK (measureMono (low).highEndDb < -40.0);
}

TEST_CASE ("the movement rate is the rate of an amplitude modulation", "[ears]")
{
    const auto hz = GENERATE (0.5, 2.0, 6.0);
    const auto s =
        signal (4.0, [hz] (double t) { return (1.0 + 0.5 * std::sin (tau * hz * t)) * std::sin (tau * 440.0 * t); });
    const auto m = measureMono (s, 4.0);
    REQUIRE (m.movementRateHz.has_value());
    CHECK_THAT (*m.movementRateHz, WithinRel (hz, 0.1));
    CHECK_THAT (m.summary, ContainsSubstring ("level movement"));

    const auto still = measureMono (tone());
    CHECK_FALSE (still.movementRateHz.has_value());
    CHECK_THAT (still.summary, ContainsSubstring ("static"));
}

TEST_CASE ("vibrato reads its depth and rate, on a sine and a saw (EAR-05)", "[ears][pitch]")
{
    const auto sampleRate = GENERATE (44100.0, 48000.0);
    const auto hz = GENERATE (65.4, 440.0, 1318.5, 1760.0);
    const auto swing = GENERATE (5.0, 6.0, 7.0);
    const auto saw = GENERATE (false, true);
    CAPTURE (sampleRate, hz, swing, saw);
    for (const auto cents : { 10.0, 30.0, 100.0 })
    {
        INFO (cents << " cents");
        double cycles = 0.0;
        const auto partials = saw ? static_cast<int> (9000.0 / hz) : 1;
        const auto s = signal (
            2.0,
            [&] (double t)
            {
                cycles += hz * std::exp2 (cents * std::sin (tau * swing * t) / 1200.0) / sampleRate;
                double sum = 0.0;
                for (int k = 1; k <= partials; ++k)
                    sum += std::sin (tau * k * cycles) / k;
                return 0.4 * sum;
            },
            sampleRate);
        const auto m = measureMono (s, 1.0, sampleRate);
        REQUIRE (m.pitchHz.has_value());
        CHECK_THAT (*m.pitchHz, WithinRel (hz, 0.07)); // the right octave, wherever the swing is
        REQUIRE (m.pitchMovementCents.has_value());
        REQUIRE (m.pitchMovementHz.has_value());
        CHECK_THAT (*m.pitchMovementCents, WithinAbs (cents, 3.0));
        CHECK_THAT (*m.pitchMovementHz, WithinRel (swing, 0.05));
        CHECK_THAT (m.summary, ContainsSubstring ("cents each way") && ! ContainsSubstring ("static"));
    }
}

TEST_CASE ("a still pitch does not move, whatever the level does (EAR-05)", "[ears][pitch]")
{
    const auto hz = GENERATE (65.4, 440.0, 1760.0);
    CAPTURE (hz);
    const auto wobbling =
        signal (2.0, [hz] (double t) { return (1.0 + 0.8 * std::sin (tau * 5.0 * t)) * std::sin (tau * hz * t); });
    for (const auto& s : { tone (hz), wobbling })
    {
        const auto m = measureMono (s);
        REQUIRE (m.pitchMovementCents.has_value());
        CHECK_THAT (*m.pitchMovementCents, WithinAbs (0.0, 1e-9));
        CHECK_FALSE (m.pitchMovementHz.has_value());
    }
    const auto gone = signal (4.0, [hz] (double t) { return std::exp (-t / 0.05) * std::sin (tau * hz * t); });
    CHECK_FALSE (measureMono (gone, 3.0).pitchMovementHz.has_value()); // over long before the note-off
}

TEST_CASE ("detuned voices are not vibrato (EAR-05)", "[ears][pitch]")
{
    using Voices = std::pair<int, double>; // how many, and the outer ones' detune in cents
    const auto [count, detune] =
        GENERATE (Voices { 2, 10.0 }, Voices { 3, 12.0 }, Voices { 5, 15.0 }, Voices { 7, 28.0 });
    const auto hz = GENERATE (110.0, 220.0, 440.0, 880.0);
    const auto voices = count;
    const auto cents = detune;
    CAPTURE (voices, cents, hz);
    const auto s = signal (3.0,
                           [=] (double t)
                           {
                               double sum = 0.0;
                               for (int v = 0; v < voices; ++v)
                               {
                                   const auto off = cents * (2.0 * v / (voices - 1) - 1.0);
                                   sum += std::sin (tau * (hz * std::exp2 (off / 1200.0) * t + 0.37 * v * v));
                               }
                               return sum / voices;
                           });
    for (const auto hold : { 1.0, 2.0, 3.0 })
        CHECK_FALSE (measureMono (s, hold).pitchMovementHz.has_value());
}

TEST_CASE ("width is the side over the mid", "[ears]")
{
    const auto left = tone();
    auto right = left;
    CHECK (ears::measure ({ left, right }, 1.0, rate).stereoWidth < 1e-3);
    for (auto& v : right)
        v *= 0.5f; // side 0.25, mid 0.75
    CHECK_THAT (ears::measure ({ left, right }, 1.0, rate).stereoWidth, WithinRel (1.0 / 3.0, 0.01));
}

TEST_CASE ("noisiness tells noise from a tone", "[ears]")
{
    std::minstd_rand random (1);
    std::vector<float> noise (static_cast<std::size_t> (2.0 * rate));
    for (auto& v : noise)
        v = static_cast<float> (random()) / static_cast<float> (std::minstd_rand::max()) - 0.5f;
    CHECK (measureMono (noise).noisiness > 0.3);
    CHECK_THAT (measureMono (noise).summary, ContainsSubstring ("noisy"));
    CHECK (measureMono (tone()).noisiness < 0.05);
}

TEST_CASE ("silence, clipping and very short sounds are answered, not crashed on", "[ears]")
{
    const auto quiet = measureMono (std::vector<float> (48000, 0.0f));
    CHECK (quiet.silent);
    CHECK_THAT (quiet.summary, ContainsSubstring ("Silent"));
    CHECK (measureMono ({}).silent);

    const auto loud = measureMono (signal (1.0, [] (double t) { return 1.5 * std::sin (tau * 440.0 * t); }));
    CHECK (loud.clipping);
    CHECK_THAT (loud.summary, ContainsSubstring ("CLIPPING"));

    for (const auto length : { 1u, 2u, 300u, 2049u })
        CHECK_FALSE (measureMono (std::vector<float> (length, 0.5f)).silent);

    // Left and right cancel: no mid at all, but it is not silence.
    const auto left = tone();
    auto right = left;
    for (auto& v : right)
        v = -v;
    CHECK (std::isfinite (ears::measure ({ left, right }, 1.0, rate).stereoWidth));
}

TEST_CASE ("attack and release come from the timing render when there is one", "[ears]")
{
    const auto slow = signal (2.0, [] (double t) { return std::min (1.0, t / 0.4) * std::sin (tau * 440.0 * t); });
    const auto fast = tone();
    CHECK (ears::measure ({ slow, slow }, 1.0, rate).attackMs > 300.0);
    CHECK (ears::measure ({ slow, slow }, 1.0, rate, { fast, fast }).attackMs < 10.0);
}

TEST_CASE ("every measure of a rich sound equals the prototype's", "[ears]")
{
    // The formula of tests/fixtures/ears/generate.py.
    const auto richNote = [] (double phase)
    {
        return signal (3.0,
                       [phase] (double t)
                       {
                           const auto tilt = 1.5 + 0.5 * std::sin (tau * 2.0 * t);
                           const auto amp = std::min (1.0, t / 0.05) * (t >= 2.0 ? std::exp (-(t - 2.0) / 0.08) : 1.0);
                           const auto cycles = 110.0 * t + 0.06 * std::sin (tau * 5.0 * t);
                           double sum = 0.0;
                           for (int k = 1; k <= 20; ++k)
                               sum += 0.3 * std::pow (k, -tilt) * std::sin (tau * k * cycles + phase * k);
                           return sum * amp;
                       });
    };
    const auto left = richNote (0.0), right = richNote (0.3);
    const auto m = ears::measure ({ left, right }, 2.0, rate);
    REQUIRE (m.movementRateHz.has_value());
    REQUIRE (m.pitchHz.has_value());
    REQUIRE (m.pitchMovementCents.has_value());
    REQUIRE (m.pitchMovementHz.has_value());

    std::ifstream in (std::string (SYNOMBIE_FIXTURE_DIR) + "/ears/measurements.txt", std::ios::binary);
    REQUIRE (in.good());
    std::map<std::string, double> expected;
    std::string field;
    for (double value = 0.0; in >> field >> value;)
        expected[field] = value;
    REQUIRE (expected.size() == 18);

    // The prototype rounds: half a unit of its last decimal, and a little for float input.
    CHECK_THAT (m.peakDbfs, WithinAbs (expected["peak_dbfs"], 0.051));
    CHECK_THAT (m.rmsDb, WithinAbs (expected["rms_db"], 0.051));
    CHECK_THAT (m.centroidHz, WithinAbs (expected["centroid_hz"], 0.51));
    CHECK_THAT (m.rolloff85Hz, WithinAbs (expected["rolloff85_hz"], 0.51));
    CHECK_THAT (m.lowEndDb, WithinAbs (expected["low_end_db"], 0.051));
    CHECK_THAT (m.highEndDb, WithinAbs (expected["high_end_db"], 0.051));
    CHECK_THAT (m.noisiness, WithinAbs (expected["noisiness"], 0.00051));
    CHECK_THAT (m.attackMs, WithinAbs (expected["attack_ms"], 1.01));
    CHECK_THAT (m.releaseMs, WithinAbs (expected["release_ms"], 1.01));
    CHECK (m.releaseTruncated == (expected["release_truncated"] > 0.5));
    CHECK_THAT (m.stereoWidth, WithinAbs (expected["stereo_width"], 0.00051));
    CHECK_THAT (m.brightnessMovement, WithinAbs (expected["brightness_movement"], 0.00051));
    CHECK_THAT (m.levelMovement, WithinAbs (expected["level_movement"], 0.00051));
    CHECK_THAT (*m.movementRateHz, WithinAbs (expected["movement_rate_hz"], 0.0051));
    CHECK_THAT (*m.pitchHz, WithinAbs (expected["pitch_hz"], 0.051));
    CHECK_THAT (*m.pitchMovementCents, WithinAbs (expected["pitch_movement_cents"], 0.51));
    CHECK_THAT (*m.pitchMovementHz, WithinAbs (expected["pitch_movement_hz"], 0.0051));
    CHECK (m.clipping == (expected["clipping"] > 0.5));
}
