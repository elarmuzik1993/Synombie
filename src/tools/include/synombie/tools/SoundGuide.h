#pragma once

#include "synombie/tools/Tool.h"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace synombie::tools
{

/** How to turn a described sound into a patch: steps, what common words mean on the knobs and
    the measurements they aim for (SND-01), creative techniques for one move beyond the request
    (SND-02) and starting recipes, each listing the words it meets, as JSON. The whole of it. A tool
    and not part of the server instructions, which Claude Code cuts at 4096 characters. Any thread. */
std::string soundGuide();

/** What the get_sound_guide tool answers. With `sound`, a description, only the recipes whose kind
    it names and the techniques that suit them, the rest by name under `more`; with `names`, only
    those entries. A description that names no kind of sound gets the whole guide. Any thread. */
ToolResult getSoundGuide (const nlohmann::json& args);

/** Up to 8 tags for a saved sound (LIB-03): the kinds of sound its prompt names, as the recipes list them,
    then the guide's words whose targets its `measurements` meet, as render_and_analyze gives them.
    Any thread. */
std::vector<std::string> tagsFor (const std::string& prompt, const nlohmann::json& measurements);

} // namespace synombie::tools
