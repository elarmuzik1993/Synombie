#pragma once

#include "synombie/tools/Tool.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace synombie::tools
{

/** Who is asking. All get the same tools; MCP adds undo (MCP-07), which the chat's diff card does for the chat and
    the DAW's own history for a DAW that serves agents itself. */
enum class Client
{
    chat,
    mcp,
    host
};

/** What a tool does to the sound and how long it takes, for a host that decides who may use it and where it runs. */
enum class Kind
{
    reads,    // quick, changes nothing
    measures, // takes seconds, changes nothing
    edits,    // quick, changes the sound
    saves     // writes to the user's library and may take a second; the sound stays
};

/** A tool's kind; one not known to be harmless counts as an edit. Any thread. */
Kind kindOf (std::string_view tool);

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
