#include "synombie/storage/TurnLog.h"

#include "synombie/storage/PresetLibrary.h"

#include <utility>

namespace synombie::storage
{

TurnLog::TurnLog (juce::File logFolder, std::shared_ptr<IoWorker> ioWorker)
    : folder (std::move (logFolder)),
      worker (std::move (ioWorker))
{
}

juce::File TurnLog::defaultFolder()
{
    return PresetLibrary::defaultFolder().getChildFile ("Logs");
}

void TurnLog::append (const agent::TurnRecord& record)
{
    write ("turns-", agent::toJsonLine (record));
}

void TurnLog::noteTaste (const agent::TasteSignal& signal)
{
    write ("taste-", agent::toJsonLine (signal));
}

void TurnLog::write (const juce::String& kind, std::string text)
{
    const auto name = kind + juce::Time::getCurrentTime().formatted ("%Y-%m-%d") + ".jsonl";
    worker->post (
        [file = folder.getChildFile (name), line = std::move (text) + "\n"]
        {
            // Another process, a second DAW or the Standalone, may write the same files.
            juce::InterProcessLock oneAtATime ("SYNOMBIE turn log");
            const juce::InterProcessLock::ScopedLockType lock (oneAtATime);
            if (file.getParentDirectory().createDirectory().wasOk())
                file.appendData (line.data(), line.size());
        });
}

} // namespace synombie::storage
