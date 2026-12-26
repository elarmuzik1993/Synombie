#pragma once

#include "synombie/patch/Diff.h"
#include "synombie/patch/PatchState.h"

#include <juce_core/juce_core.h>

#include <cstddef>
#include <cstdint>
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

    struct Entry
    {
        std::uint64_t id = 0;                 // from 1, never used twice
        juce::String prompt, provider, model; // the provider by its preset id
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
    };

    /** Past this many the oldest unsaved one goes (TDD "History and library storage"). */
    static constexpr std::size_t maxEntries = 200;

    /** Adds a result and returns its id; the entry's own is ignored. */
    std::uint64_t add (Entry entry);

    /** Does nothing for an entry that is gone. */
    void decide (std::uint64_t id, Decision decision);

    /** Whether the entry is on its way to the library or there, and its name. Nothing for one that is gone. */
    void setSaving (std::uint64_t id, Entry::Saving saving, const juce::String& savedAs = {});

    /** Null for an entry that is gone. Valid until the next add(). */
    const Entry* find (std::uint64_t id) const noexcept;

    const std::vector<Entry>& entries() const noexcept { return kept; }

private:
    std::vector<Entry> kept;
    std::uint64_t added = 0;
};

} // namespace synombie::engine
