#pragma once

#include "synombie/agent/ITurnLog.h"
#include "synombie/storage/IoWorker.h"

#include <juce_core/juce_core.h>

#include <memory>

namespace synombie::storage
{

/** The turn log (EVL-01): one JSON line per turn in turns-YYYY-MM-DD.jsonl, by the local day it was
    written. The user's own file, on their disk only. */
class TurnLog final : public agent::ITurnLog
{
public:
    /** Creates nothing: the folder is made by the first turn. */
    TurnLog (juce::File logFolder, std::shared_ptr<IoWorker> ioWorker);

    /** Logs, inside PresetLibrary::defaultFolder(). */
    static juce::File defaultFolder();

    /** Any thread but the audio thread; the I/O worker writes the line. */
    void append (const agent::TurnRecord& record) override;

private:
    const juce::File folder;
    const std::shared_ptr<IoWorker> worker;
};

} // namespace synombie::storage
