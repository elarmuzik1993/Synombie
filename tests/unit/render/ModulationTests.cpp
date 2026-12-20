// Route resolution and the modulation maths against the prototype's modded() / norm_array()
// (reference/synthproto/engine.py).
#include "synombie/patch/Patch.h"
#include "synombie/render/Modulation.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace synombie;
using Catch::Matchers::WithinRel;
using render::modulatedValue;

TEST_CASE ("routes resolve to source and target indices", "[render]")
{
    patch::Patch p;
    p.addModulation ("lfo1", "filter.cutoff_hz", 0.3);
    p.addModulation ("modwheel", "fx.drive", -0.5);

    const auto routes = render::resolveRoutes (p.state());
    REQUIRE (routes.size() == 2);
    CHECK (schema::modSources()[routes[0].source] == "lfo1");
    CHECK (schema::parameters()[routes[0].target].id == "filter.cutoff_hz");
    CHECK (routes[0].amount == 0.3);
    CHECK (schema::modSources()[routes[1].source] == "modwheel");
    CHECK (schema::parameters()[routes[1].target].id == "fx.drive");

    auto unknown = p.state();
    unknown.mods.push_back ({ "lfo9", "fx.drive", 0.1 });
    unknown.mods.push_back ({ "lfo1", "no.such", 0.1 });
    CHECK (render::resolveRoutes (unknown).size() == 2);
}

TEST_CASE ("modulation moves the knob position, log or linear", "[render]")
{
    const auto& cutoff = *schema::find ("filter.cutoff_hz"); // 20..20000 Hz, log
    const auto& drive = *schema::find ("fx.drive");          // 0..1, linear

    CHECK_THAT (modulatedValue (cutoff, 8000.0, 0.0), WithinRel (8000.0, 1e-12));
    CHECK_THAT (modulatedValue (drive, 0.25, 0.5), WithinRel (0.75, 1e-12));

    // A quarter of the travel up from 200 Hz: 200 * 1000^0.25 on a three-decade knob.
    CHECK_THAT (modulatedValue (cutoff, 200.0, 0.25), WithinRel (200.0 * std::pow (1000.0, 0.25), 1e-9));

    // Clamped at the ends of the knob, never past.
    CHECK_THAT (modulatedValue (cutoff, 8000.0, 5.0), WithinRel (20000.0, 1e-12));
    CHECK_THAT (modulatedValue (drive, 0.25, -1.0), Catch::Matchers::WithinAbs (0.0, 1e-12));
}
