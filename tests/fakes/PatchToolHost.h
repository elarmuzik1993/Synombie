#pragma once

#include "synombie/agent/IToolHost.h"
#include "synombie/patch/Patch.h"
#include "synombie/tools/PatchTools.h"

#include <string>
#include <string_view>
#include <vector>

namespace synombie::test
{

/** An IToolHost on a real patch, on the caller's thread: the patch tools run for real, and
    render_and_analyze gives a canned measurement. */
class PatchToolHost final : public agent::IToolHost
{
public:
    void beginTurn (std::string_view label) override
    {
        labels.emplace_back (label);
        patch.begin (std::string (label));
    }

    tools::ToolResult call (const tools::Tool& tool, const nlohmann::json& args) override
    {
        called.push_back (tool.name);
        if (tool.name == "get_patch")
            return tools::getPatch (patch.state());
        if (tool.name == "set_params")
            return tools::setParams (patch, args);
        if (tool.name == "add_modulation")
            return tools::addModulation (patch, args);
        if (tool.name == "render_and_analyze")
            return { false, R"({"centroid_hz": 640, "movement_rate_hz": 0.5})" };
        return { true, "not in this fake: " + tool.name };
    }

    std::string changes() override { return patch::describeDiff (patch.pending()); }
    void rejectTurn() override { patch.reject(); }

    patch::Patch patch;
    std::vector<std::string> labels, called;
};

} // namespace synombie::test
