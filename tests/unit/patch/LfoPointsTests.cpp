// Drawn LFO shapes in the patch (ENG-20), as reference/tests/test_lfo_drawn.py checks the prototype.
#include "synombie/patch/LfoPoints.h"
#include "synombie/patch/Patch.h"
#include "synombie/patch/Preset.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

using namespace synombie::patch;
using Json = nlohmann::json;

namespace
{
const Json thirds = Json::parse ("[[0, -1, 0.5], [0.3333333333333333, 1], [0.3333333333333333, 0.1], [1, -0.7, -1]]");
} // namespace

TEST_CASE ("drawing an LFO's shape switches it to drawn and fills in the bends", "[patch][lfo]")
{
    Patch p;
    const auto r = p.setLfoPoints ("lfo2", Json::parse ("[[0, -3], [1, 1, 0.5]]"));
    REQUIRE (r.ok());
    CHECK (r.warnings == std::vector<std::string> { "y and bend clamped to -1..1" });
    CHECK (p.state().lfoPoints.at ("lfo2") == std::vector<LfoPoint> { { 0, -1, 0 }, { 1, 1, 0.5 } });
    const auto shown = Json::parse ("[[0, -1, 0], [1, 1, 0.5]]");
    CHECK (r.changes
           == std::vector<Change> { { Change::Kind::param, "lfo2.shape", "sine", "drawn" },
                                    { Change::Kind::lfo, "lfo2", nullptr, shown } });
    CHECK (describeDiff (r.changes) == "lfo2.shape sine \xE2\x86\x92 drawn; lfo2 shape drawn");
    CHECK (describeDiff (diff (p.state(), PatchState())) == "lfo2.shape drawn \xE2\x86\x92 sine; lfo2 shape cleared");
}

TEST_CASE ("a bad list of points is refused with the reason and changes nothing", "[patch][lfo]")
{
    Patch p;
    REQUIRE (p.setLfoPoints ("lfo1", thirds).ok());
    const auto before = p.state();
    auto many = Json::array();
    for (std::size_t i = 0; i <= synombie::schema::maxLfoPoints; ++i)
        many.push_back (Json::array ({ static_cast<double> (i) / synombie::schema::maxLfoPoints, 0 }));

    const std::vector<std::pair<Json, std::string>> refused {
        { many, "points must be a list of 2 to 32 [x, y, bend]" },
        { "saw", "points must be a list of 2 to 32 [x, y, bend]" },
        { Json::parse ("[[0, 0]]"), "points must be a list of 2 to 32 [x, y, bend]" },
        { Json::parse ("[[0, 0], [1]]"), "point 2 must be [x, y] or [x, y, bend], all numbers" },
        { Json::parse ("[[0, true], [1, 0]]"), "point 1 must be [x, y] or [x, y, bend], all numbers" },
        { Json::parse ("[[0, 0], [1.5, 0]]"), "point 2: x must be 0..1" },
        { Json::parse ("[[0, 0], [0.6, 0], [0.5, 0], [1, 0]]"), "point 3: x must not be less than the point before's" },
        { Json::parse ("[[0.1, 0], [1, 0]]"), "the first point must be at x 0 and the last at x 1" },
        { Json::parse ("[[0, 0], [0.9, 0]]"), "the first point must be at x 0 and the last at x 1" },
    };
    for (const auto& [points, reason] : refused)
        CHECK (p.setLfoPoints ("lfo1", points).error == reason);
    CHECK (p.setLfoPoints ("lfo9", thirds).error == "Unknown LFO 'lfo9'");
    CHECK (p.setLfoPoints ("osc1", thirds).error == "Unknown LFO 'osc1'");
    CHECK (p.state() == before);

    many.erase (many.size() - 2); // as many as fit
    CHECK (p.setLfoPoints ("lfo1", many).ok());
}

TEST_CASE ("reject, undo and redo bring back the exact points", "[patch][lfo]")
{
    Patch p;
    p.begin ("draw");
    REQUIRE (p.setLfoPoints ("lfo1", thirds).ok());
    const auto drawn = p.state();
    CHECK (p.commit().size() == 2);

    p.begin ("again");
    REQUIRE (p.setLfoPoints ("lfo1", Json::parse ("[[0, 0], [1, 0.123456789]]")).ok());
    CHECK (p.pending().size() == 1); // only the points: it was drawn already
    p.reject();
    CHECK (p.state() == drawn);

    p.undo();
    CHECK (p.state() == PatchState());
    p.redo();
    CHECK (p.state() == drawn);
}

TEST_CASE ("a preset keeps the exact points, also of an LFO that plays another shape", "[patch][lfo]")
{
    Patch p;
    REQUIRE (p.setLfoPoints ("lfo1", thirds).ok());
    REQUIRE (p.setLfoPoints ("lfo4", Json::parse ("[[0, 0.1], [1, 0.30000000000000004, -0.2]]")).ok());
    const std::vector<ParamEdit> back { { "lfo4.shape", "saw" } };
    REQUIRE (p.setParams (back).ok());

    const auto text = toPresetJson (p.state());
    CHECK (Json::parse (text)["lfos"].size() == 2);
    const auto loaded = fromPresetJson (text);
    REQUIRE (loaded.ok());
    CHECK (loaded.warnings.empty());
    CHECK (loaded.state == p.state());

    CHECK_FALSE (Json::parse (toPresetJson (PatchState())).contains ("lfos"));
}

TEST_CASE ("a preset's points are checked as an edit's are", "[patch][lfo]")
{
    auto raw = Json::parse (toPresetJson (PatchState()));
    raw["lfos"] = Json::array();
    CHECK (fromPresetJson (raw.dump()).error == "Preset lfos must be an object");
    raw["lfos"] = { { "lfo1", Json::parse ("[[0, 0]]") } };
    CHECK (fromPresetJson (raw.dump()).error == "lfo1: points must be a list of 2 to 32 [x, y, bend]");
    raw["lfos"] = { { "lfo1", Json::parse ("[[0, 2], [1, 0]]") } };
    const auto clamped = fromPresetJson (raw.dump());
    REQUIRE (clamped.ok());
    CHECK (clamped.warnings == std::vector<std::string> { "lfo1: y and bend clamped to -1..1" });
}
