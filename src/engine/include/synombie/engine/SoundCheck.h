#pragma once

#include "synombie/patch/PatchState.h"
#include "synombie/render/NoteRender.h"

#include <string>

namespace synombie::engine
{

/** Plays one note of a patch offline and measures it: what render_and_analyze answers, as JSON
    (RDD EAR-01). Works on its own copy of the engine and shares nothing with the live one
    (EAR-04, AUDIO-THREAD.md R60). The note's tail is set here from the patch's release and reverb. Takes
    up to a second: any thread but the audio and message threads. */
std::string renderAndAnalyze (const patch::PatchState& state, render::Note note);

} // namespace synombie::engine
