#pragma once

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

/** JSON helpers both adapters use; private to `providers`. */
namespace synombie::providers::wire
{

/** Keeps the order of keys: what goes back to a provider is as it came. */
using Json = nlohmann::ordered_json;

/** A string field, or an empty string when it is missing or something else. */
inline std::string text (const Json& object, const char* key)
{
    const auto value = object.is_object() ? object.find (key) : object.end();
    return object.is_object() && value != object.end() && value->is_string() ? value->get<std::string>()
                                                                             : std::string();
}

/** A token count, or 0. */
inline int count (const Json& object, const char* key)
{
    const auto value = object.find (key);
    return value != object.end() && value->is_number_integer() ? value->get<int>() : 0;
}

/** An error object's message, a plain string, or the JSON itself. */
inline std::string errorText (const Json& error)
{
    if (error.is_string())
        return error.get<std::string>();
    const auto message = text (error, "message");
    return message.empty() ? error.dump() : message;
}

/** A tool's schema, or one that takes anything when it is no JSON object. */
inline Json schemaOf (const std::string& schema)
{
    auto parsed = Json::parse (schema, nullptr, false);
    return parsed.is_object() ? parsed : Json { { "type", "object" } };
}

/** As text. Bytes that are no UTF-8 are replaced: the default is to throw. */
inline std::string dump (const Json& json)
{
    return json.dump (-1, ' ', false, Json::error_handler_t::replace);
}

} // namespace synombie::providers::wire
