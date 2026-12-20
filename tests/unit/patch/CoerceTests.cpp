// coerce() against the prototype's cases (reference/tests/test_patch_tools.py) and PAT-01.
#include "synombie/patch/Coerce.h"
#include "synombie/patch/PatchState.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <limits>
#include <string>

using synombie::patch::coerce;
using Json = nlohmann::json;

namespace
{
bool contains (const std::string& s, const std::string& part)
{
    return s.find (part) != std::string::npos;
}
} // namespace

TEST_CASE ("an unknown id is refused with suggestions", "[patch]") // test_unknown_param_rejected_with_suggestion
{
    const auto c = coerce ("filter.cutof_hz", 1000);
    CHECK_FALSE (c.ok());
    CHECK (c.error
           == "Unknown parameter 'filter.cutof_hz'. Did you mean: filter.cutoff_hz, filter.type, filter.resonance?");
    CHECK (coerce ("x", 1).error == "Unknown parameter 'x'.");
}

TEST_CASE ("out of range is clamped with a warning", "[patch]") // test_out_of_range_clamped_with_warning
{
    const auto c = coerce ("filter.cutoff_hz", 50000);
    REQUIRE (c.ok());
    CHECK (c.value == 20000.0);
    CHECK (c.warning == "filter.cutoff_hz=50000 out of range [20, 20000] Hz; clamped to 20000");

    const auto unitless = coerce ("filter.resonance", -0.5);
    CHECK (unitless.value == 0.0);
    CHECK (unitless.warning == "filter.resonance=-0.5 out of range [0, 1] ; clamped to 0");

    CHECK (coerce ("filter.cutoff_hz", 900).warning.empty());
}

TEST_CASE ("string numbers and bools are coerced", "[patch]") // test_string_numbers_and_bools_coerced
{
    CHECK (coerce ("filter.cutoff_hz", "1200").value == 1200.0);
    CHECK (coerce ("filter.cutoff_hz", " 1.2e3 ").value == 1200.0);
    CHECK (coerce ("osc2.enabled", "true").value == 1.0);
    CHECK (coerce ("osc2.enabled", "OFF").value == 0.0);
    CHECK (coerce ("osc2.enabled", true).value == 1.0);
    CHECK (coerce ("osc1.unison_voices", 6.6).value == 7.0);
    CHECK (coerce ("osc1.unison_voices", 6.5).value == 6.0); // halves to even, as round()
    CHECK (coerce ("fx.drive", true).value == 1.0);          // float(True), as Python
}

TEST_CASE ("wrong types are refused", "[patch]")
{
    CHECK (coerce ("osc2.enabled", 1).error == "osc2.enabled expects true/false, got 1");
    CHECK (coerce ("osc2.enabled", "yes").error == "osc2.enabled expects true/false, got 'yes'");
    CHECK (coerce ("filter.cutoff_hz", "bright").error == "filter.cutoff_hz expects a number (Hz), got 'bright'");
    CHECK (coerce ("filter.cutoff_hz", "12 Hz").error == "filter.cutoff_hz expects a number (Hz), got '12 Hz'");
    CHECK (coerce ("fx.drive", nullptr).error == "fx.drive expects a number (unitless), got null");
    CHECK (coerce ("fx.drive", Json::array ({ 1 })).error == "fx.drive expects a number (unitless), got [1]");
    CHECK (coerce ("fx.drive", std::numeric_limits<double>::infinity()).error == "fx.drive must be finite");
}

TEST_CASE ("an enum typo is refused with the closest option", "[patch]") // test_enum_typo_rejected
{
    CHECK (coerce ("filter.type", "lp-24").error
           == "filter.type must be one of ['lp12', 'lp24', 'hp12', 'bp12'], got 'lp-24'. Did you mean 'lp24'?");
    CHECK (coerce ("filter.type", "notch").error
           == "filter.type must be one of ['lp12', 'lp24', 'hp12', 'bp12'], got 'notch'.");
    CHECK (coerce ("filter.type", 1).error == "filter.type must be one of ['lp12', 'lp24', 'hp12', 'bp12'], got 1.");

    const auto c = coerce ("filter.type", "bp12");
    REQUIRE (c.ok());
    CHECK (c.value == 3.0); // the option's index
}

TEST_CASE ("values show as their kind", "[patch]")
{
    using synombie::schema::find;
    using synombie::patch::toJsonValue;
    CHECK (toJsonValue (*find ("filter.cutoff_hz"), 900.0) == Json (900.0));
    CHECK (toJsonValue (*find ("osc1.unison_voices"), 5.0) == Json (5));
    CHECK (toJsonValue (*find ("osc2.enabled"), 1.0) == Json (true));
    CHECK (toJsonValue (*find ("filter.type"), 3.0) == Json ("bp12"));
}
