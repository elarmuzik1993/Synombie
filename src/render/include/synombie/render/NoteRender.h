#pragma once

#include "synombie/patch/PatchState.h"

#include <vector>

namespace synombie::render
{

/** One test note, with the prototype's render() defaults. */
struct Note
{
    int midiNote = 48;
    float velocity = 0.8f;
    double holdSeconds = 1.0;
    double tailSeconds = 0.6;
    double sampleRate = 44100.0;
};

/** A rendered note: two channels of equal length. */
struct StereoBuffer
{
    std::vector<float> left, right;
};

/** Renders one note of a patch offline, through the same `dsp` blocks the processor plays, in
    blocks of 32 samples as the prototype modulates: what the ears and History previews hear
    (TDD "Ears"). Today that is the M0 sound, sine voices through the master volume; each
    engine block joins it as it lands in M1. Any thread; allocates its buffer. */
StereoBuffer renderNote (const patch::PatchState& state, const Note& note = {});

} // namespace synombie::render
