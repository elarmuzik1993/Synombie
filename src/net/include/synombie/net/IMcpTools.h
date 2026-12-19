#pragma once

#include <string>
#include <vector>

namespace synombie::net
{

/** One tool as MCP lists it: its JSON Schema is JSON text, sent as it is. */
struct McpTool
{
    std::string name;
    std::string description;
    std::string inputSchema; // a JSON object
};

/** What a tool call returns: text for the agent, and whether it is an error the agent should read
    and correct (MCP's isError), not a protocol failure. */
struct McpToolResult
{
    bool isError = false;
    std::string text;
};

/** The tools the MCP server serves (docs/ARCHITECTURE.md: contracts; RDD MCP-01). `net` needs it,
    `engine` implements it. Every call comes from the MCP worker thread; an implementation that
    edits the patch marshals to the message thread itself. */
class IMcpTools
{
public:
    virtual ~IMcpTools() = default;

    /** Sent as the server's instructions on initialize (MCP-02). */
    virtual std::string instructions() const = 0;

    virtual std::vector<McpTool> list() const = 0;

    /** `arguments` is the call's JSON object, as text. */
    virtual McpToolResult call (const std::string& name, const std::string& arguments) = 0;
};

} // namespace synombie::net
