#pragma once

#include "synombie/dsp/Lfo.h"

#include <array>
#include <cstddef>

namespace synombie::dsp
{

/** The mod matrix sources (RDD ENG-05), in the order of the schema's list. */
enum class ModSource
{
    env2,
    env3,
    lfo1,
    lfo2,
    lfo3,
    lfo4,
    velocity,
    modWheel
};

/** What a voice can modulate; the drive is shared, and takes the newest note's. */
enum class ModTarget
{
    osc1Position,
    osc1Level,
    osc2Position,
    osc2Level,
    cutoff,
    resonance,
    drive,
    pitch,
    fineTune,
    lfo1Depth, // the depths take every source but the LFOs (ENG-23)
    lfo2Depth,
    lfo3Depth,
    lfo4Depth
};

inline constexpr std::size_t numModSources = 8;
inline constexpr std::size_t numModTargets = 13;

/** The mod matrix a voice plays: one
    amount for every source and target pair, 0 where there is no route. Its size is fixed, so its
    cost does not depend on what the AI wrote (R07), and every amount can glide on its own (R26).

    An amount is what a source at 1 adds to the target: octaves for the cutoff, semitones for
    the pitch, cents for the fine tune, 0 to 1 units for the rest. An LFO's amount to a depth is never read. */
struct ModRoutes
{
    std::array<std::array<double, numModTargets>, numModSources> amounts {};

    [[nodiscard]] double& at (ModSource s, ModTarget t) noexcept
    {
        return amounts[static_cast<std::size_t> (s)][static_cast<std::size_t> (t)];
    }
    [[nodiscard]] double at (ModSource s, ModTarget t) const noexcept
    {
        return amounts[static_cast<std::size_t> (s)][static_cast<std::size_t> (t)];
    }
};

/** What the patch has of modulation that is not a knob, built whole off the audio thread and handed over
    in one piece (R20, R21), so an edit that changes both a route and a drawn shape lands at once. */
struct VoiceModulation
{
    ModRoutes routes {};
    LfoCurves curves {};
};

} // namespace synombie::dsp
