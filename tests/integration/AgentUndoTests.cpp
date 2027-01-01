// The undo tool (MCP-07): an agent takes back its own edits, newest first, and never the user's.
#include "synombie/engine/McpTools.h"
#include "synombie/engine/Parameters.h"
#include "synombie/engine/SynthProcessor.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <string>

using namespace synombie;
using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;

namespace
{
void moveKnob (engine::SynthProcessor& p, std::string_view id, float normalised)
{
    p.getState().getParameter (engine::params::idFor (id).getParamID())->setValueNotifyingHost (normalised);
}
} // namespace

TEST_CASE ("undo takes back an agent's edits, newest first (MCP-07)", "[mcp][engine][undo]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());
    auto& binding = p.getPatchBinding();
    const auto call = [&tools] (const char* name, const char* arguments = "{}")
    {
        const auto result = tools.call (name, arguments);
        INFO (name << ": " << result.text);
        REQUIRE_FALSE (result.isError);
        return result.text;
    };
    const auto undo = [&tools] { return tools.call ("undo", "{}"); };
    const auto bytes = [&binding] { return binding.toPresetJson(); };

    CHECK (undo().isError); // nothing yet
    const auto start = bytes();

    SECTION ("each editing tool makes one step")
    {
        call ("set_params", R"({"changes":[{"id":"filter.cutoff_hz","value":700},{"id":"fx.drive","value":0.3}]})");
        const auto afterKnobs = bytes();
        call ("add_modulation", R"({"source":"lfo1","target":"filter.cutoff_hz","amount":0.2})");
        const auto afterRoute = bytes();
        call ("remove_modulation", R"({"source":"lfo1","target":"filter.cutoff_hz"})");
        call ("make_variations", R"({"seed":1,"count":2,"hold_s":0.2})");
        const auto beforeVariation = bytes();
        call ("apply_variation", R"({"seed":1,"variation":1})");

        for (const auto& expected : { beforeVariation, afterRoute, afterKnobs, start })
        {
            const auto result = undo();
            INFO (result.text);
            REQUIRE_FALSE (result.isError);
            CHECK_FALSE (json::parse (result.text)["undone"].get<std::string>().empty());
            CHECK (bytes() == expected);
        }
        CHECK (undo().isError);
        CHECK (bytes() == start);
    }
    SECTION ("a refused edit, or one that changes nothing, is no step")
    {
        call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.3}]})");
        CHECK (tools.call ("set_params", R"({"changes":[{"id":"fx.nope","value":1}]})").isError);
        call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.3}]})");
        REQUIRE_FALSE (undo().isError);
        CHECK (bytes() == start);
    }
    SECTION ("a knob moved since refuses it, and the patch stays")
    {
        call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.3}]})");
        moveKnob (p, "filter.resonance", 0.9f);
        const auto before = bytes();
        const auto refused = undo();
        CHECK (refused.isError);
        CHECK_THAT (refused.text, ContainsSubstring ("filter.resonance"));
        CHECK (bytes() == before);
    }
    SECTION ("a knob moved between two edits: the later one is undone, the knob kept, the earlier refused")
    {
        call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.3}]})");
        moveKnob (p, "filter.resonance", 0.9f);
        const auto between = bytes();
        call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.6}]})");
        REQUIRE_FALSE (undo().isError);
        CHECK (bytes() == between);
        CHECK (undo().isError);
        CHECK (bytes() == between);
    }
    SECTION ("a route changed by hand, or a project loaded, refuses it")
    {
        call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.3}]})");
        const auto edited = bytes();
        REQUIRE (binding.addModulation ("lfo2", "fx.drive", 0.1).ok());
        CHECK (undo().isError);
        REQUIRE (binding.removeModulation ("lfo2", "fx.drive").ok());
        REQUIRE (binding.loadPresetJson (edited).ok()); // the same sound, but its history is gone
        CHECK (undo().isError);
        CHECK (bytes() == edited);
    }
    SECTION ("a name is no step, and the edit before it can still be undone (SND-06)")
    {
        call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.3}]})");
        CHECK (json::parse (call ("name_sound", R"({"name":" Midnight Reese "})"))["name"] == "Midnight Reese");
        CHECK (json::parse (call ("get_patch"))["name"] == "Midnight Reese");
        for (const auto* bad :
             { R"({"name":"   "})", R"({"name":"a\nb"})", R"({"name":7})", R"({"name":"Init"})", "{}" })
        {
            INFO (bad);
            CHECK (tools.call ("name_sound", bad).isError);
        }
        CHECK (tools.call ("name_sound", json { { "name", std::string (65, 'x') } }.dump()).isError);
        CHECK (json::parse (call ("get_patch"))["name"] == "Midnight Reese");
        REQUIRE_FALSE (undo().isError);
        CHECK (bytes() == start); // the name went with the sound
        CHECK (undo().isError);
    }
}
