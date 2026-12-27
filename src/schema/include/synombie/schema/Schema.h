#pragma once

#include "synombie/schema/ParamSpec.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace synombie::schema
{

/** Ids that C++ code names directly. Every other id is read from the table: the knob page, host
    parameters, presets and the LLM schema are generated from it (SCH-01), so nothing else
    lists ids. Ids are saved state and host automation: never rename one. */
namespace ids
{
inline constexpr std::string_view masterVolumeDb = "master.volume_db";
} // namespace ids

/** The parameter table, a port of reference/synthproto/schema.py: the single source of truth
    for engine, UI, presets, tools and the LLM (SCH-01). Immutable; any thread.

    Groups in table order: osc1, osc2, filter, env1 to env3, lfo1 to lfo4, fx, voice, master. */
std::span<const ParamSpec> parameters() noexcept;

/** The parameter with this id, or nullptr. */
const ParamSpec* find (std::string_view id) noexcept;

/** Mod matrix sources (TDD "Parameter schema"). */
std::span<const std::string_view> modSources() noexcept;

/** Most mod routes a patch may hold. */
inline constexpr int maxModRoutes = 32;

/** Points in one drawn LFO shape (ENG-20): 16 held steps are two each. */
inline constexpr std::size_t maxLfoPoints = 32;

/** One line per parameter, or for groups that are alike one for all ("osc1/osc2.level"), plus the mod sources: the form
   that goes into the LLM's system prompt and the MCP server instructions. Identical to the prototype's
   compact_schema(). */
std::string compactSchema();

} // namespace synombie::schema
