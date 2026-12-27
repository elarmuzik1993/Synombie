#pragma once

#include "synombie/patch/PatchState.h"

#include <nlohmann/json.hpp>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace synombie::patch
{

/** What checkLfoPoints() made of a list. When `error` is set it was refused. */
struct CheckedLfoPoints
{
    std::string error;
    std::vector<LfoPoint> points;
    std::vector<std::string> warnings;

    bool ok() const noexcept { return error.empty(); }
};

/** Reads a drawn LFO shape (ENG-20), a list of [x, y] or [x, y, bend], from a tool call or a preset:
    2 to schema::maxLfoPoints of them, x from 0 to 1 and never going back. A y or bend out of range is
    clamped with a warning; anything else is refused with what to send. */
CheckedLfoPoints checkLfoPoints (std::string_view lfo, const nlohmann::json& points);

/** Levels held for equal parts of the cycle, as points: two for each. */
std::vector<LfoPoint> heldSteps (std::span<const double> levels);

/** The points as presets, diffs and tools show them: [[x, y, bend], ...]. */
nlohmann::json toJson (std::span<const LfoPoint> points);

} // namespace synombie::patch
