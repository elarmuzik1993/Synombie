#pragma once

#include <nlohmann/json.hpp>

#include <string>

namespace synombie::tools
{

/** One tool as a model is told of it. */
struct Tool
{
    std::string name;
    std::string description;
    nlohmann::json inputSchema; // a JSON Schema object
};

/** What a call returns: text for the model, and whether it is an error it should read and correct
    (is_error in the chat, MCP's isError), not a failure of the connection. */
struct ToolResult
{
    bool isError = false;
    std::string text;
};

} // namespace synombie::tools
