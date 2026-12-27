// The tools that edit the patch model, on it alone: replies, refusals, and who owns the undo step.
#include "synombie/patch/Diff.h"
#include "synombie/tools/Arguments.h"
#include "synombie/tools/PatchTools.h"
#include "synombie/tools/Registry.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <vector>

using namespace synombie;
using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;

namespace
{
json args (const char* tool, std::string_view text)
{
    const auto parsed = tools::parseArguments (*tools::findTool (tool), text);
    REQUIRE (parsed.ok());
    return parsed.values;
}
} // namespace

TEST_CASE ("a turn at the full and at the basic schema level gives the same patch (PRV-04)", "[tools]")
{
    patch::Patch full, basic;
    REQUIRE_FALSE (tools::setParams (full, args ("set_params", R"({"changes":[{"id":"filter.cutoff_hz","value":1200},
        {"id":"osc2.enabled","value":true},{"id":"filter.type","value":"lp12"}]})"))
                       .isError);
    REQUIRE_FALSE (tools::addModulation (
                       full, args ("add_modulation", R"({"source":"lfo1","target":"filter.cutoff_hz","amount":0.2})"))
                       .isError);

    REQUIRE_FALSE (tools::setParams (basic, args ("set_params", R"({"changes":[{"id":"filter.cutoff_hz","value":"1200"},
        {"id":"osc2.enabled","value":"true"},{"id":"filter.type","value":"lp12"}]})"))
                       .isError);
    REQUIRE_FALSE (
        tools::addModulation (
            basic, args ("add_modulation", R"({"source":"lfo1","target":"filter.cutoff_hz","amount":"0.2"})"))
            .isError);

    CHECK (full.state() == basic.state());
    CHECK (full.state().value ("filter.cutoff_hz") == 1200.0);
}

TEST_CASE ("a refused call changes nothing and says how to put it right", "[tools]")
{
    patch::Patch p;
    const auto before = p.state();
    const auto typo = tools::setParams (
        p, json::parse (R"({"changes":[{"id":"fx.drive","value":0.5},{"id":"filter.cutof_hz","value":9}]})"));
    CHECK (typo.isError);
    CHECK_THAT (typo.text, ContainsSubstring ("filter.cutoff_hz"));
    for (const auto* bad : { R"({})", R"({"changes":[]})", R"({"changes":{"id":"fx.drive"}})", R"({"changes":[4]})",
                             R"({"changes":[{"id":"fx.drive"}]})" })
        CHECK (tools::setParams (p, json::parse (bad)).isError);
    for (const auto* bad :
         { R"({})", R"({"source":"lfo1"})", R"({"source":1,"target":"fx.drive","amount":0.1})",
           R"({"source":"lfo1","target":"filter.type","amount":0.1})", R"({"source":"lfo1","target":"fx.drive"})" })
        CHECK (tools::addModulation (p, json::parse (bad)).isError);
    CHECK (tools::removeModulation (p, json::parse (R"({"source":"lfo1","target":"fx.drive"})")).isError);
    CHECK (p.state() == before);
}

TEST_CASE ("the calls of a chat turn stay in its transaction: one undo step, or none (PAT-03, PAT-05)", "[tools]")
{
    patch::Patch p;
    const auto before = p.state();
    const auto turn = [&p]
    {
        p.begin ("darker");
        CHECK_FALSE (
            tools::setParams (p, json::parse (R"({"changes":[{"id":"filter.cutoff_hz","value":900}]})")).isError);
        CHECK (tools::setParams (p, json::parse (R"({"changes":[{"id":"nope","value":1}]})")).isError);
        CHECK_FALSE (
            tools::addModulation (p, json::parse (R"({"source":"lfo1","target":"filter.cutoff_hz","amount":0.3})"))
                .isError);
        CHECK (p.inTransaction());
    };
    turn();
    p.reject();
    CHECK (p.state() == before);
    CHECK_FALSE (p.newestStep().has_value());

    turn();
    CHECK (p.commit().size() == 2);
    CHECK (p.undo() == "darker");
    CHECK (p.state() == before);
}

TEST_CASE ("get_patch shows what differs from the defaults", "[tools]")
{
    patch::Patch p;
    REQUIRE_FALSE (tools::setParams (p, json::parse (R"({"changes":[{"id":"fx.drive","value":0.5}]})")).isError);
    REQUIRE_FALSE (
        tools::addModulation (p, json::parse (R"({"source":"lfo2","target":"osc1.wt_pos","amount":0.25})")).isError);
    const auto shown = json::parse (tools::getPatch (p.state()).text);
    CHECK (shown["non_default_values"] == json { { "fx.drive", 0.5 } });
    REQUIRE (shown["modulation"].size() == 1);
    CHECK (shown["modulation"][0]["source"] == "lfo2");
}

TEST_CASE ("draw_lfo takes steps or points, and get_patch shows them (ENG-20)", "[tools][lfo]")
{
    patch::Patch p;
    CHECK_FALSE (json::parse (tools::getPatch (p.state()).text).contains ("lfo_points"));
    const auto steps = tools::drawLfo (p, args ("draw_lfo", R"({"lfo":"lfo2","steps":[1,-1,0.5,-1]})"));
    REQUIRE_FALSE (steps.isError);
    const auto held = json::parse ("[[0,1,0],[0.25,1,0],[0.25,-1,0],[0.5,-1,0],[0.5,0.5,0],[0.75,0.5,0],[0.75,-1,0],"
                                   "[1,-1,0]]");
    CHECK (json::parse (steps.text)["points"] == held);
    CHECK_THAT (json::parse (steps.text)["summary"].get<std::string>(), ContainsSubstring ("lfo2 shape drawn"));
    auto shown = json::parse (tools::getPatch (p.state()).text);
    CHECK (shown["lfo_points"] == json { { "lfo2", held } });
    CHECK (shown["non_default_values"]["lfo2.shape"] == "drawn");

    // Some models send lists as text; it means the same.
    patch::Patch text;
    REQUIRE_FALSE (tools::drawLfo (text, args ("draw_lfo", R"({"lfo":"lfo2","steps":"[1,-1,0.5,-1]"})")).isError);
    CHECK (text.state() == p.state());

    REQUIRE_FALSE (tools::drawLfo (p, args ("draw_lfo", R"({"lfo":"lfo2","points":[[0,0],[1,1,0.5]]})")).isError);
    CHECK (p.state().lfoPoints.at ("lfo2").size() == 2);

    const auto before = p.state();
    for (const auto* bad :
         { R"({})", R"({"lfo":"lfo1"})", R"({"lfo":4,"steps":[0,1]})", R"({"lfo":"lfo7","steps":[0,1]})",
           R"({"lfo":"lfo1","steps":[1]})", R"({"lfo":"lfo1","steps":[0,1,0,1,0,1,0,1,0,1,0,1,0,1,0,1,0]})",
           R"({"lfo":"lfo1","steps":[0,"up"]})", R"({"lfo":"lfo1","steps":[0,1],"points":[[0,0],[1,0]]})",
           R"({"lfo":"lfo1","points":[[0,0],[0.5,1]]})" })
    {
        CAPTURE (bad);
        const auto refused = tools::drawLfo (p, json::parse (bad));
        CHECK (refused.isError);
        CHECK_FALSE (refused.text.empty());
    }
    CHECK (p.state() == before);
}

TEST_CASE ("a second variation replaces the first and keeps what the user changed (SND-03)", "[tools][variations]")
{
    const patch::PatchState base;
    const auto version = [&base] (const char* id, double value)
    {
        patch::Patch v (base);
        const std::vector<patch::ParamEdit> edits { { id, value } };
        REQUIRE (v.setParams (edits).ok());
        return v.state();
    };
    const std::vector<patch::PatchState> versions { version ("filter.cutoff_hz", 900), version ("fx.drive", 0.5) };

    patch::Patch p;
    REQUIRE_FALSE (tools::applyVariation (p, base, versions, 1).isError);
    CHECK (p.state() == versions[0]);
    REQUIRE_FALSE (tools::applyVariation (p, base, versions, 2).isError);
    CHECK (p.state() == versions[1]);

    REQUIRE_FALSE (tools::setParams (p, json::parse (R"({"changes":[{"id":"osc1.level","value":0.4}]})")).isError);
    const auto back = tools::applyVariation (p, base, versions, 0);
    REQUIRE_FALSE (back.isError);
    CHECK_THAT (back.text, ContainsSubstring ("Kept: osc1.level"));
    const auto left = patch::diff (base, p.state());
    REQUIRE (left.size() == 1);
    CHECK (left[0].id == "osc1.level");
}
