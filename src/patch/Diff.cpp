#include "synombie/patch/Diff.h"

#include "Text.h"

#include "synombie/schema/Schema.h"

#include <map>
#include <set>
#include <utility>

namespace synombie::patch
{
namespace
{
using RouteKey = std::pair<std::string, std::string>;

std::map<RouteKey, double> routes (const PatchState& state)
{
    std::map<RouteKey, double> out;
    for (const auto& r : state.mods)
        out[{ r.source, r.target }] = r.amount;
    return out;
}

template <typename Map>
nlohmann::json lookup (const Map& map, const typename Map::key_type& key)
{
    const auto it = map.find (key);
    return it == map.end() ? nlohmann::json() : nlohmann::json (it->second);
}

// The prototype's fmt(): a float to four significant digits, null as none.
std::string show (const nlohmann::json& value)
{
    if (value.is_null())
        return "none";
    if (value.is_boolean())
        return value.get<bool>() ? "true" : "false";
    if (value.is_string())
        return value.get<std::string>();
    if (value.is_number_float())
        return text::g (value.get<double>(), 4);
    return value.dump();
}
} // namespace

std::vector<Change> diff (const PatchState& before, const PatchState& after)
{
    std::vector<Change> out;

    const auto specs = schema::parameters();
    for (std::size_t i = 0; i < specs.size(); ++i)
        if (before.values[i] != after.values[i])
            out.push_back ({ Change::Kind::param,
                             std::string (specs[i].id),
                             toJsonValue (specs[i], before.values[i]),
                             toJsonValue (specs[i], after.values[i]) });

    const auto a = routes (before), b = routes (after);
    std::set<RouteKey> keys;
    for (const auto& [key, amount] : a)
        keys.insert (key);
    for (const auto& [key, amount] : b)
        keys.insert (key);
    for (const auto& key : keys)
        if (auto from = lookup (a, key), to = lookup (b, key); from != to)
            out.push_back ({ Change::Kind::mod, key.first + "->" + key.second, std::move (from), std::move (to) });

    std::set<std::string> oscillators;
    for (const auto& [osc, script] : before.wavetableScripts)
        oscillators.insert (osc);
    for (const auto& [osc, script] : after.wavetableScripts)
        oscillators.insert (osc);
    for (const auto& osc : oscillators)
        if (auto from = lookup (before.wavetableScripts, osc), to = lookup (after.wavetableScripts, osc); from != to)
            out.push_back ({ Change::Kind::wavetable, osc, std::move (from), std::move (to) });

    return out;
}

std::string describeDiff (std::span<const Change> changes)
{
    std::vector<std::string> parts;
    for (const auto& c : changes)
    {
        if (c.kind == Change::Kind::wavetable)
        {
            const bool set = c.to.is_string() && ! c.to.get<std::string>().empty();
            parts.push_back (c.id + " wavetable script " + (set ? "set" : "cleared"));
            continue;
        }

        std::string unit;
        if (const auto* spec = c.kind == Change::Kind::param ? schema::find (c.id) : nullptr;
            spec != nullptr && ! spec->unit.empty())
            unit = " " + std::string (spec->unit);
        parts.push_back (c.id + " " + show (c.from) + " \xE2\x86\x92 " + show (c.to) + unit); // " → ", UTF-8
    }
    return text::join (parts, "; ");
}

} // namespace synombie::patch
