#pragma once

#include <string>

namespace synombie::engine
{

/** How to turn a described sound into a patch: steps, what common words mean on the knobs,
    creative techniques for one move beyond the request (SND-02) and starting recipes, as the JSON
    the get_sound_guide tool answers with. A tool and not part of the
    server instructions, which Claude Code cuts at 4096 characters. Any thread. */
std::string soundGuide();

} // namespace synombie::engine
