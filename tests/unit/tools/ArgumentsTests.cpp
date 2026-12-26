// Reading what a model sent (PRV-04): numbers as text, malformed JSON, and the basic schema level.
#include "synombie/tools/Arguments.h"
#include "synombie/tools/Registry.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace synombie;
using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;

namespace
{
tools::Arguments parse (const char* tool, std::string_view text)
{
    const auto* found = tools::findTool (tool);
    REQUIRE (found != nullptr);
    return tools::parseArguments (*found, text);
}
} // namespace

TEST_CASE ("nothing sent means no arguments", "[tools][arguments]")
{
    for (const auto* text : { "", " \n", "{}" })
    {
        const auto args = parse ("get_patch", text);
        CHECK (args.ok());
        CHECK (args.values == json::object());
    }
}

TEST_CASE ("numbers and lists sent as text are read by the tool's schema (PRV-04)", "[tools][arguments]")
{
    CHECK (parse ("render_and_analyze", R"({"note":"60","hold_s":"1.5"})").values
           == json { { "note", 60 }, { "hold_s", 1.5 } });
    CHECK (parse ("set_params", R"({"changes":"[{\"id\":\"fx.drive\",\"value\":0.2}]"})").values["changes"][0]["id"]
           == "fx.drive");
    // The whole object sent as a JSON string.
    CHECK (parse ("load_preset", R"("{\"name\":\"Reese\"}")").values["name"] == "Reese");
}

TEST_CASE ("text the schema wants as text stays text", "[tools][arguments]")
{
    CHECK (parse ("load_preset", R"({"name":"303"})").values["name"] == "303");
    CHECK (parse ("save_preset", R"({"name":"a","tags":["80"]})").values["tags"][0] == "80");
    // A union is the patch model's to read, by the parameter.
    CHECK (parse ("set_params", R"({"changes":[{"id":"fx.drive","value":"0.2"}]})").values["changes"][0]["value"]
           == "0.2");
    // No number at all: left for the handler, which says what it wants.
    CHECK (parse ("render_and_analyze", R"({"note":"C3"})").values["note"] == "C3");
}

TEST_CASE ("malformed arguments are refused with the shape to send", "[tools][arguments]")
{
    const auto broken = parse ("set_params", R"({"changes": [)");
    CHECK_FALSE (broken.ok());
    CHECK_THAT (broken.error, ContainsSubstring ("not valid JSON") && ContainsSubstring ("\"changes\""));
    for (const auto* text : { "[1]", "4", "null" })
        CHECK_THAT (parse ("set_params", text).error, ContainsSubstring ("no object"));
}

TEST_CASE ("a basic schema turns unions into text and drops what some providers refuse", "[tools][arguments]")
{
    const json schema { { "$schema", "x" },
                        { "type", "object" },
                        { "additionalProperties", false },
                        { "properties",
                          { { "default", { { "type", json::array ({ "number", "null" }) }, { "default", 1 } } },
                            { "value",
                              { { "anyOf", json::array ({ { { "type", "number" } }, { { "type", "string" } } }) },
                                { "description", "In Hz" } } } } } };
    const auto basic = tools::basicSchema (schema);
    CHECK_FALSE (basic.contains ("$schema"));
    CHECK_FALSE (basic.contains ("additionalProperties"));
    CHECK (basic["properties"]["default"] == json { { "type", "string" } }); // an argument may be named so
    CHECK (basic["properties"]["value"]["type"] == "string");
    CHECK_THAT (basic["properties"]["value"]["description"].get<std::string>(),
                ContainsSubstring ("In Hz") && ContainsSubstring ("as text"));
}
