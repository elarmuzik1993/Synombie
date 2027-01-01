#pragma once

#include "synombie/storage/ITrash.h"

#include <juce_core/juce_core.h>

#include <utility>

namespace synombie::test
{

/** An ITrash that moves folders into another one, or answers what a test tells it to. */
class FakeTrash final : public storage::ITrash
{
public:
    explicit FakeTrash (juce::File binFolder)
        : bin (std::move (binFolder))
    {
    }

    Moved move (const juce::File& folder) override
    {
        asked.add (folder);
        if (answer != Moved::yes)
            return answer;
        bin.createDirectory();
        return folder.moveFileTo (bin.getChildFile (folder.getFileName())) ? Moved::yes : Moved::failed;
    }

    // Read and changed between calls only.
    Moved answer = Moved::yes;
    juce::Array<juce::File> asked;
    const juce::File bin;
};

} // namespace synombie::test
