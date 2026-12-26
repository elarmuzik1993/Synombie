#pragma once

#include "synombie/agent/ITurnLog.h"
#include "synombie/storage/IoWorker.h"

#include <juce_core/juce_core.h>

#include <memory>
#include <string>

namespace synombie::storage
{

/** The turn log (EVL-01): one JSON line per turn in turns-YYYY-MM-DD.jsonl, by the local day it was
    written, and beside it taste-YYYY-MM-DD.jsonl, one line per taste signal (SND-04). The user's own file, on their
   disk only. */
class TurnLog final : public agent::ITurnLog
{
public:
    /** Creates nothing: the folder is made by the first turn. */
    TurnLog (juce::File logFolder, std::shared_ptr<IoWorker> ioWorker);

    /** Logs, inside PresetLibrary::defaultFolder(). */
    static juce::File defaultFolder();

    /** Any thread but the audio thread; the I/O worker writes the line. */
    void append (const agent::TurnRecord& record) override;
    void noteTaste (const agent::TasteSignal& signal) override;

private:
    void write (const juce::String& kind, std::string text);

    const juce::File folder;
    const std::shared_ptr<IoWorker> worker;
};

} // namespace synombie::storage
