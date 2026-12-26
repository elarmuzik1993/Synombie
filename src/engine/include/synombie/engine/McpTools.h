#pragma once

#include "synombie/engine/ToolRunner.h"
#include "synombie/net/IMcpTools.h"

#include <string>
#include <utility>
#include <vector>

namespace synombie::engine
{

/** The MCP server's front door to one processor's tools (MCP-01, MCP-05). Each edit is one undo step,
    applied whole or refused with the reason. call() runs on the MCP worker. */
class McpTools final : public net::IMcpTools
{
public:
    explicit McpTools (
        PatchBinding& patchBinding,
        storage::PresetLibrary presets = storage::PresetLibrary (storage::PresetLibrary::defaultFolder()))
        : runner (patchBinding, std::move (presets), ToolRunner::Edits::oneStepEach)
    {
    }

    std::string instructions() const override;
    std::vector<tools::Tool> list() const override;
    tools::ToolResult call (const std::string& name, const std::string& arguments) override;

    /** ToolRunner's own. Message thread. */
    void shutdown() { runner.shutdown(); }
    void resume() { runner.resume(); }

private:
    ToolRunner runner;
};

} // namespace synombie::engine
