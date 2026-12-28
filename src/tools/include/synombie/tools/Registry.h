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

/** The name of the tool that lists the open instances, and of the argument that says which one a call is for. */
inline constexpr const char* listInstances = "list_instances";
inline constexpr const char* instanceArgument = "instance";

/** Whether a tool works on one instance; the sound guide and the library are the same for all. Any thread. */
bool needsInstance (std::string_view tool);

/** MCP's tools for a process where several instances may be open (MCP-03): list_instances first, and an optional
    instance argument for every tool that needs one. Any thread. */
std::vector<Tool> forSeveralInstances (std::vector<Tool> tools);

/** What every model is told first: the chat's system prompt and the MCP server's instructions are
    this same text (MCP-02). At most 4096 characters, where Claude Code cuts. Any thread. */
std::string instructions();

} // namespace synombie::tools
