#include "synombie/tools/Arguments.h"

#include <algorithm>
#include <utility>

namespace synombie::tools
{

namespace
{
using json = nlohmann::json;

bool isOfType (const json& value, std::string_view type)
{
    return type == "number" || type == "integer" ? value.is_number()
        : type == "boolean"                      ? value.is_boolean()
        : type == "array"                        ? value.is_array()
        : type == "object"                       ? value.is_object()
                                                 : false;
}

void readFromText (json& value, const json& schema)
{
    const auto type = schema.find ("type");
    if (type == schema.end() || ! type->is_string())
        return; // a union: the patch model reads it by the parameter

    if (value.is_string())
        if (auto read = json::parse (value.get_ref<const std::string&>(), nullptr, false);
            isOfType (read, type->get_ref<const std::string&>()))
            value = std::move (read);

    if (const auto items = schema.find ("items"); items != schema.end() && value.is_array())
        for (auto& item : value)
            readFromText (item, *items);
    if (const auto properties = schema.find ("properties"); properties != schema.end() && value.is_object())
        for (const auto& [name, property] : properties->items())
            if (const auto sent = value.find (name); sent != value.end())
                readFromText (*sent, property);
}
} // namespace

json basicSchema (json schema)
{
    if (! schema.is_object())
        return schema;

    if (schema.contains ("anyOf") || schema.contains ("oneOf"))
    {
        const auto described = schema.value ("description", std::string());
        return { { "type", "string" },
                 { "description",
                   described + (described.empty() ? "" : " ") + "(send numbers as text, e.g. \"1200\")" } };
    }
    if (const auto type = schema.find ("type"); type != schema.end() && type->is_array())
        *type = "string";
    for (const auto* dropped : { "$schema", "additionalProperties", "default" })
        schema.erase (dropped);
    if (const auto items = schema.find ("items"); items != schema.end())
        *items = basicSchema (*items);
    if (const auto properties = schema.find ("properties"); properties != schema.end())
        for (auto& property : *properties)
            property = basicSchema (property);
    return schema;
}

Arguments parseArguments (const Tool& tool, std::string_view text)
{
    if (std::all_of (text.begin(), text.end(), [] (char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }))
        return {};

    auto values = json::parse (text, nullptr, false);
    if (values.is_string()) // the object, sent as text once more than it should be
        values = json::parse (values.get<std::string>(), nullptr, false);
    if (! values.is_object())
        return { json::object(),
                 std::string (values.is_discarded() ? "The arguments were not valid JSON"
                                                    : "The arguments were no object")
                     + ". " + tool.name + " takes an object like this schema: " + tool.inputSchema.dump() };

    readFromText (values, tool.inputSchema);
    return { std::move (values), {} };
}

} // namespace synombie::tools
