// diff() and describeDiff() against the prototype (reference/tests/test_patch_tools.py) and PAT-04.
#include "synombie/patch/Diff.h"
#include "synombie/patch/Patch.h"

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace synombie::patch;

TEST_CASE ("equal patches have no diff", "[patch]")
{
    CHECK (diff (PatchState(), PatchState()).empty());
    CHECK (describeDiff ({}).empty());
}

TEST_CASE ("the diff text has units", "[patch]") // test_diff_text_has_units, PAT-04
{
    Patch p;
    p.begin ("darker");
    const std::vector<ParamEdit> edits { { "filter.cutoff_hz", 2100 },
                                         { "filter.type", "bp12" },
                                         { "osc2.enabled", true } };
    p.setParams (edits);
    p.addModulation ("lfo1", "filter.cutoff_hz", 0.25);
    CHECK (describeDiff (p.commit())
           == "osc2.enabled false \xE2\x86\x92 true; filter.type lp24 \xE2\x86\x92 bp12; "
              "filter.cutoff_hz 8000 \xE2\x86\x92 2100 Hz; lfo1->filter.cutoff_hz none \xE2\x86\x92 0.25");
}

TEST_CASE ("floats show four significant digits; scripts show set or cleared", "[patch]")
{
    const std::vector<Change> changes { { Change::Kind::param, "fx.delay_ms", 375.0, 123.456789 },
                                        { Change::Kind::param, "osc1.unison_voices", 1, 5 },
                                        { Change::Kind::wavetable, "osc1", nullptr, "sin(x)" },
                                        { Change::Kind::wavetable, "osc2", "x", nullptr } };
    CHECK (describeDiff (changes)
           == "fx.delay_ms 375 \xE2\x86\x92 123.5 ms; osc1.unison_voices 1 \xE2\x86\x92 5; "
              "osc1 wavetable script set; osc2 wavetable script cleared");
}

TEST_CASE ("diff orders params by schema, routes by source and target", "[patch]")
{
    Patch p;
    p.addModulation ("lfo2", "fx.drive", 0.5);
    p.addModulation ("env2", "fx.drive", 0.5);
    const std::vector<ParamEdit> edits { { "master.volume_db", -3 }, { "osc1.level", 0.5 } };
    p.setParams (edits);

    const auto d = diff (PatchState(), p.state());
    REQUIRE (d.size() == 4);
    CHECK (d[0].id == "osc1.level");
    CHECK (d[1].id == "master.volume_db");
    CHECK (d[2].id == "env2->fx.drive");
    CHECK (d[3].id == "lfo2->fx.drive");
}
