#pragma once

#include "synombie/ears/Measurements.h"
#include "synombie/patch/PatchState.h"
#include "synombie/render/NoteRender.h"

#include <string>

namespace synombie::engine
{

/** Plays one note of a patch offline and measures it (RDD EAR-01). Works on its own copy of the engine and shares
   nothing with the live one (EAR-04, AUDIO-THREAD.md R60). The note's tail is set here from the patch's release and
   reverb. Takes up to a second: any thread but the audio and message threads. */
ears::Measurements measureNote (const patch::PatchState& state, render::Note note);

/** Measurements as JSON, rounded for reading: what render_and_analyze answers. */
std::string toJson (const ears::Measurements& m);

/** Both in one. */
std::string renderAndAnalyze (const patch::PatchState& state, const render::Note& note);

} // namespace synombie::engine
