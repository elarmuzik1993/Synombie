// Sparse presets (SCH-04, SCH-05) against the prototype (reference/tests/test_patch_tools.py).
#include "synombie/patch/Diff.h"
#include "synombie/patch/Patch.h"
#include "synombie/patch/Preset.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace synombie::patch;
using Json = nlohmann::json;

namespace
{
bool anyContains (const std::vector<std::string>& lines, const std::string& part)
{
    return std::any_of (lines.begin(), lines.end(), [&] (const auto& l) { return l.find (part) != std::string::npos; });
}

Patch edited()
{
    Patch p;
    const std::vector<ParamEdit> edits { { "filter.cutoff_hz", 900 }, { "osc1.unison_voices", 5 } };
    p.setParams (edits);
    p.addModulation ("env2", "filter.cutoff_hz", 0.4);
    p.setWavetableScript ("osc1", "sin(tau*x)");
    return p;
}
} // namespace

TEST_CASE ("a preset round-trips, sparse and forward compatible",
           "[patch]") // test_preset_roundtrip_sparse_and_forward_compatible
{
    const auto p = edited();
    auto raw = Json::parse (toPresetJson (p.state()));
    CHECK (raw["format"] == "aisynth-preset");
    CHECK (raw["version"] == 1);
    CHECK (raw["values"].size() == 3); // only non-defaults, osc1.wavetable = custom included
    CHECK (raw["values"]["osc1.unison_voices"] == Json (5));
    CHECK (raw["values"]["osc1.wavetable"] == "custom");

    raw["values"]["future.param"] = 1; // from a newer version
    const auto loaded = fromPresetJson (raw.dump());
    REQUIRE (loaded.ok());
    CHECK (diff (p.state(), loaded.state).empty());
    CHECK (loaded.state == p.state());
    CHECK (anyContains (loaded.warnings, "future.param"));
}

TEST_CASE ("a default patch writes no values", "[patch]")
{
    const auto raw = Json::parse (toPresetJson (PatchState()));
    CHECK (raw["values"].empty());
    CHECK (raw["mods"].empty());
    CHECK (raw["meta"]["name"] == "Init");
}

TEST_CASE ("the file is written as the prototype writes it", "[patch]")
{
    // json.dumps(indent=1, sort_keys=True) of the default patch.
    CHECK (toPresetJson (PatchState())
           == "{\n \"format\": \"aisynth-preset\",\n \"meta\": {\n  \"name\": \"Init\",\n  \"tags\": []\n },\n"
              " \"mods\": [],\n \"values\": {},\n \"version\": 1,\n \"wavetables\": {}\n}");
}

TEST_CASE ("a newer version loads with a warning", "[patch]") // test_newer_preset_version_loads_with_warning, SCH-05
{
    auto raw = Json::parse (toPresetJson (PatchState()));
    raw["version"] = 99;
    raw["values"] = { { "filter.cutoff_hz", 900 }, { "future.param", 1 } };
    const auto loaded = fromPresetJson (raw.dump());
    REQUIRE (loaded.ok());
    CHECK (loaded.state.value ("filter.cutoff_hz") == 900.0);
    CHECK (anyContains (loaded.warnings, "version 99"));
    CHECK (anyContains (loaded.warnings, "future.param"));
}

TEST_CASE ("a preset is checked as any edit is", "[patch]")
{
    auto raw = Json::parse (toPresetJson (PatchState()));

    raw["values"] = { { "filter.cutoff_hz", 50000 } };
    const auto clamped = fromPresetJson (raw.dump());
    REQUIRE (clamped.ok());
    CHECK (clamped.state.value ("filter.cutoff_hz") == 20000.0);
    CHECK (anyContains (clamped.warnings, "clamped"));

    raw["values"] = { { "filter.type", "lp-24" } };
    CHECK (fromPresetJson (raw.dump()).error.starts_with ("filter.type must be one of"));

    raw["values"] = Json::object();
    raw["mods"] = { { { "source", "lfo1" }, { "target", "filter.type" }, { "amount", 0.5 } } };
    CHECK (fromPresetJson (raw.dump()).error.find ("not modulatable") != std::string::npos);
    raw["mods"] = { { { "source", "lfo1" }, { "target", "lfo2.depth" }, { "amount", 0.5 } } };
    CHECK (fromPresetJson (raw.dump()).error.starts_with ("An LFO cannot move an LFO's depth"));
}

TEST_CASE ("what is not a preset is refused", "[patch]")
{
    CHECK (fromPresetJson ("{").error == "Not a preset file");
    CHECK (fromPresetJson ("[]").error == "Not a preset file");
    CHECK (fromPresetJson (R"({"format": "other"})").error == "Not a preset file");
    CHECK (fromPresetJson (R"({"format": "aisynth-preset", "version": "1"})").error
           == "Preset version must be a whole number");
    CHECK (fromPresetJson (R"({"format": "aisynth-preset", "values": []})").error == "Preset values must be an object");
    CHECK (fromPresetJson (R"({"format": "aisynth-preset", "mods": [{}]})").error
           == "Preset mods need source, target and amount");

    const auto minimal = fromPresetJson (R"({"format": "aisynth-preset"})");
    REQUIRE (minimal.ok());
    CHECK (minimal.state == PatchState());
}
