#pragma once

#include "synombie/agent/Taste.h"
#include "synombie/storage/PresetLibrary.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace synombie::storage
{

/** What is remembered of the user's taste (RDD SND-05): the presets they like, from the library, and the
    sounds they dislike, from the taste and turn logs. Nothing is kept here: the files are the memory, so what
    is deleted by hand is forgotten.

    Every call reads or writes the disk: any thread but the audio and message threads. */
class TasteMemory
{
public:
    TasteMemory (juce::File libraryFolder, juce::File logFolder);

    /** Newest first; only what was judged since forget(). */
    std::vector<agent::RememberedSound> sounds() const;

    /** Leaves out everything judged until now. Deletes no preset and no log. False when that could not be
        written down. */
    bool forget() const;

private:
    juce::Time forgottenUntil() const;

    const PresetLibrary library;
    const juce::File logs;
};

} // namespace synombie::storage
