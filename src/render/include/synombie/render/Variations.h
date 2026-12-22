#pragma once

#include "synombie/patch/PatchState.h"

#include <cstdint>
#include <vector>

namespace synombie::render
{

struct VariationOptions
{
    int count = 4;
    std::uint32_t seed = 0;
    double strength = 0.5; // above 0, up to 1: how much of each knob's ParamSpec::nudge is used
};

/** Versions of a patch, each with three to five of its knobs and route amounts nudged (SND-03).

    Only what is heard moves: not a switched-off oscillator's knobs, nor an LFO without a route.
    What the sound is stays as it is: tuning, tables, shapes, switches, which routes there are, and
    a knob at its minimum (no drive, no echo, no sustain). Rates and echo times move by simple
    ratios, so they stay in time.

    The same patch and options give the same versions, all different from the patch and from each
    other. Fewer than `count` come back when there is too little to move, none when no oscillator
    is on. Any thread but the audio thread; allocates. */
std::vector<patch::PatchState> makeVariations (const patch::PatchState& state, const VariationOptions& options);

} // namespace synombie::render
