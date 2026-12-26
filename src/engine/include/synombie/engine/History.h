#pragma once

#include "synombie/patch/Diff.h"
#include "synombie/patch/PatchState.h"

#include <juce_core/juce_core.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace synombie::engine
{

/** Every sound the chat made in this instance, oldest first (RDD LIB-01), so that any of them can be
    loaded again (LIB-02, ChatWorker::loadResult()). In memory only: it goes with the instance. Message
    thread. */
class History
{
public:
    /** What the user did with a result. */
    enum class Decision
    {
        waiting, // or never decided: a project was loaded over it
        accepted,
        rejected,
        undone // accepted, then taken back
    };

    /** The user's thumb, up or down. */
    enum class Rating
    {
        none,
        up,
        down
    };

    struct Entry
    {
        std::uint64_t id = 0;                 // from 1, never used twice
        juce::String prompt, provider, model; // the provider by its preset id
        std::string turnId;                   // the turn log's
        juce::Time made;
        patch::PatchState patch;            // the whole sound, as the turn left it
        std::vector<patch::Change> changes; // what the turn changed
        Decision decision = Decision::waiting;

        enum class Saving
        {
            no,
            now,
            done
        };
        Saving saving = Saving::no; // to the library (LIB-03)
        juce::String savedAs;       // the preset's name, once done
        juce::File savedIn;         // its folder

        // Taste (SND-04).
        Rating rating = Rating::none;
        juce::String note;                        // why; only with a rating
        juce::Time judged;                        // when they last did or said something about it
        std::optional<bool> liked;                // by what the user did last; nothing when they did not say
        std::optional<patch::PatchState> tweaked; // the sound as they left it, if they changed it by hand
        std::vector<patch::Change> tweaks;        // from the model's sound to theirs

        /** Whether they like it: the rating, or without one what they did. */
        std::optional<bool> isLiked() const
        {
            return rating == Rating::none ? liked : std::optional (rating == Rating::up);
        }
    };

    /** Past this many the oldest unsaved one goes (TDD "History and library storage"). */
    static constexpr std::size_t maxEntries = 200;

    /** Adds a result and returns its id; the entry's own is ignored. */
    std::uint64_t add (Entry entry);

    /** Null for an entry that is gone. Valid until the next add(). */
    Entry* find (std::uint64_t id) noexcept;
    const Entry* find (std::uint64_t id) const noexcept;

    const std::vector<Entry>& entries() const noexcept { return kept; }

private:
    std::vector<Entry> kept;
    std::uint64_t added = 0;
};

} // namespace synombie::engine
