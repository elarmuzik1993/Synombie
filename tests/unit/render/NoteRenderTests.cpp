// The offline note render: the prototype's render() shape (note, velocity, hold, tail), through
// the processor's dsp blocks.
#include "synombie/patch/Patch.h"
#include "synombie/render/NoteRender.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace synombie;

namespace
{
float peak (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    float p = 0.0f;
    for (auto i = from; i < std::min (to, x.size()); ++i)
        p = std::max (p, std::abs (x[i]));
    return p;
}
} // namespace

TEST_CASE ("a note is hold plus tail long, stereo, and silent after its release", "[render]")
{
    patch::Patch p;
    const std::vector<patch::ParamEdit> shortRelease { { "env1.release_ms", 10 } };
    p.setParams (shortRelease);

    const render::Note note { 69, 1.0f, 0.5, 0.25, 48000.0 };
    const auto out = render::renderNote (p.state(), note);

    REQUIRE (out.left.size() == 36000);
    CHECK (out.right == out.left);
    CHECK (peak (out.left, 0, 24000) > 0.01f);
    CHECK (peak (out.left, 24000 + 1000, 36000) == 0.0f); // -80 dB 13 ms after the release
}

TEST_CASE ("the render plays the patch's oscillators and envelope", "[render]")
{
    // The default patch: basic_shapes at position 0 (a sine) at level 0.7, sustain 0.8, and the
    // prototype's velocity gain 0.3 + 0.7 * 0.8, through -6 dB.
    const auto out = render::renderNote (patch::PatchState(), { 57, 0.8f, 1.0, 0.0, 48000.0 });
    const auto expected = 0.7 * 0.8 * (0.3 + 0.7 * 0.8) * std::pow (10.0, -6.0 / 20.0);
    CHECK_THAT (static_cast<double> (peak (out.left, 40000, 48000)), Catch::Matchers::WithinRel (expected, 0.01));

    patch::Patch wide;
    const std::vector<patch::ParamEdit> unison { { "osc1.unison_voices", 5 }, { "osc1.stereo_spread", 1.0 } };
    wide.setParams (unison);
    const auto spread = render::renderNote (wide.state(), { 57, 0.8f, 0.2, 0.0, 48000.0 });
    CHECK (spread.left != spread.right);
}

TEST_CASE ("the master volume sets the level", "[render]")
{
    patch::Patch loud, quiet;
    const std::vector<patch::ParamEdit> loudEdit { { "master.volume_db", 0 } };
    const std::vector<patch::ParamEdit> quietEdit { { "master.volume_db", -20 } };
    loud.setParams (loudEdit);
    quiet.setParams (quietEdit);

    const render::Note note { 60, 1.0f, 0.2, 0.0, 48000.0 };
    const auto a = peak (render::renderNote (loud.state(), note).left, 0, 9600);
    const auto b = peak (render::renderNote (quiet.state(), note).left, 0, 9600);
    REQUIRE (a > 0.0f);
    CHECK_THAT (20.0 * std::log10 (static_cast<double> (b) / static_cast<double> (a)),
                Catch::Matchers::WithinAbs (-20.0, 0.05));
}

TEST_CASE ("an empty note renders nothing", "[render]")
{
    const auto out = render::renderNote (patch::PatchState(), { 60, 1.0f, 0.0, 0.0, 48000.0 });
    CHECK (out.left.empty());
    CHECK (out.right.empty());
}

TEST_CASE ("a note under the pedal sounds as one held until the pedal lifts (ENG-11)", "[render][sustain]")
{
    const synombie::patch::PatchState state;
    synombie::render::Note held, pedal;
    held.holdSeconds = 0.8;
    pedal.holdSeconds = 0.2;
    pedal.pedalSeconds = 0.8;
    const auto a = synombie::render::renderNote (state, held), b = synombie::render::renderNote (state, pedal);
    REQUIRE (a.left.size() == b.left.size());
    float difference = 0.0f, loudest = 0.0f;
    for (std::size_t i = 0; i < a.left.size(); ++i)
    {
        difference = std::max (difference, std::abs (a.left[i] - b.left[i]));
        loudest = std::max (loudest, std::abs (a.left[i]));
    }
    CHECK (loudest > 0.05f);
    CHECK (difference < 1.0e-4f); // the blocks fall differently, no more
}
