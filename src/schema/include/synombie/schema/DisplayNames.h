#pragma once

#include "synombie/schema/ParamSpec.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace synombie::schema
{

/** What people read in place of the ids: the knob page, the mod routes, the diff card and hosts. The AI,
    presets and saved state keep the ids. What has no name of its own gets one made from its id, so a
    new row needs nothing here (SCH-06). Any thread. */

/** "Osc 1", "Filter", "Amp env", "LFO 2". */
std::string groupName (std::string_view group);

/** A parameter inside its group: "Position", "Cutoff". */
std::string displayName (const ParamSpec& spec);

/** The box a parameter is in: its group, but each effect has its own: "osc1", "fx.delay". */
std::string sectionOf (const ParamSpec& spec);

/** What a box is called: "Osc 1", "Delay". */
std::string sectionName (const ParamSpec& spec);

/** A parameter inside its box: "Position", and "Mix" in the box "Delay". */
std::string shortName (const ParamSpec& spec);

/** A parameter anywhere, unique: "Osc 1 Position", "Filter Cutoff". The effects name themselves: "Delay mix". */
std::string fullName (const ParamSpec& spec);

/** An option of an enum: "Low-pass 24 dB", "1/8 dotted". */
std::string optionName (const ParamSpec& spec, std::size_t option);

/** A mod source: "LFO 1", "Mod env 1", "Mod wheel". */
std::string sourceName (std::string_view source);

/** "LFO 1 → Filter Cutoff" (UTF-8). A target that is no parameter shows as it is. */
std::string routeName (std::string_view source, std::string_view target);

/** The description, with the ids and options it mentions as people see them: for tooltips. */
std::string displayDescription (const ParamSpec& spec);

} // namespace synombie::schema
