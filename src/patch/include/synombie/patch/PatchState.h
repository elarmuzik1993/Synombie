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

    bool operator== (const ModRoute&) const = default;
};

/** Everything that makes a sound (TDD "Patch"): a value type, copied whole for undo and for
    hand-over. Message thread. */
struct PatchState
{
    /** The schema's defaults, no routes, no scripts, meta {"name": "Init", "tags": []}. */
    PatchState();

    /** One value per parameter, in schema::parameters() order, in ParamSpec's representation:
        an int a whole number, a bool 0 or 1, an enum its option index. */
    std::vector<double> values;
    std::vector<ModRoute> mods;
    std::map<std::string, std::string, std::less<>> wavetableScripts; // "osc1" -> script
    nlohmann::json meta;

    /** The value of this parameter, NaN for an unknown id. */
    double value (std::string_view id) const noexcept;

    bool operator== (const PatchState&) const = default;
};

/** Where a parameter sits in schema::parameters() and PatchState::values. */
std::optional<std::size_t> indexOf (std::string_view id) noexcept;

/** A value as presets, diffs and tools show it: a float a number, an int a whole number, a bool
    true or false, an enum its option name. */
nlohmann::json toJsonValue (const schema::ParamSpec& spec, double value);

} // namespace synombie::patch
