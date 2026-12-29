#pragma once

#include "synombie/engine/McpTools.h"

#include <functional>
#include <shared_mutex>
#include <string>

namespace synombie::engine
{

/** One instance's tools for a host that serves agents itself, with rights, Stop and undo of its own. The texts are
    those of plugin::IAgentTools, which passes them on. Shared with the host, so it may outlive the instance: after
    close() every call is refused. */
class HostTools final
{
public:
    /** `leaveOwnList` takes the instance off the list of our own MCP endpoint. */
    HostTools (PatchBinding& patchBinding, std::function<void()> leaveOwnList);

    /** The instructions and the tools with their kinds. Any thread. */
    std::string describe() const;

    /** Uses a tool and says what it changed. An edit runs in one go on the message thread; one that takes long is
        refused there. Any thread. */
    std::string call (const std::string& name, const std::string& arguments);

    /** Agents reach this instance only through the host from now on. Main thread. */
    void hostServesAgents();

    /** Ends the calls in progress with an error, waits for them, and refuses every later one. */
    void close();

private:
    const std::function<void()> leaveList;
    McpTools tools;
    std::shared_mutex working; // shared by the calls in progress, taken whole by close()
    bool closed = false;       // guarded by `working`

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HostTools)
};

} // namespace synombie::engine
