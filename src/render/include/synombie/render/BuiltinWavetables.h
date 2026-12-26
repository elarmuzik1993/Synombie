#pragma once

#include "synombie/dsp/Wavetable.h"

#include <memory>
#include <string_view>
#include <vector>

namespace synombie::render
{

/** Frames in a built-in table, as the prototype's builtin(). */
inline constexpr int builtinFrameCount = 64;

/** The samples of a built-in table (the osc*.wavetable options): builtinFrameCount frames of
    dsp::Wavetable::frameSize samples, made by the prototype's formulas, each frame DC-removed and
    peak-normalised as wavescript.render() does. `custom` and unknown names give `sine`: a custom
    table comes from its script (WT-01, M4). Allocates; off the audio thread. */
std::vector<float> builtinFrames (std::string_view name);

/** Whether a built-in table sounds different across its position: `sine`, `saw` and `square` are
    one shape throughout, as is `custom` until it has a script. */
bool builtinMorphs (std::string_view name) noexcept;

/** The built-in table with its band-limited copies, ready to hand over (R20). One that does not morph
    keeps a single frame. */
std::unique_ptr<const dsp::Wavetable> builtinWavetable (std::string_view name);

} // namespace synombie::render
