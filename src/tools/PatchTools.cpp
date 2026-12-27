#include "synombie/tools/PatchTools.h"

#include "synombie/patch/Diff.h"
#include "synombie/patch/LfoPoints.h"
#include "synombie/schema/Schema.h"

#include <set>
#include <string>
#include <utility>
#include <vector>

namespace synombie::tools
{

namespace
{
using json = nlohmann::json;

std::string summaryOf (const std::vector<patch::Change>& changes)
{
    const auto text = patch::describeDiff (changes);
    return text.empty() ? "no change" : text;
}

/** A route tool's source and target; empty strings when either is missing or no string. */
std::pair<std::string, std::string> routeIn (const json& args)
{
    const auto text = [&args] (const char* key)
    {
        const auto it = args.find (key);
        return it != args.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    auto source = text ("source"), target = text ("target");
    if (source.empty() || target.empty())
        return {};
    return { std::move (source), std::move (target) };
}

constexpr const char* badRoute = "source and target must be strings, as get_patch and the tool's schema name them.";
} // namespace

ToolResult getPatch (const patch::PatchState& state)
{
    const patch::PatchState defaults;
    auto values = json::object();
    for (const auto& change : patch::diff (defaults, state))
        if (change.kind == patch::Change::Kind::param)
            values[change.id] = change.to;
    auto routes = json::array();
    for (const auto& route : state.mods)
        routes.push_back ({ { "source", route.source }, { "target", route.target }, { "amount", route.amount } });

    json out { { "name", state.meta.value ("name", "") },
               { "non_default_values", std::move (values) },
               { "modulation", std::move (routes) },
               { "wavetable_scripts", state.wavetableScripts },
               { "note", "Parameters not listed are at their defaults (see the schema in the instructions)." } };
    for (const auto& [lfo, points] : state.lfoPoints)
        out["lfo_points"][lfo] = patch::toJson (points);
    return { false, out.dump() };
}

ToolResult setParams (patch::Patch& patch, const json& args)
{
    const auto list = args.find ("changes");
    if (list == args.end() || ! list->is_array() || list->empty())
        return { true, "changes must be a non-empty list of {id, value}." };

    std::vector<patch::ParamEdit> edits;
    for (const auto& item : *list)
    {
        const auto id = item.is_object() ? item.find ("id") : item.end();
        const auto value = item.is_object() ? item.find ("value") : item.end();
        if (! item.is_object() || id == item.end() || ! id->is_string() || value == item.end())
            return { true, "No changes applied. Each change needs an id and a value." };
        edits.push_back ({ id->get<std::string>(), *value });
    }

    const auto result = patch.setParams (edits);
    if (! result.ok())
        return { true, result.error };

    auto applied = json::array();
    for (const auto& c : result.changes)
        applied.push_back ({ { "id", c.id }, { "from", c.from }, { "to", c.to } });
    return { false,
             json { { "applied", std::move (applied) },
                    { "summary", summaryOf (result.changes) },
                    { "warnings", result.warnings } }
                 .dump() };
}

ToolResult addModulation (patch::Patch& patch, const json& args)
{
    const auto [source, target] = routeIn (args);
    if (source.empty())
        return { true, badRoute };
    const auto result = patch.addModulation (source, target, args.value ("amount", json()));
    if (! result.ok())
        return { true, result.error };

    json route { { "source", source }, { "target", target } };
    if (! result.changes.empty() && result.changes[0].from.is_null())
    {
        route["amount"] = result.changes[0].to;
        return { false, json { { "added", std::move (route) }, { "warnings", result.warnings } }.dump() };
    }

    // The route was there: its old amount and its new one, equal when nothing changed.
    for (const auto& r : patch.state().mods)
        if (r.source == source && r.target == target)
        {
            route["from"] = result.changes.empty() ? json (r.amount) : result.changes[0].from;
            route["to"] = r.amount;
        }
    return { false, json { { "updated", std::move (route) }, { "warnings", result.warnings } }.dump() };
}

ToolResult removeModulation (patch::Patch& patch, const json& args)
{
    const auto [source, target] = routeIn (args);
    if (source.empty())
        return { true, badRoute };
    const auto result = patch.removeModulation (source, target);
    if (! result.ok())
        return { true, result.error };
    return { false, json { { "removed", { { "source", source }, { "target", target } } } }.dump() };
}

ToolResult drawLfo (patch::Patch& patch, const json& args)
{
    const auto lfo = args.find ("lfo");
    if (lfo == args.end() || ! lfo->is_string())
        return { true, "lfo must be a string: lfo1 to lfo4." };
    if (args.contains ("points") == args.contains ("steps"))
        return { true, "Give either points or steps." };

    auto points = args.value ("points", json());
    if (const auto steps = args.find ("steps"); steps != args.end())
    {
        constexpr auto most = schema::maxLfoPoints / 2;
        if (! steps->is_array() || steps->size() < 2 || steps->size() > most)
            return { true, "steps must be a list of 2 to " + std::to_string (most) + " levels." };
        points = json::array();
        const auto count = static_cast<double> (steps->size());
        for (std::size_t i = 0; i < steps->size(); ++i)
            for (const auto end : { i, i + 1 })
                points.push_back (json::array ({ static_cast<double> (end) / count, (*steps)[i] }));
    }

    const auto name = lfo->get<std::string>();
    const auto result = patch.setLfoPoints (name, points);
    if (! result.ok())
        return { true, result.error };
    return { false,
             json { { "lfo", name },
                    { "points", patch::toJson (patch.state().lfoPoints.find (name)->second) },
                    { "summary", summaryOf (result.changes) },
                    { "warnings", result.warnings } }
                 .dump() };
}

ToolResult applyVariation (patch::Patch& patch, const patch::PatchState& base,
                           std::span<const patch::PatchState> versions, std::size_t choice)
{
    const auto& wanted = choice == 0 ? base : versions[choice - 1];
    std::set<std::string> moved;
    for (const auto& v : versions)
        for (const auto& c : patch::diff (base, v))
            moved.insert (c.id);

    std::vector<patch::Change> elsewhere;
    for (auto& c : patch::diff (base, patch.state()))
        if (! moved.contains (c.id))
            elsewhere.push_back (std::move (c));

    // On a copy, put in place once every edit has passed: a refusal half way changes nothing.
    patch::Patch edited (patch.state());
    std::string error;
    const auto keep = [&error] (const patch::EditResult& result)
    {
        if (error.empty())
            error = result.error;
    };
    const auto specs = schema::parameters();
    std::vector<patch::ParamEdit> edits;
    for (std::size_t i = 0; i < specs.size(); ++i)
        if (moved.contains (std::string (specs[i].id)))
            edits.push_back ({ std::string (specs[i].id), patch::toJsonValue (specs[i], wanted.values[i]) });
    if (! edits.empty())
        keep (edited.setParams (edits));
    for (const auto& r : wanted.mods)
        if (moved.contains (r.source + "->" + r.target))
            keep (edited.addModulation (r.source, r.target, r.amount));
    if (! error.empty())
        return { true, "Nothing was changed. " + error };

    const auto changes = patch::diff (patch.state(), edited.state());
    patch.replace (edited.state());

    auto warnings = json::array();
    if (! elsewhere.empty())
        warnings.push_back ("The patch was changed after the variations were made, so this will not measure as "
                            "reported. Kept: "
                            + patch::describeDiff (elsewhere));
    return { false,
             json { { "variation", choice }, { "summary", summaryOf (changes) }, { "warnings", std::move (warnings) } }
                 .dump() };
}

} // namespace synombie::tools
