#pragma once

#include "synombie/schema/ParamSpec.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace synombie::patch
{

/** One mod matrix route: a source from schema::modSources() to a modulatable parameter, amount
    -1..1 in normalised target units. */
struct ModRoute
{
    std::string source;
    std::string target;
    double amount = 0.0;

    // Exact on purpose (equal means unchanged); spelled out so -Wfloat-equal, which JUCE's
    // recommended flags turn on where this header is included, stays quiet.
    bool operator== (const ModRoute& other) const
    {
        return source == other.source && target == other.target && std::equal_to<double>() (amount, other.amount);
    }
};

/** One point of a drawn LFO shape (ENG-20): x from 0 to 1 over the cycle, y -1 to 1, and how the line
    to the next point bends, -1 to 1 with 0 straight. */
struct LfoPoint
{
    double x = 0.0;
    double y = 0.0;
    double bend = 0.0;

    bool operator== (const LfoPoint& other) const // spelled out as ModRoute's is
    {
        constexpr std::equal_to<double> same;
        return same (x, other.x) && same (y, other.y) && same (bend, other.bend);
    }
};

/** Everything that makes a sound (TDD "Patch"): a value type, copied whole for undo and for
    hand-over. Message thread. */
struct PatchState
{
    /** The schema's defaults, no routes, scripts or drawn shapes, meta {"name": "Init", "tags": []}. */
    PatchState();

    /** One value per parameter, in schema::parameters() order, in ParamSpec's representation:
        an int a whole number, a bool 0 or 1, an enum its option index. */
    std::vector<double> values;
    std::vector<ModRoute> mods;
    std::map<std::string, std::string, std::less<>> wavetableScripts;    // "osc1" -> script
    std::map<std::string, std::vector<LfoPoint>, std::less<>> lfoPoints; // "lfo1" -> its drawn shape, checked
    nlohmann::json meta;

    /** The value of this parameter, NaN for an unknown id. */
    double value (std::string_view id) const noexcept;

    bool operator== (const PatchState&) const = default;
};

/** What every new patch is called: no name of a sound's own. */
inline constexpr const char* unnamed = "Init";

/** The sound's name; empty when it has none, as every new patch ("Init"), or when meta holds no string. */
std::string nameOf (const PatchState& state);

/** The key in meta for what a sound an AI named was called before; only Patch::setName() writes it. */
inline constexpr const char* originKey = "grew_from";

/** The preset a sound grew from: its name, or what it was called before an AI named it. Empty for none. */
std::string originOf (const PatchState& state);

/** Where a parameter sits in schema::parameters() and PatchState::values. */
std::optional<std::size_t> indexOf (std::string_view id) noexcept;

/** A value as presets, diffs and tools show it: a float a number, an int a whole number, a bool
    true or false, an enum its option name. */
nlohmann::json toJsonValue (const schema::ParamSpec& spec, double value);

} // namespace synombie::patch
