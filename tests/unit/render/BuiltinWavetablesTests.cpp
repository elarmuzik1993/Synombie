// The built-in tables against the prototype: tests/fixtures/render/builtin_tables.txt is written by
// `python tests/fixtures/render/generate.py` (numpy, so not -I): every 64th sample of some frames.
#include "synombie/render/BuiltinWavetables.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace synombie;
using dsp::Wavetable;

TEST_CASE ("built-in tables equal the prototype's", "[render][wavetable]")
{
    std::ifstream in (std::string (SYNOMBIE_FIXTURE_DIR) + "/render/builtin_tables.txt", std::ios::binary);
    REQUIRE (in.good());

    int lines = 0;
    std::string line, name, lastName;
    std::vector<float> frames;
    while (std::getline (in, line))
    {
        std::istringstream fields (line);
        int frame = 0;
        fields >> name >> frame;
        if (name != lastName)
        {
            frames = render::builtinFrames (name);
            lastName = name;
        }
        REQUIRE (frames.size() == static_cast<std::size_t> (render::builtinFrameCount * Wavetable::frameSize));

        INFO (name << " frame " << frame);
        double expected = 0.0;
        for (std::size_t i = 0; fields >> expected; i += 64)
        {
            const auto at = static_cast<std::size_t> (frame * Wavetable::frameSize) + i;
            CHECK_THAT (static_cast<double> (frames[at]), Catch::Matchers::WithinAbs (expected, 1e-5));
        }
        ++lines;
    }
    CHECK (lines == 42);
}

TEST_CASE ("every built-in frame is DC-free and peaks at one", "[render][wavetable]")
{
    for (const auto* name : { "sine", "saw", "square", "pwm", "formant", "basic_shapes" })
    {
        const auto frames = render::builtinFrames (name);
        for (int f = 0; f < render::builtinFrameCount; f += 9)
        {
            INFO (name << " frame " << f);
            const auto begin = frames.begin() + f * Wavetable::frameSize;
            const auto end = begin + Wavetable::frameSize;
            double sum = 0.0;
            float peak = 0.0f;
            for (auto it = begin; it != end; ++it)
            {
                sum += static_cast<double> (*it);
                peak = std::max (peak, std::abs (*it));
            }
            CHECK_THAT (sum / Wavetable::frameSize, Catch::Matchers::WithinAbs (0.0, 1e-6));
            CHECK_THAT (static_cast<double> (peak), Catch::Matchers::WithinAbs (1.0, 1e-6));
        }
    }
}

TEST_CASE ("custom and unknown names give the sine", "[render][wavetable]")
{
    CHECK (render::builtinFrames ("custom") == render::builtinFrames ("sine"));
    CHECK (render::builtinFrames ("no such table") == render::builtinFrames ("sine"));
}

TEST_CASE ("a built-in wavetable is ready to play", "[render][wavetable]")
{
    const auto table = render::builtinWavetable ("saw");
    REQUIRE (table != nullptr);
    CHECK (table->getNumFrames() == 1); // every frame of a saw is the same
    CHECK (render::builtinWavetable ("pwm")->getNumFrames() == render::builtinFrameCount);
    // The top copy of a saw is close to the saw itself, away from the jump.
    CHECK_THAT (static_cast<double> (table->sample (Wavetable::numCopies - 1, 0.0, 0.25)),
                Catch::Matchers::WithinAbs (-0.5, 0.01));
}
