#pragma once

#include "synombie/schema/ParamSpec.h"

#include <optional>
#include <string>
#include <string_view>

namespace synombie::schema
{

/** A value as people read it, for the knob page, hosts and diffs: 3 significant digits and the
    unit (`8.00 kHz`, `375 ms`, `1.20 s`), dB at one decimal (`-6.0 dB`), ints as whole numbers,
    bools as on and off, enums as optionName() has them, the lowest value of an offAtMinimum row as off. Any thread. */
std::string formatValue (const ParamSpec& spec, double value);

/** Typed text back to a value, snapped to the range: a number with or without its unit, a `k`
    for thousands (`2.1k`), `kHz` for Hz and `s` for ms parameters; on, off, true, false for
    bools; an option's name or id for enums. Nothing when the text is no value of this parameter. */
std::optional<double> parseValue (const ParamSpec& spec, std::string_view text);

} // namespace synombie::schema
