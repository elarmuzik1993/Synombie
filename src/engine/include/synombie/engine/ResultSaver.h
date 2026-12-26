#pragma once

#include "synombie/engine/History.h"
#include "synombie/storage/PresetLibrary.h"

#include <string>

namespace synombie::engine
{

struct SavedResult
{
    std::string name;
    std::string error; // one plain sentence; when set, nothing was saved
};

/** Saves a History entry to the library (LIB-03): named after its prompt, with a number when that name is
    taken, tagged from the prompt and what the ears measure, and with an info.json and a 4 s preview beside
    it. Anything like an API key in the prompt is masked (NFR-06). Renders and writes, so a second or
    more: the I/O worker. */
SavedResult saveToLibrary (const storage::PresetLibrary& library, const History::Entry& entry);

} // namespace synombie::engine
