#pragma once

#include "synombie/engine/History.h"
#include "synombie/render/Tempo.h"
#include "synombie/storage/PresetLibrary.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace synombie::engine
{

struct SavedResult
{
    std::string name;
    juce::File folder;
    std::string error;    // one plain sentence; when set, nothing was saved
    std::string freeName; // when the name was taken: one that is not
};

/** What the user calls a sound they save (LIB-09). */
struct PresetLabel
{
    juce::String name;
    juce::StringArray tags;
};

/** Whether a preset can be called this: 1 to 64 characters, none of them a line break or another control one. */
bool isPresetName (const juce::String& trimmed);

/** The tags in a line the user typed, separated by commas; empty and double ones are dropped. */
juce::StringArray tagsIn (const juce::String& typed);

/** What the user made of a result (SND-04), as the `taste` field of a saved preset's info.json: liked (true,
    false or null), at (when that was last touched), decision, rating (up, down or null), note and tweaks. */
nlohmann::json tasteOf (const History::Entry& entry);

/** When a result was made, as the `created` field of its preset's info.json, which tells it from another. */
std::string createdOf (const History::Entry& entry);

/** Saves a History entry to the library (LIB-03): named after its prompt, with a number when that name is
    taken, tagged from the prompt and what the ears measure, and with an info.json and a 4 s preview beside
    it. With the user's own tweaks when it has some, as they heard it. Anything like an API key in the prompt is masked
   (NFR-06). Renders and writes, so a second or more: the I/O worker.

    With a label it gets that name and those tags, or is refused: a name that is taken is not changed for the user.
    An entry without a prompt is a sound the chat did not make (LIB-09): its info.json has no prompt, model or
    taste. */
SavedResult saveToLibrary (const storage::PresetLibrary& library, const History::Entry& entry,
                           const render::Tempo& tempo = {}, const std::optional<PresetLabel>& label = {});

} // namespace synombie::engine
