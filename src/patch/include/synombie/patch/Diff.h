#pragma once

#include "synombie/patch/PatchState.h"

#include <nlohmann/json.hpp>

#include <span>
#include <string>
#include <vector>

namespace synombie::patch
{

/** One difference between two patches: what a turn changed (PAT-04), what an edit did. */
struct Change
{
    enum class Kind
    {
        param,    // id is the parameter id; from and to as toJsonValue() shows them
        mod,      // id is "source->target"; from and to are amounts, null where there is no route
        lfo,      // a drawn shape: id is the LFO; from and to as toJson() shows the points, null where there are none
        wavetable // id is the oscillator; from and to are scripts, null where there is none
    };

    Kind kind = Kind::param;
    std::string id;
    nlohmann::json from;
    nlohmann::json to;

    bool operator== (const Change&) const = default;
};

/** What changed from `before` to `after`: parameters in schema order, then routes by source and
    target, then drawn shapes by LFO, then scripts by oscillator. Empty when the two are equal. */
std::vector<Change> diff (const PatchState& before, const PatchState& after);

/** The line the chat panel shows for a turn (PAT-04): "filter.cutoff_hz 8000 → 2100 Hz;
    lfo1->filter.cutoff_hz none → 0.3; osc1 wavetable script set". */
std::string describeDiff (std::span<const Change> changes);

} // namespace synombie::patch
