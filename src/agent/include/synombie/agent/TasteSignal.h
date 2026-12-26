#pragma once

#include <optional>
#include <string>

namespace synombie::agent
{

/** One thing the user did with a turn's sound, which says what they think of it (RDD SND-04). A turn can
    have several; what the turn was is in the turn log, under the same id. */
struct TasteSignal
{
    enum class Kind
    {
        kept,     // Accept pressed; not when the next message accepted it for them
        rejected, // likewise, not when switching the chat off took it back
        undone,
        tweaked,  // detail: the knobs and routes they changed by hand, from the model's value to theirs
        saved,    // detail: the preset's name
        reloaded, // loaded again from History
        liked,    // rated; detail: their note, may be empty
        disliked,
        unrated // the rating taken back
    };

    std::string turnId;
    std::string time; // ISO 8601, local time with its offset
    Kind kind = Kind::kept;
    std::string detail;
    std::optional<bool> liked; // whether they like the sound, all signals so far taken together
};

/** The signal as one line of JSON, without the line's end. Whatever looks like a key is masked (NFR-06). */
std::string toJsonLine (const TasteSignal& signal);

} // namespace synombie::agent
