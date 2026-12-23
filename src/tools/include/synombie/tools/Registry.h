#pragma once

#include "synombie/tools/Tool.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace synombie::tools
{

/** Who is asking. Both get the same tools; MCP adds undo, which the chat's diff card does (MCP-07). */
enum class Client
{
    chat,
    mcp
};

/** How much JSON Schema the model's provider takes (PRV-04). */
enum class SchemaLevel
{
    full,
    basic // no unions: see basicSchema()
};

/** The tools a client is offered, in a fixed order. Any thread. */
std::vector<Tool> toolsFor (Client client, SchemaLevel level = SchemaLevel::full);

/** The tool with this name, whoever it is for, or nullptr. Any thread. */
const Tool* findTool (std::string_view name);

/** What every model is told first: the chat's system prompt and the MCP server's instructions are
    this same text (MCP-02). At most 4096 characters, where Claude Code cuts. Any thread. */
std::string instructions();

} // namespace synombie::tools
