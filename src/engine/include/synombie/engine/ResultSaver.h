#pragma once

#include "synombie/engine/History.h"
#include "synombie/render/Tempo.h"
#include "synombie/storage/PresetLibrary.h"

#include <nlohmann/json.hpp>

#include <string>

namespace synombie::engine
{

struct SavedResult
{
    std::string name;
    juce::File folder;
    std::string error; // one plain sentence; when set, nothing was saved
};

/** What the user made of a result (SND-04), as the `taste` field of a saved preset's info.json: liked (true,
    false or null), at (when that was last touched), decision, rating (up, down or null), note and tweaks. */
nlohmann::json tasteOf (const History::Entry& entry);

/** Saves a History entry to the library (LIB-03): named after its prompt, with a number when that name is
    taken, tagged from the prompt and what the ears measure, and with an info.json and a 4 s preview beside
    it. With the user's own tweaks when it has some, as they heard it. Anything like an API key in the prompt is masked
   (NFR-06). Renders and writes, so a second or more: the I/O worker. */
SavedResult saveToLibrary (const storage::PresetLibrary& library, const History::Entry& entry,
                           const render::Tempo& tempo = {});

} // namespace synombie::engine
