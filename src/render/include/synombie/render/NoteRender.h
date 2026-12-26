#pragma once

#include "synombie/patch/PatchState.h"
#include "synombie/render/Tempo.h"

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
    double bend = 0.0;         // the pitch wheel all through, -1 to 1 (ENG-10)
    double pedalSeconds = 0.0; // the sustain pedal is down until then (ENG-11); the tail follows
    Tempo tempo {};            // the song's, for synced LFOs (ENG-17)
};

/** A rendered note: two channels of equal length. */
struct StereoBuffer
{
    std::vector<float> left, right;
};

/** Renders one note of a patch offline, through the same voice pool and mapping the processor
    plays, in blocks of 128 samples (R37): what the ears and History previews hear (TDD "Ears").
    Today that is the oscillators and amp envelope through the master volume; each engine block
    joins it as it lands in M1. Not through the plugin's output limiter (ENG-16), so the ears see a
    patch that is too loud. Any thread but the audio thread; allocates its buffer. */
StereoBuffer renderNote (const patch::PatchState& state, const Note& note = {});

} // namespace synombie::render
