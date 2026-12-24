#pragma once

#include "synombie/ears/Measurements.h"

#include <string>
#include <vector>

namespace synombie::ears
{

/** How a changed sound left the style of the one it was made from (SND-03): one line for each
    difference that makes it another kind of sound, for example "much brighter (590 to 952 Hz)".
    Empty when it kept its style. The attack is left out: detuned voices beat, and that reads as
    a slow one. Compare measures of the same note. */
std::vector<std::string> drift (const Measurements& from, const Measurements& to);

} // namespace synombie::ears
