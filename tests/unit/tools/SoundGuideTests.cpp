// What get_sound_guide sends for a described sound (SND-01, SND-02, NFR-05).
#include "synombie/tools/SoundGuide.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <set>
#include <string>
#include <vector>

using namespace synombie;
using json = nlohmann::json;
using Names = std::set<std::string>;

namespace
{
json guideFor (const std::string& sound)
{
    const auto result = tools::getSoundGuide ({ { "sound", sound } });
    REQUIRE_FALSE (result.isError);
    return json::parse (result.text);
}

Names namesIn (const json& entries)
{
    Names names;
    for (const auto& entry : entries)
        names.insert (entry["name"].get<std::string>());
    return names;
}
} // namespace

TEST_CASE ("tags come from the prompt's nouns and the guide's own targets (LIB-03)", "[tools][guide]")
{
    using Tags = std::vector<std::string>;
    CHECK (tools::tagsFor ("dark reese bass, please",
                           { { "centroid_hz", 400 },
                             { "attack_ms", 5 },
                             { "stereo_width", 0.5 },
                             { "movement_rate_hz", 0.4 },
                             { "brightness_movement", 0.1 } })
           == Tags { "bass", "reese", "dark", "punchy", "moving", "wide" });
    CHECK (
        tools::tagsFor (
            "two soft pads",
            { { "centroid_hz", 1200 }, { "attack_ms", 900 }, { "stereo_width", 0 }, { "movement_rate_hz", nullptr } })
        == Tags { "pad", "soft", "mono", "static" });
    CHECK (tools::tagsFor ("a lead", { { "movement_rate_hz", nullptr }, { "pitch_movement_hz", nullptr } })
           == Tags { "lead", "static" });
    CHECK (tools::tagsFor ("a lead", { { "movement_rate_hz", nullptr }, { "pitch_movement_hz", 5.5 } })
           == Tags { "lead" }); // vibrato moves
    CHECK (tools::tagsFor ("something", { { "silent", true }, { "summary", "silent" } }).empty());
    CHECK (tools::tagsFor ("reese sub 808 trap wobble growl acid pad lead bell", json::object()).size() == 8);
}

TEST_CASE ("the guide sends the recipes a description names", "[tools][guide]")
{
    const Names basses { "Reese bass", "808 sub bass", "Wobble bass", "Acid bass" };
    CHECK (namesIn (guideFor ("a dark Reese bass, wide")["recipes"]) == Names { "Reese bass" });
    CHECK (namesIn (guideFor ("REESE")["recipes"]) == Names { "Reese bass" });
    CHECK (namesIn (guideFor ("sub-bass")["recipes"]) == Names { "808 sub bass" });
    CHECK (namesIn (guideFor ("a warm bass")["recipes"]) == basses);
    CHECK (namesIn (guideFor ("two basses")["recipes"]) == basses);
    CHECK (namesIn (guideFor ("ambient pads")["recipes"]) == Names { "Warm pad" });
    CHECK (namesIn (guideFor ("a subtle pad")["recipes"]) == Names { "Warm pad" }); // whole words only
    CHECK (namesIn (guideFor ("a reese bass, then a pad")["recipes"]) == Names { "Reese bass", "Warm pad" });
}

TEST_CASE ("the guide keeps the steps, words and targets, and names what it leaves out", "[tools][guide]")
{
    const auto whole = json::parse (tools::soundGuide());
    const auto reese = guideFor ("reese bass");
    for (const auto* section : { "steps", "words", "targets", "limits" })
    {
        INFO (section);
        CHECK (reese[section] == whole[section]);
    }

    auto techniques = namesIn (reese["techniques"]);
    for (const auto& [name, hear] : reese["more"]["techniques"].items())
        CHECK (techniques.insert (name).second); // never both shown and left out
    CHECK (techniques == namesIn (whole["techniques"]));

    auto recipes = namesIn (reese["recipes"]);
    for (const auto& name : reese["more"]["recipes"])
        CHECK (recipes.insert (name.get<std::string>()).second);
    CHECK (recipes == namesIn (whole["recipes"]));

    // A technique asked for by name is sent, whether or not it suits the recipe.
    CHECK (namesIn (guideFor ("reese bass with dub echoes")["techniques"]).contains ("Dub echoes"));
    CHECK (namesIn (guideFor ("a warm pad, accented gate")["techniques"]).contains ("Accented gate"));
}

TEST_CASE ("a description that names no kind of sound gets the whole guide", "[tools][guide]")
{
    const auto whole = tools::soundGuide();
    CHECK (tools::getSoundGuide (json::object()).text == whole);
    for (const json& sound : { json ("something darker"), json (""), json (7), json (nullptr) })
    {
        INFO (sound.dump());
        const auto result = tools::getSoundGuide ({ { "sound", sound } });
        CHECK_FALSE (result.isError);
        CHECK (result.text == whole);
    }
}

TEST_CASE ("the guide sends single entries by name", "[tools][guide]")
{
    const auto result = tools::getSoundGuide ({ { "names", { "dub echoes", "Warm pad" } } });
    REQUIRE_FALSE (result.isError);
    const auto entries = json::parse (result.text);
    CHECK (entries.size() == 2);
    CHECK (namesIn (entries["techniques"]) == Names { "Dub echoes" });
    CHECK (namesIn (entries["recipes"]) == Names { "Warm pad" });

    CHECK_FALSE (tools::getSoundGuide ({ { "names", "Pumping" } }).isError); // one, sent without a list

    const auto unknown = tools::getSoundGuide ({ { "names", { "Kazoo" } } });
    CHECK (unknown.isError);
    CHECK_THAT (unknown.text, Catch::Matchers::ContainsSubstring ("Kazoo"));
    CHECK_THAT (unknown.text, Catch::Matchers::ContainsSubstring ("Dub echoes")); // what it can ask for
}

TEST_CASE ("a guide for one recipe is much smaller than the whole (NFR-05)", "[tools][guide]")
{
    const auto whole = json::parse (tools::soundGuide());
    for (const auto& recipe : whole["recipes"])
    {
        const auto name = recipe["name"].get<std::string>();
        const auto text = tools::getSoundGuide ({ { "sound", name } }).text;
        INFO (name << ": " << text.size() << " characters");
        CHECK (namesIn (json::parse (text)["recipes"]) == Names { name });
        CHECK (text.size() <= 10000);
        CHECK (text.find ("\"kinds\"") == std::string::npos);
        CHECK (text.find ("\"suits\"") == std::string::npos);
    }
}
