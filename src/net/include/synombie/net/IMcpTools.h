#pragma once

#include "synombie/tools/Tool.h"

#include <string>
#include <vector>

namespace synombie::net
{

/** The tools the MCP server serves (docs/ARCHITECTURE.md: contracts; RDD MCP-01). `net` needs it,
    `engine` implements it. Every call comes from the MCP worker thread; an implementation that
    edits the patch marshals to the message thread itself. */
class IMcpTools
{
public:
    virtual ~IMcpTools() = default;

    /** Sent as the server's instructions on initialize (MCP-02). */
    virtual std::string instructions() const = 0;

    virtual std::vector<tools::Tool> list() const = 0;

    /** `arguments` is the call's JSON object, as text. */
    virtual tools::ToolResult call (const std::string& name, const std::string& arguments) = 0;

    /** A client has reached the server, and this is the name it goes by (MCP-05): for each session it begins and
        each request that names its app (mcpAppHeader, or the address). Not sent when it gives none. */
    virtual void clientConnected (const std::string& /*clientName*/) {}
};

} // namespace synombie::net
