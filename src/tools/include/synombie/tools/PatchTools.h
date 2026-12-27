#pragma once

#include "synombie/patch/Patch.h"
#include "synombie/tools/Tool.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <span>

namespace synombie::tools
{

/** The tools that need nothing but the patch model, a port of the prototype's handlers. `args` comes
    from parseArguments(). A refused call changes nothing. None opens or closes a transaction: over
    MCP each call is one undo step, in the chat the whole turn is (PAT-03), so the caller decides.
    Message thread, as the patch model is. */

/** What differs from the defaults: values, routes, wavetable scripts and drawn LFO shapes. */
ToolResult getPatch (const patch::PatchState& state);

ToolResult setParams (patch::Patch& patch, const nlohmann::json& args);
ToolResult addModulation (patch::Patch& patch, const nlohmann::json& args);
ToolResult removeModulation (patch::Patch& patch, const nlohmann::json& args);

/** Draws an LFO's shape (ENG-20) from `points`, or from `steps`: levels held for equal parts of the cycle. */
ToolResult drawLfo (patch::Patch& patch, const nlohmann::json& args);

/** Turns the patch into version `choice` of `base`, 1 being the first, or with 0 back into `base`
    (SND-03). It sets everything any version moved, so a second choice replaces the first; what the
    user has changed besides is kept, and reported. `choice` is at most versions.size(). */
ToolResult applyVariation (patch::Patch& patch, const patch::PatchState& base,
                           std::span<const patch::PatchState> versions, std::size_t choice);

} // namespace synombie::tools
