// What people read in place of ids (docs/plans/2026-12-26-usability-pass.md, step 2).
#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"
#include "synombie/schema/ValueText.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

using namespace synombie::schema;

TEST_CASE ("no name shows an id, and no two parameters share one", "[schema][names]")
{
    std::set<std::string> all;
    for (const auto& spec : parameters())
    {
        INFO (std::string (spec.id));
        for (const auto& text :
             { groupName (spec.group()), displayName (spec), fullName (spec), displayDescription (spec) })
        {
            CHECK_FALSE (text.empty());
            CHECK (text.find ('_') == std::string::npos);
        }
        CHECK (all.insert (fullName (spec)).second);

        std::set<std::string> options;
        for (std::size_t i = 0; i < spec.options.size(); ++i)
        {
            const auto name = optionName (spec, i);
            INFO (name);
            CHECK (name.find ('_') == std::string::npos);
            CHECK (options.insert (name).second);
            const auto typed = parseValue (spec, name);
            CHECK ((typed.has_value() && static_cast<std::size_t> (*typed) == i));
        }
    }
    for (const auto source : modSources())
        CHECK (sourceName (source) != source);
}

TEST_CASE ("names read as intended", "[schema][names]")
{
    CHECK (fullName (*find ("osc1.wt_pos")) == "Osc 1 Position");
    CHECK (fullName (*find ("env1.attack_ms")) == "Amp env Attack");
    CHECK (fullName (*find ("env2.attack_ms")) == "Mod env 1 Attack");
    CHECK (fullName (*find ("env3.attack_ms")) == "Mod env 2 Attack");
    CHECK (fullName (*find ("lfo4.phase")) == "LFO 4 Phase");
    CHECK (fullName (*find ("fx.delay_ms")) == "Delay time");
    CHECK (fullName (*find ("fx.reverb_decay_ms")) == "Reverb decay");
    CHECK (fullName (*find ("voice.bend_range_st")) == "Voice Bend range");
    CHECK (fullName (*find ("voice.pitch_st")) == "Voice Pitch");
    CHECK (fullName (*find ("voice.tune_cents")) == "Voice Fine tune");
    CHECK (fullName (*find ("master.volume_db")) == "Master Volume");
    CHECK (sectionName (*find ("fx.delay_ms")) == "Delay");
    CHECK (sectionOf (*find ("fx.reverb_mix")) == "fx.reverb");
    CHECK (shortName (*find ("fx.delay_ms")) == "Time");
    CHECK (shortName (*find ("fx.reverb_mix")) == "Mix");
    CHECK (shortName (*find ("fx.drive")) == "Amount");
    CHECK (shortName (*find ("osc1.wt_pos")) == "Position");
    CHECK (sectionOf (*find ("lfo2.rate_hz")) == "lfo2");
    CHECK (routeName ("lfo1", "filter.cutoff_hz") == "LFO 1 \xE2\x86\x92 Filter Cutoff");
    CHECK (sourceName ("modwheel") == "Mod wheel");

    const auto& sync = *find ("lfo1.sync");
    const auto named = [&sync] (const char* id)
    { return optionName (sync, static_cast<std::size_t> (parseValue (sync, id).value())); };
    CHECK (named ("off") == "Off");
    CHECK (named ("1bar") == "1 bar");
    CHECK (named ("8bar") == "8 bars");
    CHECK (named ("1/8") == "1/8");
    CHECK (named ("1/8d") == "1/8 dotted");
    CHECK (named ("1/16t") == "1/16 triplet");
    CHECK (displayDescription (sync).find ("Off = Rate") == std::string::npos); // words stay as they were
    CHECK (displayDescription (sync).find ("off = Rate") != std::string::npos);
}

TEST_CASE ("a parameter without a name of its own gets one from its id", "[schema][names]")
{
    ParamSpec spec;
    spec.id = "ring_mod.carrier_level_db";
    CHECK (fullName (spec) == "Ring mod Carrier level");
}
