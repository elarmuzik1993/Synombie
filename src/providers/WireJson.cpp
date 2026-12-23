#include "WireJson.h"

namespace synombie::providers::wire
{

namespace
{
void makeBasic (Json& node)
{
    if (node.is_array())
        for (auto& item : node)
            makeBasic (item);

    if (! node.is_object())
        return;

    if (node.contains ("anyOf") || node.contains ("oneOf"))
    {
        auto description = stringIn (node, "description");
        if (! description.empty())
            description += ' ';
        node = Json { { "type", "string" }, { "description", description + "(send numbers as text, e.g. \"1200\")" } };
        return;
    }

    if (const auto type = node.find ("type"); type != node.end() && type->is_array())
        *type = "string";

    for (const auto* key : { "$schema", "additionalProperties", "default" })
        node.erase (key);

    for (auto entry = node.begin(); entry != node.end(); ++entry)
    {
        if (entry.key() == "properties" && entry->is_object()) // its keys are names, not schema words
            for (auto& property : *entry)
                makeBasic (property);
        else
            makeBasic (*entry);
    }
}
} // namespace

Json parse (std::string_view text)
{
    return Json::parse (text, nullptr, false);
}

std::string dump (const Json& json)
{
    return json.dump (-1, ' ', false, Json::error_handler_t::replace);
}

std::string stringIn (const Json& object, const char* key)
{
    if (! object.is_object())
        return {};
    const auto value = object.find (key);
    return value != object.end() && value->is_string() ? value->get<std::string>() : std::string();
}

int countIn (const Json& object, const char* key)
{
    const auto value = object.find (key);
    return value != object.end() && value->is_number_integer() ? value->get<int>() : 0;
}

std::string errorText (const Json& error)
{
    if (error.is_string())
        return error.get<std::string>();

    const auto message = stringIn (error, "message");
    return message.empty() ? dump (error) : message;
}

Json inputSchema (const ToolDefinition& tool, SchemaLevel level)
{
    auto schema = parse (tool.inputSchema);
    if (! schema.is_object())
        return { { "type", "object" }, { "properties", Json::object() } };
    if (level == SchemaLevel::basic)
        makeBasic (schema);
    return schema;
}

std::string argumentsText (const Json& arguments)
{
    if (arguments.is_null())
        return "{}";
    if (! arguments.is_string())
        return dump (arguments);

    auto text = arguments.get<std::string>();
    return text.find_first_not_of (" \t\r\n") == std::string::npos ? "{}" : text;
}

} // namespace synombie::providers::wire
