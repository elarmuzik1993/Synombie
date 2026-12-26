// The reverb (ENG-15): the prototype's sample for sample, off at mix 0, knobs that glide (R13),
// a decay that is what its knob says, and a room that stays bounded (R36).
#include "synombie/dsp/Reverb.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

using synombie::dsp::Reverb;
using synombie::dsp::ReverbSettings;

namespace
{
struct Stereo
{
    std::vector<float> left, right;
    explicit Stereo (std::size_t n)
        : left (n),
          right (n)
    {
    }
};

void process (Reverb& reverb, const ReverbSettings& s, Stereo& x, std::size_t from, std::size_t to,
              std::size_t block = 100)
{
    for (auto at = from; at < to; at += block)
        reverb.process (s, x.left.data() + at, x.right.data() + at, static_cast<int> (std::min (block, to - at)));
}

Stereo noise (std::size_t length, std::size_t sounding)
{
    Stereo x (length);
    std::uint32_t seed = 5;
    for (std::size_t i = 0; i < sounding; ++i)
        for (auto* side : { &x.left, &x.right })
        {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            (*side)[i] = static_cast<float> (static_cast<double> (seed) / 4294967296.0 - 0.5);
        }
    return x;
}

double levelDb (const Stereo& x, std::size_t from, std::size_t length)
{
    double sum = 0.0;
    for (auto i = from; i < from + length; ++i)
        sum += static_cast<double> (x.left[i]) * static_cast<double> (x.left[i])
            + static_cast<double> (x.right[i]) * static_cast<double> (x.right[i]);
    return 10.0 * std::log10 (sum / static_cast<double> (length) + 1.0e-30);
}
} // namespace

TEST_CASE ("the reverb is the prototype's", "[dsp][reverb][prototype]")
{
    std::ifstream in (std::string (SYNOMBIE_FIXTURE_DIR) + "/dsp/reverb.txt", std::ios::binary);
    REQUIRE (in.good());

    int cases = 0;
    double worst = 0.0;
    Stereo played (0);
    std::string line;
    while (std::getline (in, line))
    {
        std::istringstream fields (line);
        if (line.starts_with ("case"))
        {
            std::string word;
            ReverbSettings s;
            fields >> word >> s.decayMs >> s.size >> s.damping;
            s.mix = 1.0;
            Reverb reverb;
            reverb.prepare (48000.0);
            played = Stereo (72000);
            played.left[0] = played.right[0] = 1.0f;
            process (reverb, s, played, 0, 72000);
            played.left[0] -= 0.5f; // the dry half
            played.right[0] -= 0.5f;
            ++cases;
            continue;
        }
        std::size_t i = 0;
        double left = 0.0, right = 0.0;
        fields >> i >> left >> right;
        worst = std::max ({ worst, std::abs (static_cast<double> (played.left[i]) - left),
                            std::abs (static_cast<double> (played.right[i]) - right) });
    }
    CHECK (cases == 3);
    CHECK (worst < 2.0e-5);
}

TEST_CASE ("at mix 0 the reverb passes the signal through, and still listens", "[dsp][reverb]")
{
    Reverb reverb;
    reverb.prepare (48000.0);
    auto x = noise (48000, 24000);
    const auto dry = x;
    process (reverb, { 2000.0, 0.5, 0.3, 0.0 }, x, 0, 24000);
    CHECK (x.left == dry.left);
    CHECK (x.right == dry.right);
    process (reverb, { 2000.0, 0.5, 0.3, 1.0 }, x, 24000, 48000);
    CHECK (levelDb (x, 30000, 4800) > -40.0); // what was played before the mix came up
}

TEST_CASE ("the decay is the time to fall 60 dB, at any size and sample rate", "[dsp][reverb]")
{
    const auto rate = GENERATE (44100.0, 96000.0);
    const auto size = GENERATE (0.0, 0.5, 1.0);
    const auto decay = GENERATE (3000.0, 6000.0);
    CAPTURE (rate, size, decay);
    const auto at = [rate] (double seconds) { return static_cast<std::size_t> (seconds * rate); };
    Reverb reverb;
    reverb.prepare (rate);
    auto x = noise (at (0.8 + decay / 1000.0), at (0.2));
    process (reverb, { decay, size, 0.0, 1.0 }, x, 0, x.left.size());
    const auto fell = levelDb (x, at (0.5), at (0.25)) - levelDb (x, at (0.5 + decay / 1000.0), at (0.25));
    CHECK (fell > 53.0); // the dampers take a little more
    CHECK (fell < 80.0); // most of all in a small room, which they are passed more often in
}

TEST_CASE ("a decay shorter than the room's own ring falls within that ring", "[dsp][reverb]")
{
    const auto size = GENERATE (0.0, 0.5, 1.0);
    const ReverbSettings s { 100.0, size, 0.0, 1.0 };
    const auto ring = Reverb::ringMs (s) / 1000.0;
    CAPTURE (size, ring);
    CHECK (ring > 0.5);
    Reverb reverb;
    reverb.prepare (48000.0);
    auto x = noise (static_cast<std::size_t> ((0.6 + ring) * 48000.0), 9600);
    process (reverb, s, x, 0, x.left.size());
    // From the end of the noise: the level it had, against the level a ring later.
    CHECK (levelDb (x, 4800, 4800) - levelDb (x, static_cast<std::size_t> ((0.25 + ring) * 48000.0), 4800) > 50.0);
}

TEST_CASE ("every reverb knob glides, the size too (R13)", "[dsp][reverb]")
{
    // A low sine through the room: turned suddenly, no knob makes a step a sine would not.
    const auto change = GENERATE (ReverbSettings { 300.0, 0.5, 0.3, 1.0 }, ReverbSettings { 4000.0, 0.0, 0.3, 1.0 },
                                  ReverbSettings { 4000.0, 1.0, 0.3, 1.0 }, ReverbSettings { 4000.0, 0.5, 1.0, 1.0 },
                                  ReverbSettings { 4000.0, 0.5, 0.3, 0.0 });
    CAPTURE (change.decayMs, change.size, change.damping, change.mix);
    Reverb reverb;
    reverb.prepare (48000.0);
    Stereo x (144000);
    for (std::size_t i = 0; i < x.left.size(); ++i)
        x.left[i] = x.right[i] =
            static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * 60.0 * static_cast<double> (i) / 48000.0));
    process (reverb, { 4000.0, 0.5, 0.3, 1.0 }, x, 0, 96000);
    process (reverb, change, x, 96000, 97000); // turned back while the size still moves
    process (reverb, { 4000.0, 0.5, 0.3, 1.0 }, x, 97000, 144000);

    const auto largestStep = [&x] (std::size_t from, std::size_t to)
    {
        float step = 0.0f;
        for (auto i = from; i < to; ++i)
            step = std::max (step, std::abs (x.left[i] - x.left[i - 1]));
        return step;
    };
    const auto steady = largestStep (72000, 96000);
    INFO ("steady " << steady << ", turning " << largestStep (96000, 144000));
    CHECK (largestStep (96000, 144000) < 0.03f + 3.0f * steady);
}

TEST_CASE ("the longest reverb stays bounded, and a bad sample does not live on (R36)", "[dsp][reverb]")
{
    Reverb reverb;
    reverb.prepare (48000.0);
    auto x = noise (480000, 480000);
    x.left[1000] = std::numeric_limits<float>::infinity();
    x.right[2000] = std::numeric_limits<float>::quiet_NaN();
    // The size swings all the while, the worst thing for a loop of all-passes.
    for (std::size_t at = 0; at < x.left.size(); at += 9600)
        process (reverb, { 20000.0, (at / 9600) % 2 == 0 ? 0.0 : 1.0, 0.0, 1.0 }, x, at, at + 9600);
    float peak = 0.0f;
    bool finite = true;
    for (std::size_t i = 4800; i < x.left.size(); ++i)
    {
        finite = finite && std::isfinite (x.left[i]) && std::isfinite (x.right[i]);
        peak = std::max ({ peak, std::abs (x.left[i]), std::abs (x.right[i]) });
    }
    CHECK (finite);
    CHECK (peak < 20.0f);

    reverb.reset();
    Stereo silence (48000);
    process (reverb, { 20000.0, 0.5, 0.0, 1.0 }, silence, 0, 48000);
    CHECK (std::all_of (silence.left.begin(), silence.left.end(), [] (float v) { return ! (std::abs (v) > 0.0f); }));
}
