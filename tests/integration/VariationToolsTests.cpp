// make_variations and apply_variation (SND-03): measured versions of the live patch, which stays
// as it is until one is applied, as one undo step.
#include "synombie/engine/McpTools.h"
#include "synombie/engine/SoundCheck.h"
#include "synombie/engine/SoundGuide.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/patch/Diff.h"
#include "synombie/render/Variations.h"
#include "synombie/schema/Schema.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <optional>
#include <set>
#include <string>
#include <vector>

using namespace synombie;
using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;

namespace
{
json callOk (engine::McpTools& tools, const char* name, const json& arguments = json::object())
{
    const auto result = tools.call (name, arguments.dump());
    INFO (name << ": " << result.text);
    REQUIRE_FALSE (result.isError);
    return json::parse (result.text);
}

std::optional<std::string> undo (engine::SynthProcessor& p)
{
    return p.getPatchBinding().edit ([] (patch::Patch& model) { return model.undo(); });
}
} // namespace

TEST_CASE ("make_variations measures versions and leaves the patch alone (SND-03)", "[mcp][ears][engine][variations]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());
    callOk (tools, "add_modulation", { { "source", "lfo1" }, { "target", "filter.cutoff_hz" }, { "amount", 0.2 } });
    const auto before = p.getPatchBinding().toPresetJson();

    const json args { { "seed", 11 }, { "count", 3 }, { "hold_s", 0.3 } };
    const auto made = callOk (tools, "make_variations", args);
    INFO (made.dump (1));
    CHECK (made["seed"] == 11);
    CHECK (made["original"].contains ("centroid_hz"));
    REQUIRE (made["variations"].size() == 3);
    std::set<std::string> changes;
    for (const auto& v : made["variations"])
    {
        CHECK (v["measurements"].contains ("centroid_hz"));
        CHECK_FALSE (v["changes"].get<std::string>().empty());
        changes.insert (v["changes"]);
    }
    CHECK (changes.size() == 3);
    CHECK (p.getPatchBinding().toPresetJson() == before);
    CHECK_FALSE (undo (p).has_value());

    CHECK (callOk (tools, "make_variations", args) == made); // same seed, same answer

    for (const auto* bad :
         { R"({"count":1})", R"({"count":9})", R"({"count":2.5})", R"({"strength":0})", R"({"strength":1.5})",
           R"({"seed":-1})", R"({"seed":"x"})", R"({"note":5})", "[]", "{broken" })
    {
        INFO (bad);
        CHECK (tools.call ("make_variations", bad).isError);
    }

    callOk (tools, "set_params", { { "changes", { { { "id", "osc1.enabled" }, { "value", false } } } } });
    const auto silent = tools.call ("make_variations", "{}");
    CHECK (silent.isError);
    CHECK_THAT (silent.text, ContainsSubstring ("oscillators are off"));
}

TEST_CASE ("apply_variation is one undo step, and a second choice replaces the first (SND-03)",
           "[mcp][ears][engine][variations]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());
    auto& binding = p.getPatchBinding();
    callOk (tools, "add_modulation", { { "source", "lfo1" }, { "target", "filter.cutoff_hz" }, { "amount", 0.2 } });
    const auto original = binding.toPresetJson();

    CHECK (tools.call ("apply_variation", R"({"seed":3,"variation":1})").isError); // none made yet

    callOk (tools, "make_variations", { { "seed", 3 }, { "count", 4 }, { "hold_s", 0.2 }, { "strength", 1 } });
    const auto apply = [&] (int n) { return callOk (tools, "apply_variation", { { "seed", 3 }, { "variation", n } }); };

    apply (2);
    const auto second = binding.toPresetJson();
    CHECK (second != original);
    CHECK (undo (p) == "Variation 2");
    CHECK (binding.toPresetJson() == original);
    CHECK_FALSE (undo (p).has_value()); // one step, knobs and routes together

    apply (1);
    const auto first = binding.toPresetJson();
    CHECK (first != second);
    CHECK (apply (2)["warnings"].empty());
    CHECK (binding.toPresetJson() == second); // nothing of the first is left
    apply (0);
    CHECK (binding.toPresetJson() == original);

    // A knob the variations never touch, moved since: kept, and said.
    callOk (tools, "set_params", { { "changes", { { { "id", "osc1.semitones" }, { "value", 12 } } } } });
    const auto warnings = apply (1)["warnings"];
    REQUIRE (warnings.size() == 1);
    CHECK_THAT (warnings[0].get<std::string>(), ContainsSubstring ("osc1.semitones"));
    CHECK (binding.patch().state().value ("osc1.semitones") > 11.0);

    for (const auto* bad : { R"({"seed":4,"variation":1})", R"({"seed":3,"variation":5})",
                             R"({"seed":3,"variation":-1})", R"({"seed":3})", R"({"variation":1})", "[]", "{broken" })
    {
        INFO (bad);
        const auto before = binding.toPresetJson();
        CHECK (tools.call ("apply_variation", bad).isError);
        CHECK (binding.toPresetJson() == before);
    }
}

TEST_CASE ("variations of every recipe stay clean and mostly keep its words (SND-03)",
           "[mcp][ears][engine][guide][variations]")
{
    const auto guide = json::parse (engine::soundGuide());
    int met = 0, asked = 0;
    for (const auto& recipe : guide["recipes"])
    {
        patch::Patch p;
        std::vector<patch::ParamEdit> edits;
        for (const auto& [id, value] : recipe["knobs"].items())
            edits.push_back ({ id, value });
        REQUIRE (p.setParams (edits).ok());
        for (const auto& r : recipe["routes"])
            REQUIRE (p.addModulation (r[0].get<std::string>(), r[1].get<std::string>(), r[2]).ok());

        render::Note note;
        note.midiNote = recipe["check"]["note"];
        note.holdSeconds = recipe["check"]["hold_s"];
        for (const auto& version : render::makeVariations (p.state(), { 8, 1, 0.5 }))
        {
            const auto m = json::parse (engine::renderAndAnalyze (version, note));
            INFO (recipe["name"].get<std::string>()
                  << ": " << patch::describeDiff (patch::diff (p.state(), version)) << "\n"
                  << m.dump());
            REQUIRE_FALSE (m.contains ("silent"));
            CHECK (m["clipping"] == false);
            for (const auto& word : recipe["is"])
                for (const auto& [field, range] : guide["targets"][word.get<std::string>()].items())
                {
                    const auto hit = m[field].is_number() && (range[0].is_null() || m[field] >= range[0])
                        && (range[1].is_null() || m[field] <= range[1]);
                    UNSCOPED_INFO (word << (hit ? " met" : " missed"));
                    met += hit ? 1 : 0;
                    ++asked;
                }
        }
    }
    INFO (met << " of " << asked << " targets met");
    CHECK (met >= asked * 9 / 10);
}
