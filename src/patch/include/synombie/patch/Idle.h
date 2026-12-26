#pragma once

#include "synombie/patch/PatchState.h"
#include "synombie/schema/ParamSpec.h"

namespace synombie::patch
{

/** Whether turning this parameter alone changes nothing one can hear, as the rest of the patch is:
    those of an oscillator or filter that is off, of an envelope or LFO with no route, detune and
    spread with one voice, the position in a table of one shape, an effect whose mix is 0. The switch or mix that would
   wake them is never idle. The knob page dims these. Any thread. */
bool isIdle (const PatchState& state, const schema::ParamSpec& spec);

} // namespace synombie::patch
