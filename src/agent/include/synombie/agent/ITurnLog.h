#pragma once

#include "synombie/agent/TasteSignal.h"
#include "synombie/agent/TurnRecord.h"

namespace synombie::agent
{

/** Where finished turns, and what the user made of them (SND-04), are logged (EVL-01). `storage` implements it
   (storage::TurnLog); tests use a fake. Both are called on the message thread and return at once: a log that cannot be
   written never disturbs the chat. */
class ITurnLog
{
public:
    virtual ~ITurnLog() = default;

    virtual void append (const TurnRecord& record) = 0;
    virtual void noteTaste (const TasteSignal& signal) = 0;
};

} // namespace synombie::agent
