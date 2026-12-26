// Whether a varied sound kept its style (SND-03), on what the user heard on 2026-12-24: a Reese, the
// same "a bit brighter" and a variation that was no longer one.
#include "synombie/ears/Drift.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace synombie;
using Catch::Matchers::ContainsSubstring;

namespace
{
ears::Measurements bass (double centroid, double low, double high, double width = 0.5)
{
    ears::Measurements m;
    m.centroidHz = centroid;
    m.lowEndDb = low;
    m.highEndDb = high;
    m.stereoWidth = width;
    return m;
}
} // namespace

TEST_CASE ("a sound that changed little kept its style", "[ears][variations]")
{
    const auto reese = bass (428, -3.3, -15.2);
    CHECK (ears::drift (reese, reese).empty());
    CHECK (ears::drift (reese, bass (489, -3.1, -13.9)).empty());
    CHECK (ears::drift (reese, bass (400, -4.8, -17.0, 0.6)).empty());
}

TEST_CASE ("each way out of the style is named", "[ears][variations]")
{
    const auto brighter = bass (591, -2.8, -10.5);
    const auto swarm = ears::drift (brighter, bass (952, -4.9, -7.0));
    REQUIRE (swarm.size() == 3);
    CHECK (swarm[0] == "much brighter (591 to 952 Hz)");
    CHECK (swarm[1] == "more high end (-10.5 to -7.0 dB)");
    CHECK (swarm[2] == "thinner low end (-2.8 to -4.9 dB)");

    CHECK_THAT (ears::drift (brighter, bass (400, -2.8, -10.5)).at (0), ContainsSubstring ("much darker"));
    CHECK_THAT (ears::drift (brighter, bass (591, -2.8, -10.5, 0.1)).at (0), ContainsSubstring ("much narrower"));
    CHECK_THAT (ears::drift (brighter, bass (591, -2.8, -10.5, 0.9)).at (0), ContainsSubstring ("much wider"));

    // A lead has no low end to lose.
    CHECK (ears::drift (bass (3000, -20, -2), bass (3000, -30, -2)).empty());
}

TEST_CASE ("silence is its own way out", "[ears][variations]")
{
    ears::Measurements silent;
    silent.silent = true;
    CHECK (ears::drift (silent, silent).empty());
    CHECK (ears::drift (bass (400, -3, -15), silent) == std::vector<std::string> { "silent" });
}
