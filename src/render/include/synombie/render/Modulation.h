#pragma once

#include "synombie/dsp/ModRoutes.h"
#include "synombie/patch/PatchState.h"
#include "synombie/schema/ParamSpec.h"

#include <cstddef>
#include <vector>

namespace synombie::render
{

/** One mod route as the engine applies it: indices instead of names, built off the audio
    thread from a patch and handed over whole (AUDIO-THREAD.md). */
struct Route
{
    std::size_t source = 0; // into schema::modSources()
    std::size_t target = 0; // into schema::parameters() and PatchState::values
    double amount = 0.0;    // -1..1, in the target's normalised units

    bool operator== (const Route&) const = default;
};

/** The patch's routes, in its order, with names resolved. A route whose source or target the
    schema does not know (the patch model never stores one) is left out. */
std::vector<Route> resolveRoutes (const patch::PatchState& state);

/** The patch's routes as the voices play them, amounts in each target's own units (octaves for
    the cutoff). */
dsp::ModRoutes voiceRoutes (const patch::PatchState& state);

/** The routes and the drawn LFO shapes (ENG-20), an undrawn one a triangle: what the voices are given
    beside the knobs. */
dsp::VoiceModulation voiceModulation (const patch::PatchState& state);

/** A modulated value, as the prototype's norm_array(): the base value's knob position plus the
    summed route offsets, clamped to 0..1, back to a value. So an amount of 0.25 on a log
    cutoff moves it a quarter of the knob's travel. */
double modulatedValue (const schema::ParamSpec& spec, double base, double offset) noexcept;

} // namespace synombie::render
