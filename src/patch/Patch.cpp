#include "synombie/patch/Patch.h"

#include "Text.h"

#include "synombie/patch/CloseMatches.h"
#include "synombie/patch/Coerce.h"
#include "synombie/patch/LfoPoints.h"
#include "synombie/schema/Schema.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>

namespace synombie::patch
{
namespace
{
EditResult refuse (std::string message)
{
    EditResult result;
    result.error = std::move (message);
    return result;
}
} // namespace

Patch::Patch (PatchState initial)
    : current (std::move (initial))
{
}

void Patch::reset (PatchState initial)
{
    current = std::move (initial);
    open.reset();
    undoSteps.clear();
    redoSteps.clear();
}

void Patch::begin (std::string label)
{
    if (! open)
        open.emplace (std::move (label), current);
}

std::vector<Change> Patch::commit()
{
    if (! open)
        return {};

    auto [label, before] = std::move (*open);
    open.reset();

    auto changes = diff (before, current);
    if (! changes.empty())
    {
        addUndoStep (std::move (label), std::move (before));
        redoSteps.clear();
    }
    return changes;
}

void Patch::reject()
{
    if (! open)
        return;
    current = std::move (open->second);
    open.reset();
}

std::vector<Change> Patch::pending() const
{
    return open ? diff (open->second, current) : std::vector<Change>();
}

void Patch::addUndoStep (std::string label, PatchState before)
{
    if (undoSteps.size() >= maxUndoSteps)
        undoSteps.erase (undoSteps.begin());
    undoSteps.push_back ({ std::move (label), std::move (before), ++stepsMade });
}

std::optional<std::uint64_t> Patch::newestStep() const noexcept
{
    return undoSteps.empty() ? std::nullopt : std::optional (undoSteps.back().number);
}

std::optional<std::string> Patch::undo()
{
    if (undoSteps.empty())
        return std::nullopt;
    auto [label, before, number] = std::move (undoSteps.back());
    undoSteps.pop_back();
    redoSteps.push_back ({ label, std::move (current), number });
    current = std::move (before);
    return label;
}

std::optional<std::string> Patch::redo()
{
    if (redoSteps.empty())
        return std::nullopt;
    auto [label, after, number] = std::move (redoSteps.back());
    redoSteps.pop_back();
    addUndoStep (label, std::move (current));
    current = std::move (after);
    return label;
}

EditResult Patch::setParams (std::span<const ParamEdit> edits)
{
    if (edits.empty())
        return refuse ("changes must be a non-empty list of {id, value}");

    // Staged in first-mention order; a repeated id keeps its last value, as a Python dict does.
    std::vector<std::pair<std::size_t, double>> staged;
    EditResult result;
    std::vector<std::string> errors;
    for (const auto& edit : edits)
    {
        auto c = coerce (edit.id, edit.value);
        if (! c.ok())
        {
            errors.push_back (std::move (c.error));
            continue;
        }
        if (! c.warning.empty())
            result.warnings.push_back (std::move (c.warning));

        const auto index = *indexOf (edit.id);
        const auto it =
            std::find_if (staged.begin(), staged.end(), [index] (const auto& s) { return s.first == index; });
        if (it != staged.end())
            it->second = c.value;
        else
            staged.emplace_back (index, c.value);
    }
    if (! errors.empty()) // all or nothing (PAT-02)
        return refuse ("No changes applied. " + text::join (errors, " "));

    const auto specs = schema::parameters();
    for (const auto& [index, value] : staged)
    {
        auto& slot = current.values[index];
        if (slot == value)
            continue;
        result.changes.push_back ({ Change::Kind::param, std::string (specs[index].id),
                                    toJsonValue (specs[index], slot), toJsonValue (specs[index], value) });
        slot = value;
    }
    return result;
}

EditResult Patch::addModulation (std::string_view source, std::string_view target, const nlohmann::json& amount)
{
    const auto sources = schema::modSources();
    if (std::find (sources.begin(), sources.end(), source) == sources.end())
        return refuse ("Unknown mod source '" + std::string (source) + "'. Sources: " + text::list (sources));

    std::vector<std::string_view> modulatable;
    for (const auto& spec : schema::parameters())
        if (spec.modulatable)
            modulatable.push_back (spec.id);
    if (std::find (modulatable.begin(), modulatable.end(), target) == modulatable.end())
    {
        const auto suggestions = closeMatches (target, modulatable, 2);
        return refuse ("'" + std::string (target) + "' is not modulatable. Modulatable: " + text::list (modulatable)
                       + (suggestions.empty() ? std::string() : ". Did you mean " + suggestions[0] + "?"));
    }

    // Only the depths of an LFO are targets: nothing can move itself in a circle (ENG-23).
    const auto isLfo = [] (std::string_view id) { return id.starts_with ("lfo"); };
    if (isLfo (source) && isLfo (target))
    {
        std::vector<std::string_view> others;
        std::copy_if (sources.begin(), sources.end(), std::back_inserter (others),
                      [&] (std::string_view id) { return ! isLfo (id); });
        return refuse ("An LFO cannot move an LFO's depth. Sources that can: " + text::list (others));
    }

    auto value = text::number (amount);
    if (! value || ! std::isfinite (*value))
        return refuse ("amount must be a number in -1..1");

    EditResult result;
    if (*value < -1.0 || *value > 1.0)
    {
        result.warnings.push_back ("amount " + text::g (*value) + " clamped to -1..1");
        value = std::clamp (*value, -1.0, 1.0);
    }

    const auto id = std::string (source) + "->" + std::string (target);
    for (auto& route : current.mods)
    {
        if (route.source != source || route.target != target)
            continue;
        if (route.amount != *value)
            result.changes.push_back ({ Change::Kind::mod, id, route.amount, *value });
        route.amount = *value;
        return result;
    }

    if (static_cast<int> (current.mods.size()) >= schema::maxModRoutes)
        return refuse ("Mod matrix full (" + std::to_string (schema::maxModRoutes) + " routes). Remove one first.");

    current.mods.push_back ({ std::string (source), std::string (target), *value });
    result.changes.push_back ({ Change::Kind::mod, id, nullptr, *value });
    return result;
}

EditResult Patch::removeModulation (std::string_view source, std::string_view target)
{
    const auto it = std::find_if (current.mods.begin(), current.mods.end(),
                                  [&] (const ModRoute& r) { return r.source == source && r.target == target; });
    if (it == current.mods.end())
        return refuse ("No route " + std::string (source) + " -> " + std::string (target));

    EditResult result;
    result.changes.push_back ({ Change::Kind::mod, it->source + "->" + it->target, it->amount, nullptr });
    current.mods.erase (it);
    return result;
}

void Patch::setName (std::string name)
{
    auto origin = originOf (current);
    if (! current.meta.is_object())
        current.meta = nlohmann::json::object();
    current.meta[originKey] = std::move (origin);
    current.meta["name"] = std::move (name);
}

bool Patch::follow (std::size_t index, double value)
{
    const auto specs = schema::parameters();
    if (index >= specs.size())
        return false;

    const auto snapped = specs[index].snap (value);
    if (open)
        open->second.values[index] = snapped; // part of what the turn started from, not of the turn
    if (current.values[index] == snapped)
        return false;
    current.values[index] = snapped;
    for (auto* steps : { &undoSteps, &redoSteps })
        for (auto& step : *steps)
            step.state.values[index] = snapped;
    return true;
}

EditResult Patch::setWavetableScript (std::string_view osc, std::string script)
{
    if (osc != "osc1" && osc != "osc2")
        return refuse ("osc must be osc1 or osc2");

    const auto before = current;
    current.wavetableScripts.insert_or_assign (std::string (osc), std::move (script));
    const auto c = coerce (std::string (osc) + ".wavetable", "custom");
    current.values[*indexOf (std::string (osc) + ".wavetable")] = c.value;

    EditResult result;
    result.changes = diff (before, current);
    return result;
}

EditResult Patch::setLfoPoints (std::string_view lfo, const nlohmann::json& points)
{
    auto checked = checkLfoPoints (lfo, points);
    if (! checked.ok())
        return refuse (std::move (checked.error));

    const auto before = current;
    const auto shape = std::string (lfo) + ".shape";
    current.lfoPoints.insert_or_assign (std::string (lfo), std::move (checked.points));
    current.values[*indexOf (shape)] = coerce (shape, "drawn").value;

    EditResult result;
    result.changes = diff (before, current);
    result.warnings = std::move (checked.warnings);
    return result;
}

} // namespace synombie::patch
