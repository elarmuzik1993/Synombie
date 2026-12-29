// The tool registry (MCP-01, MCP-02, PRV-04): what the chat and MCP are offered.
#include "synombie/schema/Schema.h"
#include "synombie/tools/Registry.h"
#include "synombie/tools/SoundGuide.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <sstream>
#include <string>

using namespace synombie;
using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;

TEST_CASE ("the chat and MCP get the same tools, and MCP undo too", "[tools]")
{
    const auto chat = tools::toolsFor (tools::Client::chat);
    auto mcp = tools::toolsFor (tools::Client::mcp);
    REQUIRE (mcp.size() == chat.size() + 1);
    CHECK (std::erase_if (mcp, [] (const tools::Tool& t) { return t.name == "undo"; }) == 1);

    std::set<std::string> names;
    for (std::size_t i = 0; i < chat.size(); ++i)
    {
        CAPTURE (chat[i].name);
        CHECK (names.insert (chat[i].name).second);
        CHECK (chat[i].name == mcp[i].name);
        CHECK (chat[i].description == mcp[i].description);
        CHECK (chat[i].inputSchema == mcp[i].inputSchema);
        CHECK (chat[i].inputSchema["type"] == "object");
        CHECK_FALSE (chat[i].description.empty());
        REQUIRE (tools::findTool (chat[i].name) != nullptr);
        CHECK (tools::findTool (chat[i].name)->inputSchema == chat[i].inputSchema);
    }
    CHECK (tools::findTool ("explode") == nullptr);
}

TEST_CASE ("a host gets the chat's tools, and each has a kind", "[tools]")
{
    using tools::Kind;
    CHECK (tools::toolsFor (tools::Client::host).size() == tools::toolsFor (tools::Client::chat).size());
    // Every tool by hand: a new one is put in a kind on purpose, never by leaving it out.
    const std::map<std::string, Kind> kinds {
        { "get_patch", Kind::reads },          { "get_sound_guide", Kind::reads },
        { "list_presets", Kind::reads },       { "render_and_analyze", Kind::measures },
        { "make_variations", Kind::measures }, { "save_preset", Kind::saves },
        { "set_params", Kind::edits },         { "add_modulation", Kind::edits },
        { "remove_modulation", Kind::edits },  { "draw_lfo", Kind::edits },
        { "apply_variation", Kind::edits },    { "load_preset", Kind::edits }
    };
    for (const auto& tool : tools::toolsFor (tools::Client::host))
    {
        CAPTURE (tool.name);
        REQUIRE (kinds.contains (tool.name));
        CHECK (tools::kindOf (tool.name) == kinds.at (tool.name));
    }
    CHECK (tools::kindOf ("explode") == Kind::edits);
}

TEST_CASE ("every required argument is one the schema describes", "[tools]")
{
    for (const auto& tool : tools::toolsFor (tools::Client::mcp))
        for (const auto& name : tool.inputSchema.value ("required", json::array()))
        {
            CAPTURE (tool.name, name);
            CHECK (tool.inputSchema["properties"].contains (name.get<std::string>()));
        }
}

TEST_CASE ("the basic level has no unions, and the same tools and arguments (PRV-04)", "[tools]")
{
    const auto full = tools::toolsFor (tools::Client::chat);
    const auto basic = tools::toolsFor (tools::Client::chat, tools::SchemaLevel::basic);
    REQUIRE (basic.size() == full.size());
    bool simplified = false;
    for (std::size_t i = 0; i < full.size(); ++i)
    {
        CAPTURE (full[i].name);
        const auto text = basic[i].inputSchema.dump();
        CHECK_THAT (text, ! ContainsSubstring ("anyOf") && ! ContainsSubstring ("oneOf"));
        CHECK (basic[i].name == full[i].name);
        CHECK (basic[i].inputSchema["properties"].size() == full[i].inputSchema["properties"].size());
        simplified = simplified || basic[i].inputSchema != full[i].inputSchema;
    }
    CHECK (simplified); // set_params has one, or this test proves nothing
}

TEST_CASE ("the instructions name every parameter, and with the tools fit a small model (NFR-05)", "[tools]")
{
    const auto text = tools::instructions();
    CHECK (text.size() <= 4096); // where Claude Code cuts
    for (const auto& spec : schema::parameters())
    {
        // Groups that are alike share a line, "lfo1/lfo2.shape": the group and the name are both on it.
        INFO (std::string (spec.id));
        std::istringstream lines (text);
        bool named = false;
        for (std::string line; std::getline (lines, line);)
        {
            const auto id = line.substr (0, line.find (' '));
            const auto dot = id.find ('.');
            named = named
                || (dot != std::string::npos && id.substr (dot + 1) == spec.name()
                    && ("/" + id.substr (0, dot) + "/").find ("/" + std::string (spec.group()) + "/")
                        != std::string::npos);
        }
        CHECK (named);
    }

    auto size = text.size();
    for (const auto& tool : tools::toolsFor (tools::Client::chat))
        size += tool.name.size() + tool.description.size() + tool.inputSchema.dump().size();
    CHECK (size / 4 < 4000); // about four characters a token, as the prototype's test counts
}

TEST_CASE ("the sound guide is JSON", "[tools]")
{
    CHECK (json::parse (tools::soundGuide(), nullptr, false).is_object());
}

TEST_CASE ("with several instances, MCP's tools take one by name (MCP-03)", "[tools]")
{
    const auto plain = tools::toolsFor (tools::Client::mcp);
    const auto several = tools::forSeveralInstances (plain);
    REQUIRE (several.size() == plain.size() + 1);
    CHECK (several.front().name == tools::listInstances);
    for (std::size_t i = 0; i < plain.size(); ++i)
    {
        auto tool = several[i + 1];
        CAPTURE (tool.name);
        CHECK (tool.name == plain[i].name);
        CHECK (tool.inputSchema["properties"].contains (tools::instanceArgument) == tools::needsInstance (tool.name));
        CHECK (tool.inputSchema.value ("required", json::array())
               == plain[i].inputSchema.value ("required", json::array()));
        tool.inputSchema["properties"].erase (tools::instanceArgument);
        CHECK (tool.inputSchema == plain[i].inputSchema); // nothing else differs from the chat's
    }
}
