#pragma once

#include "synombie/engine/ICommandRunner.h"

namespace synombie::engine
{

/** Runs the user's own programs, without a shell or a window. On macOS and Linux it starts them itself: JUCE's
    ChildProcess would wait for whatever the program leaves running. On macOS the program also gets none of the
    host's open files or sockets, the MCP port among them. */
class SystemCommandRunner final : public ICommandRunner
{
public:
    std::string find (const std::vector<std::string>& programs) override;
    Result run (const Command& command, int timeoutMs, const std::atomic<bool>& stop) override;
};

} // namespace synombie::engine
