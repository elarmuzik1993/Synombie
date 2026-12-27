#include "synombie/patch/Preset.h"

#include "synombie/patch/Coerce.h"
#include "synombie/patch/LfoPoints.h"
#include "synombie/patch/Patch.h"
#include "synombie/schema/Schema.h"

#include <cstdint>
#include <utility>

namespace synombie::patch
{
namespace
{
LoadedPreset refuse (std::string message)
{
    LoadedPreset result;
    result.error = std::move (message);
    return result;
}
} // namespace

std::string toPresetJson (const PatchState& state)
{
    const auto specs = schema::parameters();
    auto values = nlohmann::json::object();
    for (std::size_t i = 0; i < specs.size(); ++i)
        if (state.values[i] != specs[i].defaultValue)
            values[std::string (specs[i].id)] = toJsonValue (specs[i], state.values[i]);

    auto mods = nlohmann::json::array();
    for (const auto& r : state.mods)
        mods.push_back ({ { "source", r.source }, { "target", r.target }, { "amount", r.amount } });

    auto wavetables = nlohmann::json::object();
    for (const auto& [osc, script] : state.wavetableScripts)
        wavetables[osc] = script;

    nlohmann::json preset = { { "format", std::string (presetFormat) },
                              { "version", presetVersion },
                              { "meta", state.meta },
                              { "values", values },
                              { "mods", mods },
                              { "wavetables", wavetables } };
    for (const auto& [lfo, points] : state.lfoPoints)
        preset["lfos"][lfo] = toJson (points); // left out when nothing is drawn
    return preset.dump (1);                    // nlohmann's objects keep keys sorted, as sort_keys=True does
}

LoadedPreset fromPresetJson (std::string_view text)
{
    const auto raw = nlohmann::json::parse (text, nullptr, false);
    if (raw.is_discarded() || ! raw.is_object())
        return refuse ("Not a preset file");
    if (const auto format = raw.find ("format");
        format == raw.end() || ! format->is_string() || format->get<std::string>() != presetFormat)
        return refuse ("Not a preset file");

    LoadedPreset result;

    const auto version = raw.value ("version", nlohmann::json (0));
    if (! version.is_number_integer())
        return refuse ("Preset version must be a whole number");
    if (version.get<std::int64_t>() > presetVersion)
        result.warnings.push_back ("preset version " + version.dump() + " is newer than this synth's "
                                   + std::to_string (presetVersion) + "; unknown parameters skipped");

    PatchState state;
    if (raw.contains ("meta"))
        state.meta = raw["meta"];

    const auto values = raw.value ("values", nlohmann::json::object());
    if (! values.is_object())
        return refuse ("Preset values must be an object");
    for (const auto& [id, value] : values.items())
    {
        const auto index = indexOf (id);
        if (! index)
        {
            result.warnings.push_back ("skipped unknown parameter " + id);
            continue;
        }
        auto c = coerce (id, value);
        if (! c.ok())
            return refuse (std::move (c.error));
        if (! c.warning.empty())
            result.warnings.push_back (std::move (c.warning));
        state.values[*index] = c.value;
    }

    const auto mods = raw.value ("mods", nlohmann::json::array());
    if (! mods.is_array())
        return refuse ("Preset mods must be a list");
    Patch patch (std::move (state));
    for (const auto& m : mods)
    {
        if (! m.is_object() || ! m.contains ("source") || ! m["source"].is_string() || ! m.contains ("target")
            || ! m["target"].is_string() || ! m.contains ("amount"))
            return refuse ("Preset mods need source, target and amount");
        auto r = patch.addModulation (m["source"].get<std::string>(), m["target"].get<std::string>(), m["amount"]);
        if (! r.ok())
            return refuse (std::move (r.error));
        for (auto& w : r.warnings)
            result.warnings.push_back (std::move (w));
    }
    result.state = patch.state();

    const auto wavetables = raw.value ("wavetables", nlohmann::json::object());
    if (! wavetables.is_object())
        return refuse ("Preset wavetables must be an object");
    for (const auto& [osc, script] : wavetables.items())
    {
        if (! script.is_string())
            return refuse ("Preset wavetable scripts must be strings");
        result.state.wavetableScripts[osc] = script.get<std::string>();
    }

    const auto lfos = raw.value ("lfos", nlohmann::json::object());
    if (! lfos.is_object())
        return refuse ("Preset lfos must be an object");
    for (const auto& [lfo, points] : lfos.items())
    {
        auto checked = checkLfoPoints (lfo, points);
        if (! checked.ok())
            return refuse (lfo + ": " + checked.error);
        for (auto& w : checked.warnings)
            result.warnings.push_back (lfo + ": " + w);
        result.state.lfoPoints[lfo] = std::move (checked.points);
    }

    return result;
}

} // namespace synombie::patch
