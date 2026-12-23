#pragma once

#include "synombie/providers/Chat.h"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

// What both adapters do with JSON. Private to providers.
namespace synombie::providers::wire
{

/** Keeps keys in the order they came: a reply sent back must not be rearranged. */
using Json = nlohmann::ordered_json;

/** No exceptions: text that is not JSON gives a discarded value. */
Json parse (std::string_view text);

/** Invalid UTF-8 is replaced, not thrown over. */
std::string dump (const Json& json);

/** An object's string member, or empty. */
std::string stringIn (const Json& object, const char* key);

/** An object's integer member, or 0. */
int countIn (const Json& object, const char* key);

/** A provider's error: OpenAI, OpenRouter and Anthropic send {"message": ...}, some servers a
    plain string. */
std::string errorText (const Json& error);

/** A tool's input schema at the level asked for. Basic turns each union into a string that says how
    to send a number, and drops $schema, additionalProperties and default (PRV-04). */
Json inputSchema (const ToolDefinition& tool, SchemaLevel level);

/** A call's arguments as text: a string as it is, an object written out, {} when there are none. */
std::string argumentsText (const Json& arguments);

inline constexpr const char* cutOff = "The model's reply was cut off before its tool call was complete.";

} // namespace synombie::providers::wire
