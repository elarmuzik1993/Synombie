#pragma once

#include "synombie/agent/TurnRecord.h"

namespace synombie::agent
{

/** Where finished turns are logged (EVL-01). `storage` implements it (storage::TurnLog); tests use a
    fake. append() is called on the message thread and returns at once: a log that cannot be written
    never disturbs the chat. */
class ITurnLog
{
public:
    virtual ~ITurnLog() = default;

    virtual void append (const TurnRecord& record) = 0;
};

} // namespace synombie::agent
