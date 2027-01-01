#pragma once

#include "synombie/net/IMcpTools.h"

#include <array>
#include <string>
#include <string_view>

namespace synombie::net
{

/** MCP versions this server speaks. initialize answers with the client's version when it is one
    of these, else with the first. The MVP needs only initialize, tools/list and tools/call, with
    JSON replies and no server push (TDD "Local MCP endpoint"); those are the same in each. */
inline constexpr std::array<std::string_view, 3> mcpProtocolVersions { "2025-06-18", "2025-11-25", "2025-03-26" };

/** The header in which an app that SYNOMBIE set up says which one it is, with every request (MCP-05). The name in
    `initialize` is not enough: an app that was open before the DAW was restarted does not send that again. */
inline constexpr std::string_view mcpAppHeader = "X-Synombie-App";

/** An HTTP answer to one POSTed message: 200 with a JSON-RPC reply, or 202 and no body for a
    notification or a client's response. */
struct McpReply
{
    int status = 200;
    std::string body;
};

/** One JSON-RPC message from an MCP client to its reply (Streamable HTTP, JSON responses only).
    Plain C++: no sockets, so it is tested on its own. Never throws: a bad message gets a JSON-RPC
    error. Runs on the MCP worker; `tools` is called there. */
McpReply handleMcpMessage (std::string_view body, IMcpTools& tools, std::string_view serverVersion);

} // namespace synombie::net
