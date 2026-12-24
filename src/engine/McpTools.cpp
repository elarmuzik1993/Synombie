#include "synombie/engine/McpTools.h"

#include "synombie/tools/Arguments.h"
#include "synombie/tools/Registry.h"

namespace synombie::engine
{

std::string McpTools::instructions() const
{
    return tools::instructions();
}

std::vector<tools::Tool> McpTools::list() const
{
    return tools::toolsFor (tools::Client::mcp);
}

tools::ToolResult McpTools::call (const std::string& name, const std::string& arguments)
{
    const auto* tool = tools::findTool (name);
    if (tool == nullptr)
        return { true, "Unknown tool: " + name };

    // The arguments' shape is checked here; their values by the patch model, on the message thread.
    const auto parsed = tools::parseArguments (*tool, arguments);
    return parsed.ok() ? runner.run (name, parsed.values) : tools::ToolResult { true, parsed.error };
}

} // namespace synombie::engine
