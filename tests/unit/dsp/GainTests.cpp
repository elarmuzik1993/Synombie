#include "synombie/dsp/Gain.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>
#include <vector>

using synombie::dsp::Gain;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
struct Buffer
{
    Buffer (int numChannels, int numSamples, float value)
        : data (static_cast<size_t> (numChannels), std::vector<float> (static_cast<size_t> (numSamples), value))
    {
        for (auto& ch : data)
            pointers.push_back (ch.data());
    }

    float* const* channels() { return pointers.data(); }
    int numChannels() const { return static_cast<int> (data.size()); }
    int numSamples() const { return static_cast<int> (data.front().size()); }
    float at (int ch, int i) const { return data[static_cast<size_t> (ch)][static_cast<size_t> (i)]; }

    std::vector<std::vector<float>> data;
    std::vector<float*> pointers;
};
} // namespace

TEST_CASE ("decibel conversion", "[dsp][gain]")
{
    CHECK_THAT (Gain::decibelsToGain (0.0f), WithinRel (1.0f));
    CHECK_THAT (Gain::decibelsToGain (-6.0f), WithinRel (0.501187f, 1e-5f));
    CHECK_THAT (Gain::decibelsToGain (20.0f), WithinRel (10.0f, 1e-5f));
    CHECK (Gain::decibelsToGain (Gain::minimumDecibels) == 0.0f);
    CHECK (Gain::decibelsToGain (-1000.0f) == 0.0f);
}

TEST_CASE ("unity gain leaves the signal untouched", "[dsp][gain]")
{
    Gain gain;
    gain.prepare (48000.0);

    Buffer buffer (2, 64, 0.25f);
    gain.process (buffer.channels(), buffer.numChannels(), buffer.numSamples());

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 64; ++i)
            REQUIRE (buffer.at (ch, i) == 0.25f);
}

TEST_CASE ("a gain change ramps to its target and stays there", "[dsp][gain]")
{
    constexpr double sampleRate = 1000.0;
    constexpr double rampSeconds = 0.01; // 10 samples

    Gain gain;
    gain.prepare (sampleRate, rampSeconds);
    gain.setGainLinear (0.0f);
    REQUIRE (gain.isRamping());

    Buffer buffer (2, 32, 1.0f);
    gain.process (buffer.channels(), buffer.numChannels(), buffer.numSamples());

    SECTION ("the ramp is monotonic and identical on every channel")
    {
        for (int i = 1; i < 10; ++i)
        {
            CHECK (buffer.at (0, i) < buffer.at (0, i - 1));
            CHECK (buffer.at (1, i) == buffer.at (0, i));
        }
    }

    SECTION ("the target holds after the ramp")
    {
        CHECK_FALSE (gain.isRamping());
        CHECK (gain.getCurrentGain() == 0.0f);

        for (int i = 10; i < 32; ++i)
            CHECK_THAT (buffer.at (0, i), WithinAbs (0.0, 1e-6));
    }
}

TEST_CASE ("a ramp spanning several blocks matches one long block exactly", "[dsp][gain]")
{
    const auto blockSize = GENERATE (1, 7, 100);
    CAPTURE (blockSize);

    Gain whole, split;
    whole.prepare (48000.0);
    split.prepare (48000.0);
    whole.setGainDecibels (-12.0f);
    split.setGainDecibels (-12.0f);

    Buffer a (1, 2048, 1.0f), b (1, 2048, 1.0f);
    whole.process (a.channels(), 1, 2048);

    for (int offset = 0; offset < 2048; offset += blockSize)
    {
        auto* channel = b.data[0].data() + offset;
        split.process (&channel, 1, std::min (blockSize, 2048 - offset));
    }

    // Same curve to the bit: the 960-sample ramp is split into up to 960 blocks.
    for (int i = 0; i < 2048; ++i)
        REQUIRE (b.at (0, i) == a.at (0, i));
}

TEST_CASE ("reset jumps straight to the target", "[dsp][gain]")
{
    Gain gain;
    gain.prepare (48000.0);
    gain.setGainDecibels (-6.0f);
    gain.reset();

    CHECK_FALSE (gain.isRamping());
    CHECK (gain.getCurrentGain() == gain.getTargetGain());
}

TEST_CASE ("degenerate block shapes are harmless", "[dsp][gain]")
{
    Gain gain;
    gain.prepare (48000.0);
    gain.setGainDecibels (-6.0f);

    Buffer buffer (1, 8, 1.0f);
    gain.process (buffer.channels(), 0, 8);
    gain.process (buffer.channels(), 1, 0);
    gain.process (nullptr, 0, 0);

    CHECK (buffer.at (0, 0) == 1.0f);
    CHECK (gain.isRamping());
}

TEST_CASE ("negative linear gain clamps to silence", "[dsp][gain]")
{
    Gain gain;
    gain.prepare (48000.0, 0.0);
    gain.setGainLinear (-2.0f);

    Buffer buffer (1, 4, 1.0f);
    gain.process (buffer.channels(), 1, 4);
    CHECK (buffer.at (0, 3) == 0.0f);
}

TEST_CASE ("a long ramp lands on its target without drift", "[dsp][gain]")
{
    Gain gain;
    gain.prepare (192000.0, 0.5); // 96000-step ramp
    gain.setGainLinear (0.3f);

    Buffer buffer (1, 96000, 1.0f);
    gain.process (buffer.channels(), 1, 96000);

    CHECK_THAT (buffer.at (0, 95999), WithinAbs (0.3, 1e-6));
    CHECK (gain.getCurrentGain() == 0.3f);
}
