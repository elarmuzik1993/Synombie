#pragma once

#include "synombie/patch/PatchState.h"

#include <string_view>
#include <vector>

namespace synombie::engine
{

/** For whoever draws an LFO's shape (ENG-20): the same shape the voices play. Any thread. */

/** The points this LFO plays when its shape is `drawn`: the patch's, or the triangle nobody has changed yet. */
std::vector<patch::LfoPoint> drawnShape (const patch::PatchState& state, std::string_view lfo);

/** The line from one point to the next, bend and all, as places along it: two when it is straight. */
std::vector<patch::LfoPoint> lineBetween (const patch::LfoPoint& from, const patch::LfoPoint& to);

/** Quarter notes in one cycle of a synced LFO, 0 for one in Hz. */
double beatsPerCycle (const patch::PatchState& state, std::string_view lfo, double beatsPerBar);

} // namespace synombie::engine
