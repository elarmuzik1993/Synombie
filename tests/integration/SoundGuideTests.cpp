// The sound guide an agent reads before it builds a described sound (MCP-05): every recipe is
// applied through the real tools, as an agent would, and played.
#include "synombie/engine/McpTools.h"
#include "synombie/engine/SoundGuide.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/render/NoteRender.h"
#include "synombie/schema/Schema.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

using namespace synombie;
using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;

TEST_CASE ("agents are sent to the sound guide, in text Claude Code does not cut", "[mcp][engine][guide]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());

    // Claude Code shows an agent only the first 4096 characters of a server's instructions.
    const auto instructions = tools.instructions();
    CHECK (instructions.size() <= 4096);
    CHECK_THAT (instructions, ContainsSubstring ("get_sound_guide"));

    const auto result = tools.call ("get_sound_guide", "{}");
    REQUIRE_FALSE (result.isError);
    const auto guide = json::parse (result.text);
    CHECK (guide["steps"].size() > 0);
    CHECK (guide["words"].size() > 0);
    CHECK (guide["recipes"].size() >= 10);
}

TEST_CASE ("every recipe in the sound guide applies cleanly and is heard", "[mcp][engine][guide]")
{
    const auto guide = json::parse (engine::soundGuide());
    std::set<std::string> names;

    for (const auto& recipe : guide["recipes"])
    {
        const auto name = recipe["name"].get<std::string>();
        INFO (name);
        CHECK (names.insert (name).second);
        CHECK_FALSE (recipe["play"].get<std::string>().empty());

        engine::SynthProcessor p;
        engine::McpTools tools (p.getPatchBinding());

        auto changes = json::array();
        for (const auto& [id, value] : recipe["knobs"].items())
            changes.push_back ({ { "id", id }, { "value", value } });
        const auto set = tools.call ("set_params", json { { "changes", changes } }.dump());
        INFO (set.text);
        REQUIRE_FALSE (set.isError);
        const auto reply = json::parse (set.text);
        CHECK (reply["warnings"].empty());                         // nothing out of range
        CHECK (reply["applied"].size() == recipe["knobs"].size()); // no knob listed at its default

        for (const auto& route : recipe["routes"])
        {
            const auto added =
                tools.call ("add_modulation",
                            json { { "source", route[0] }, { "target", route[1] }, { "amount", route[2] } }.dump());
            INFO (added.text);
            REQUIRE_FALSE (added.isError);
            CHECK (json::parse (added.text)["warnings"].empty());
        }

        // Its own notes: a bass is played low, the rest around middle C.
        render::Note note;
        note.midiNote = name.find ("bass") != std::string::npos ? 36 : 60;
        const auto audio = render::renderNote (p.getPatchBinding().patch().state(), note);
        float peak = 0.0f;
        bool finite = true;
        for (const auto* channel : { &audio.left, &audio.right })
            for (const auto sample : *channel)
            {
                finite = finite && std::isfinite (sample);
                peak = std::max (peak, std::abs (sample));
            }
        CHECK (finite);
        CHECK (peak > 0.05f);
        CHECK (peak < 1.0f); // one note never clips
    }
}
