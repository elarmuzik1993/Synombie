// The sound guide an agent reads before it builds a described sound (MCP-05): every recipe is
// applied through the real tools, as an agent would, and played.
#include "synombie/engine/McpTools.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/render/NoteRender.h"
#include "synombie/schema/Schema.h"
#include "synombie/tools/SoundGuide.h"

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
    CHECK (guide["techniques"].size() >= 8); // SND-02

    const auto focused = tools.call ("get_sound_guide", R"({"sound":"a dark reese bass"})");
    REQUIRE_FALSE (focused.isError);
    CHECK (json::parse (focused.text)["recipes"].size() == 1);
    CHECK (tools.call ("get_sound_guide", R"({"names":["Kazoo"]})").isError);
}

namespace
{
// Applies a recipe or technique through the tools, as an agent would, checking each call.
void applyThroughTools (engine::McpTools& tools, const json& entry)
{
    if (! entry["knobs"].empty())
    {
        auto changes = json::array();
        for (const auto& [id, value] : entry["knobs"].items())
            changes.push_back ({ { "id", id }, { "value", value } });
        const auto set = tools.call ("set_params", json { { "changes", changes } }.dump());
        INFO (set.text);
        REQUIRE_FALSE (set.isError);
        CHECK (json::parse (set.text)["warnings"].empty());
    }

    if (entry.contains ("draw"))
    {
        const auto drawn = tools.call ("draw_lfo", entry["draw"].dump());
        INFO (drawn.text);
        REQUIRE_FALSE (drawn.isError);
    }

    for (const auto& route : entry["routes"])
    {
        const auto added = tools.call (
            "add_modulation", json { { "source", route[0] }, { "target", route[1] }, { "amount", route[2] } }.dump());
        INFO (added.text);
        REQUIRE_FALSE (added.isError);
        CHECK (json::parse (added.text)["warnings"].empty());
    }
}

render::StereoBuffer renderAt (engine::SynthProcessor& p, int midiNote)
{
    render::Note note;
    note.midiNote = midiNote;
    return render::renderNote (p.getPatchBinding().patch().state(), note);
}

float peakOf (const render::StereoBuffer& audio)
{
    float peak = 0.0f;
    for (const auto* channel : { &audio.left, &audio.right })
        for (const auto sample : *channel)
            peak = std::isfinite (sample) ? std::max (peak, std::abs (sample)) : 2.0f; // non-finite fails
    return peak;
}
} // namespace

TEST_CASE ("every creative technique applies on its own and over every recipe, and is heard", "[mcp][engine][guide]")
{
    // SND-02: techniques are moves to combine, each naming only valid knobs and routes. They leave
    // lfo1 and env2 alone, so a recipe's own movement survives the move.
    const auto guide = json::parse (tools::soundGuide());
    std::set<std::string> names;

    const auto steps = guide["steps"].dump();
    CHECK_THAT (steps, ContainsSubstring ("technique"));
    CHECK_THAT (steps, ContainsSubstring ("name it in your reply"));

    for (const auto& technique : guide["techniques"])
    {
        const auto name = technique["name"].get<std::string>();
        INFO (name);
        CHECK (names.insert (name).second);
        CHECK_FALSE (technique["hear"].get<std::string>().empty());
        CHECK_FALSE (technique["when"].get<std::string>().empty());
        CHECK (technique["knobs"].size() + technique["routes"].size() > 0);
        for (const auto& [id, value] : technique["knobs"].items())
            CHECK ((id.rfind ("lfo1.", 0) != 0 && id.rfind ("env2.", 0) != 0));
        bool onlyModWheel = ! technique["routes"].empty();
        for (const auto& route : technique["routes"])
        {
            CHECK ((route[0] != "lfo1" && route[0] != "env2"));
            onlyModWheel = onlyModWheel && route[0] == "modwheel";
        }
        if (technique.contains ("draw")) // the shape it draws is one it plays, on an LFO of its own
        {
            const auto& routes = technique["routes"];
            const auto& lfo = technique["draw"]["lfo"];
            CHECK (lfo != "lfo1");
            CHECK (std::any_of (routes.begin(), routes.end(), [&lfo] (const auto& route) { return route[0] == lfo; }));
        }

        // Over the default patch and over every recipe: a technique is added to a sound, not a sound.
        auto bases =
            json::array ({ json { { "name", "default" }, { "knobs", json::object() }, { "routes", json::array() } } });
        for (const auto& recipe : guide["recipes"])
            bases.push_back (recipe);

        // A technique's "when" says where it fits (a filter move is silent with the filter off or
        // its cutoff high), so it must be heard over more than half the sounds, not all.
        size_t heard = 0;
        for (const auto& base : bases)
        {
            const auto baseName = base["name"].get<std::string>();
            INFO ("over " << baseName);
            const int midiNote = baseName.find ("bass") != std::string::npos ? 36 : 60;

            engine::SynthProcessor p;
            engine::McpTools tools (p.getPatchBinding());
            applyThroughTools (tools, base);
            const auto before = renderAt (p, midiNote);
            applyThroughTools (tools, technique);
            const auto after = renderAt (p, midiNote);

            const auto peak = peakOf (after);
            CHECK (peak > 0.05f);
            CHECK (peak < 1.0f); // one note never clips

            // Heard: the note changes. The offline note leaves the mod wheel down, so a technique
            // played only from the wheel is silent here by design.
            REQUIRE (before.left.size() == after.left.size());
            float difference = 0.0f;
            for (size_t i = 0; i < after.left.size(); ++i)
                difference = std::max ({ difference, std::abs (after.left[i] - before.left[i]),
                                         std::abs (after.right[i] - before.right[i]) });
            if (difference > 0.01f)
                ++heard;
        }

        // The offline note leaves the mod wheel down, so a technique played only from the wheel
        // is silent here by design.
        if (onlyModWheel)
            CHECK (heard == 0);
        else
            CHECK (heard * 2 > bases.size());
    }
}

TEST_CASE ("every technique the guide picks for a recipe is heard over it", "[mcp][engine][guide]")
{
    const auto whole = json::parse (tools::soundGuide());
    for (const auto& recipe : whole["recipes"])
    {
        const auto name = recipe["name"].get<std::string>();
        INFO (name);
        const auto focused = json::parse (tools::getSoundGuide ({ { "sound", name } }).text);
        CHECK (focused["techniques"].size() >= 3);
        CHECK (focused["techniques"].size() <= 5);

        for (const auto& technique : focused["techniques"])
        {
            INFO (technique["name"].get<std::string>());
            if (technique["name"] == "Mod wheel lift")
                continue; // the offline note leaves the wheel down

            engine::SynthProcessor p;
            engine::McpTools tools (p.getPatchBinding());
            const int midiNote = recipe["check"]["note"];
            applyThroughTools (tools, recipe);
            const auto before = renderAt (p, midiNote);
            applyThroughTools (tools, technique);
            const auto after = renderAt (p, midiNote);

            CHECK (peakOf (after) < 1.0f);
            REQUIRE (before.left.size() == after.left.size());
            float difference = 0.0f;
            for (size_t i = 0; i < after.left.size(); ++i)
                difference = std::max (difference, std::abs (after.left[i] - before.left[i]));
            CHECK (difference > 0.01f);
        }
    }
}

TEST_CASE ("two techniques from different sources stack over a recipe (ENG-13)", "[mcp][engine][guide]")
{
    // What the guide allows for a surprise: another source, another target. Each is still heard on top of the
    // other, and the note does not clip.
    const auto whole = json::parse (tools::soundGuide());
    const auto conflict = [] (const json& a, const json& b)
    {
        for (const auto& [id, value] : a["knobs"].items())
            if (b["knobs"].contains (id))
                return true;
        for (const auto& mine : a["routes"])
            for (const auto& other : b["routes"])
                if (mine[0] == other[0] || mine[1] == other[1])
                    return true;
        return false;
    };
    int stacked = 0;
    for (const auto& recipe : whole["recipes"])
    {
        const auto techniques = json::parse (tools::getSoundGuide ({ { "sound", recipe["name"] } }).text)["techniques"];
        for (size_t i = 0; i < techniques.size(); ++i)
            for (size_t j = i + 1; j < techniques.size(); ++j)
            {
                const auto &first = techniques[i], &second = techniques[j];
                if (first["routes"].empty() || second["routes"].empty() || conflict (first, second)
                    || first["name"] == "Mod wheel lift" || second["name"] == "Mod wheel lift")
                    continue;
                INFO (recipe["name"] << ": " << first["name"] << " + " << second["name"]);
                engine::SynthProcessor p;
                engine::McpTools tools (p.getPatchBinding());
                const int midiNote = recipe["check"]["note"];
                applyThroughTools (tools, recipe);
                applyThroughTools (tools, first);
                const auto before = renderAt (p, midiNote);
                applyThroughTools (tools, second);
                const auto after = renderAt (p, midiNote);
                CHECK (peakOf (after) < 1.0f);
                float difference = 0.0f;
                for (size_t s = 0; s < after.left.size(); ++s)
                    difference = std::max (difference, std::abs (after.left[s] - before.left[s]));
                CHECK (difference > 0.02f * peakOf (before)); // some turn the volume down
                ++stacked;
            }
    }
    CHECK (stacked >= 10); // most recipes have a pair, or the sources are not spread well
}

TEST_CASE ("every recipe in the sound guide applies cleanly and is heard", "[mcp][engine][guide]")
{
    const auto guide = json::parse (tools::soundGuide());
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
