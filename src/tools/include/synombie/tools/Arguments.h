#pragma once

#include "synombie/tools/Tool.h"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

namespace synombie::tools
{

/** A schema for providers that refuse unions (PRV-04), a port of the prototype's portable_schema:
    anyOf, oneOf and lists of types become a string, and keywords some refuse are dropped. What is
    lost comes back in parseArguments() and the patch model, which read numbers sent as text. */
nlohmann::json basicSchema (nlohmann::json schema);

/** A call's arguments, ready for its handler, or what is wrong with them. */
struct Arguments
{
    nlohmann::json values = nlohmann::json::object();
    std::string error; // for the model: what to send instead

    bool ok() const noexcept { return error.empty(); }
};

/** Reads the arguments a model sent, JSON text, against the tool's own schema. Nothing sent means
    none. Where the schema wants a number, true/false, a list or an object and the model sent it as
    text ("48"), it is read from the text; anything else is left for the handler to judge. */
Arguments parseArguments (const Tool& tool, std::string_view text);

} // namespace synombie::tools
