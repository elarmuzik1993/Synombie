#pragma once

#include "synombie/tools/Tool.h"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

namespace synombie::agent
{

/** The synth a chat turn works on, the one way `agent` reaches it. Called on the chat worker; the
    implementation takes each call to the thread that owns the patch and waits there, so none of
    them may be called on that thread. */
class IToolHost
{
public:
    virtual ~IToolHost() = default;

    /** Opens the turn's transaction: everything until it closes is one undo step (PAT-03). */
    virtual void beginTurn (std::string_view label) = 0;

    /** Runs one tool. `args` comes from tools::parseArguments(). */
    virtual tools::ToolResult call (const tools::Tool& tool, const nlohmann::json& args) = 0;

    /** What the turn has changed so far, as one line (PAT-04); empty when nothing. The transaction
        stays open: the user accepts or rejects it. */
    virtual std::string changes() = 0;

    /** Closes the transaction and puts the patch back as it was before the turn (PAT-05). */
    virtual void rejectTurn() = 0;
};

} // namespace synombie::agent
