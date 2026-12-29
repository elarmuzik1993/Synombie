#include "synombie/engine/HostTools.h"

#include "synombie/patch/Diff.h"
#include "synombie/tools/Registry.h"

#include <nlohmann/json.hpp>

#include <memory>
#include <mutex>
#include <utility>

namespace synombie::engine
{

namespace
{
using json = nlohmann::json;

/** As text, whatever bytes an agent or a preset sent: a broken character must not throw. */
std::string textOf (const json& value)
{
    return value.dump (-1, ' ', false, json::error_handler_t::replace);
}

std::string answer (const tools::ToolResult& result, bool changed = false, const std::string& change = {})
{
    return textOf (
        { { "text", result.text }, { "isError", result.isError }, { "changed", changed }, { "change", change } });
}

const char* nameOf (tools::Kind kind)
{
    switch (kind)
    {
        case tools::Kind::reads:
            return "reads";
        case tools::Kind::measures:
            return "measures";
        case tools::Kind::saves:
            return "saves";
        case tools::Kind::edits:
            break;
    }
    return "edits";
}
} // namespace

HostTools::HostTools (PatchBinding& patchBinding, std::function<void()> leaveOwnList)
    : leaveList (std::move (leaveOwnList)),
      tools (patchBinding)
{
}

std::string HostTools::describe() const
{
    auto offered = json::array();
    for (const auto& tool : tools::toolsFor (tools::Client::host))
        offered.push_back ({ { "name", tool.name },
                             { "description", tool.description },
                             { "inputSchema", tool.inputSchema },
                             { "kind", nameOf (tools::kindOf (tool.name)) } });
    return textOf ({ { "version", 1 },
                     { "product", SYNOMBIE_PLUGIN_PRODUCT_NAME },
                     { "instructions", tools::instructions() },
                     { "tools", std::move (offered) } });
}

std::string HostTools::call (const std::string& name, const std::string& arguments)
{
    const std::shared_lock open (working);
    if (closed)
        return answer ({ true, "That SYNOMBIE was closed. Nothing was done." });
    if (name == "undo")
        return answer ({ true, "Undo is the DAW's here: use its own." });

    const auto kind = tools::kindOf (name);
    if (kind == tools::Kind::measures || kind == tools::Kind::saves)
        if (juce::MessageManager::existsAndIsCurrentThread())
            return answer (
                { true, name + " takes too long for the message thread: the host must call it on a worker." });
    if (kind != tools::Kind::edits)
        return answer (tools.call (name, arguments));

    // Shared, because the job may still be waiting when closing the instance ends the call.
    struct Edit
    {
        bool changed = false;
        std::string change;
    };
    const auto edit = std::make_shared<Edit>();
    const auto result = tools.onMessageThread (
        [this, edit, name, arguments] (PatchBinding& b)
        {
            b.pullFromHost(); // a knob moved a moment ago is not the agent's
            const auto before = b.patch().state();
            auto done = tools.call (name, arguments);
            const auto& after = b.patch().state();
            edit->changed = before != after;
            edit->change = patch::describeDiff (patch::diff (before, after));
            return done;
        });
    // After an error `edit` may belong to a job that is still running; a refused edit changed nothing.
    return result.isError ? answer (result) : answer (result, edit->changed, edit->change);
}

void HostTools::hostServesAgents()
{
    const std::shared_lock open (working);
    if (! closed)
        leaveList();
}

void HostTools::close()
{
    tools.shutdown(); // a call waiting for the message thread returns now
    const std::lock_guard finished (working);
    closed = true;
}

} // namespace synombie::engine
