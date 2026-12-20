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
    const render::Note note { 69, 1.0f, 0.5, 0.25, 48000.0 };
    const auto out = render::renderNote (patch::PatchState(), note);

    REQUIRE (out.left.size() == 36000);
    CHECK (out.right == out.left);
    CHECK (peak (out.left, 0, 24000) > 0.01f);
    CHECK (peak (out.left, 24000 + 1000, 36000) == 0.0f); // the 5 ms fade is long over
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
