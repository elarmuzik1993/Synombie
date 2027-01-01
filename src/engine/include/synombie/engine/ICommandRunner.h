#pragma once

#include "synombie/engine/AgentCommands.h"

#include <atomic>
#include <string>
#include <vector>

namespace synombie::engine
{

/** Finds and runs another program (docs/ARCHITECTURE.md: contracts). AgentApps needs it; SystemCommandRunner
    implements it, and tests use a fake, so that none touches the user's own apps. AgentApps' two workers call it at the
    same time. */
class ICommandRunner
{
public:
    struct Result
    {
        bool started = false;
        bool timedOut = false;
        int exitCode = -1;
        std::string output; // both streams; may hold anything, so it is never shown or logged
    };

    virtual ~ICommandRunner() = default;

    /** The first of these (AgentCommands.h: programsFor) that is there, as a full path; empty when none is. */
    virtual std::string find (const std::vector<std::string>& programs) = 0;

    /** Waits until it ends, the time is up or `stop` is set; it is ended in the last two cases. */
    virtual Result run (const Command& command, int timeoutMs, const std::atomic<bool>& stop) = 0;
};

} // namespace synombie::engine
