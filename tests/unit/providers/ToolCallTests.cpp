// Tool calls through both adapters (RDD PRV-01, PRV-04, PRV-05): offered, parsed, answered and sent
// back. claude_tool_use.json and gemini_tool_calls.json are hand-written from the documented shapes,
// until recorded ones replace them.
#include "synombie/providers/AnthropicMessages.h"
#include "synombie/providers/OpenAiChat.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <array>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace synombie::providers;
using Catch::Matchers::ContainsSubstring;
using nlohmann::json;

namespace
{
std::string readFixture (const std::string& name)
{
    std::ifstream in (std::string (SYNOMBIE_FIXTURE_DIR) + "/providers/" + name, std::ios::binary);
    REQUIRE (in.good());
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

const std::array<ToolDefinition, 2> tools {
    { { "get_patch", "Read the current patch.", R"({"type": "object", "properties": {}})" },
      { "set_params", "Set parameters.",
        R"({"$schema": "x", "type": "object", "additionalProperties": false, "required": ["changes"],
            "properties": {
              "changes": {"type": "array", "items": {"type": "object", "properties": {
                "id": {"type": "string"},
                "value": {"description": "New value", "anyOf": [{"type": "number"}, {"type": "string"}]}}}},
              "default": {"type": ["string", "null"], "default": "a"}}})" } }
};

const json cutoffTo900 = json::parse (R"({"changes": [{"id": "filter.cutoff_hz", "value": 900}]})");

/** The conversation after `reply`: the prompt, the reply sent back, and a result for each call. */
std::vector<ChatMessage> answered (const ChatReply& reply)
{
    ChatMessage assistant { "assistant", reply.text, reply.toolCalls, {}, reply.wire };
    ChatMessage results { "tool", {} };
    for (const auto& call : reply.toolCalls)
        results.toolResults.push_back ({ call.id, R"({"ok": true})", call.name == "get_patch" });
    return { ChatMessage { "system", "You design sounds." }, ChatMessage { "user", "darker" }, assistant, results };
}
} // namespace

TEST_CASE ("tools are offered in each format's shape, and left out when there are none (PRV-01)", "[providers]")
{
    const std::array messages { ChatMessage { "user", "darker" } };

    const auto claude = json::parse (anthropicMessages::buildRequest ("m", messages, 16000, { tools }));
    REQUIRE (claude["tools"].size() == 2);
    CHECK (claude["tools"][0]["name"] == "get_patch");
    CHECK (claude["tools"][1]["input_schema"] == json::parse (tools[1].inputSchema));

    const auto openAi = json::parse (openAiChat::buildRequest ("m", messages, { tools }));
    REQUIRE (openAi["tools"].size() == 2);
    CHECK (openAi["tools"][0]["type"] == "function");
    CHECK (openAi["tools"][1]["function"]["name"] == "set_params");
    CHECK (openAi["tools"][1]["function"]["parameters"] == json::parse (tools[1].inputSchema));
    CHECK (openAi["tool_choice"] == "auto");
    CHECK (openAi["stream"] == false); // PRV-03

    CHECK_FALSE (json::parse (anthropicMessages::buildRequest ("m", messages)).contains ("tools"));
    CHECK_FALSE (json::parse (openAiChat::buildRequest ("m", messages)).contains ("tools"));
    CHECK_FALSE (json::parse (openAiChat::buildRequest ("m", messages)).contains ("tool_choice"));
}

TEST_CASE ("the basic schema level has no unions, and keeps every property (PRV-04)", "[providers]")
{
    const std::array messages { ChatMessage { "user", "darker" } };
    const Toolset basic { tools, SchemaLevel::basic };
    const auto openAi = json::parse (openAiChat::buildRequest ("m", messages, basic));
    const auto claude = json::parse (anthropicMessages::buildRequest ("m", messages, 16000, basic));

    const auto& schema = openAi["tools"][1]["function"]["parameters"];
    CHECK (claude["tools"][1]["input_schema"] == schema);

    CHECK_FALSE (schema.contains ("$schema"));
    CHECK_FALSE (schema.contains ("additionalProperties"));
    CHECK (schema["required"] == json::array ({ "changes" }));

    const auto& value = schema["properties"]["changes"]["items"]["properties"]["value"];
    CHECK (value["type"] == "string");
    CHECK (value["description"] == "New value (send numbers as text, e.g. \"1200\")");

    // A property may be named like a schema word; only the word itself goes.
    REQUIRE (schema["properties"].contains ("default"));
    CHECK (schema["properties"]["default"] == json { { "type", "string" } });
}

TEST_CASE ("Claude's tool calls are read, and go back with their thinking and results", "[providers]")
{
    const auto body = readFixture ("claude_tool_use.json");
    const auto reply = anthropicMessages::parseResponse (body);
    REQUIRE (reply.ok);
    CHECK (reply.text == "Closing the filter.");
    REQUIRE (reply.toolCalls.size() == 2);
    CHECK (reply.toolCalls[0].id == "toolu_01");
    CHECK (reply.toolCalls[0].name == "set_params");
    CHECK (json::parse (reply.toolCalls[0].arguments) == cutoffTo900);
    CHECK (reply.toolCalls[1].arguments == "{}");
    CHECK (reply.inputTokens == 1450);

    auto messages = answered (reply);
    const auto next = json::parse (anthropicMessages::buildRequest ("m", messages, 16000, { tools }));
    REQUIRE (next["messages"].size() == 3);
    CHECK (next["messages"][1]["role"] == "assistant");
    CHECK (next["messages"][1]["content"] == json::parse (body)["content"]); // unchanged, signature and all

    // Every result in one user message, right after the calls.
    const auto& results = next["messages"][2];
    CHECK (results["role"] == "user");
    REQUIRE (results["content"].size() == 2);
    CHECK (results["content"][0]["type"] == "tool_result");
    CHECK (results["content"][0]["tool_use_id"] == "toolu_01");
    CHECK (results["content"][0]["is_error"] == false);
    CHECK (results["content"][1]["is_error"] == true);

    // Once the history was trimmed: rebuilt from the text and calls, without the thinking.
    messages[2].wire.clear();
    const auto trimmed = json::parse (anthropicMessages::buildRequest ("m", messages));
    const auto& blocks = trimmed["messages"][1]["content"];
    REQUIRE (blocks.size() == 3);
    CHECK (blocks[0]["type"] == "text");
    CHECK (blocks[1]["input"] == cutoffTo900);
}

TEST_CASE ("a reply sent back keeps its key order", "[providers]")
{
    const auto reply = anthropicMessages::parseResponse (
        R"({"stop_reason": "tool_use", "content": [{"type": "tool_use", "id": "t", "name": "n", "input": {"z": 1, "a": 2}}]})");
    REQUIRE (reply.ok);
    const std::array messages { ChatMessage { "assistant", {}, reply.toolCalls, {}, reply.wire } };
    CHECK_THAT (anthropicMessages::buildRequest ("m", messages), ContainsSubstring (R"({"z":1,"a":2})"));
}

TEST_CASE ("only the model that answered gets its tools run after a fallback", "[providers]")
{
    const auto reply = anthropicMessages::parseResponse (R"({"stop_reason": "tool_use", "content": [
        {"type": "thinking", "thinking": "", "signature": "declined"},
        {"type": "text", "text": "Let me "},
        {"type": "tool_use", "id": "old", "name": "get_patch", "input": {}},
        {"type": "fallback", "from": {"model": "a"}, "to": {"model": "b"}},
        {"type": "thinking", "thinking": "", "signature": "served"},
        {"type": "tool_use", "id": "new", "name": "get_patch", "input": {}}]})");
    REQUIRE (reply.ok);
    REQUIRE (reply.toolCalls.size() == 1);
    CHECK (reply.toolCalls[0].id == "new");

    std::vector<std::string> types;
    for (const auto& block : json::parse (reply.wire))
        types.push_back (block["type"]);
    CHECK (types == std::vector<std::string> { "text", "fallback", "thinking", "tool_use" });
}

TEST_CASE ("OpenAI-style tool calls are read, and go back with their signatures and results", "[providers]")
{
    const auto body = readFixture ("gemini_tool_calls.json");
    const auto reply = openAiChat::parseResponse (body, true);
    REQUIRE (reply.ok);
    CHECK (reply.text.empty());
    REQUIRE (reply.toolCalls.size() == 2);
    CHECK (reply.toolCalls[0].id == "function-call-1");
    CHECK (json::parse (reply.toolCalls[0].arguments) == cutoffTo900);
    CHECK (reply.toolCalls[1].arguments == "{}"); // sent as an empty string

    auto messages = answered (reply);
    const auto next = json::parse (openAiChat::buildRequest ("m", messages, { tools }))["messages"];
    REQUIRE (next.size() == 5); // system, user, assistant, and a tool message per call, in order
    CHECK (next[2]["tool_calls"] == json::parse (body)["choices"][0]["message"]["tool_calls"]);
    CHECK_FALSE (next[2].contains ("refusal")); // not every server takes it back
    CHECK (next[3]["role"] == "tool");
    CHECK (next[3]["tool_call_id"] == "function-call-1");
    CHECK (next[3]["content"] == R"({"ok": true})");
    CHECK (next[4]["tool_call_id"] == "function-call-2");
    CHECK (next[4]["content"] == R"(ERROR: {"ok": true})");

    messages[2].wire.clear();
    const auto rebuilt = json::parse (openAiChat::buildRequest ("m", messages))["messages"][2];
    CHECK (rebuilt["content"].is_null());
    CHECK (rebuilt["tool_calls"][0]["function"]["arguments"].is_string());
    CHECK_FALSE (rebuilt["tool_calls"][0].contains ("extra_content"));
}

TEST_CASE ("OpenRouter's reasoning goes back with the reply", "[providers]")
{
    const auto reply = openAiChat::parseResponse (
        R"({"choices": [{"message": {"content": "ok", "reasoning": "x", "reasoning_details": [{"type": "r"}]}}]})");
    REQUIRE (reply.ok);
    CHECK (json::parse (reply.wire)
           == json::parse (R"({"role": "assistant", "content": "ok", "reasoning_details": [{"type": "r"}]})"));
}

TEST_CASE ("arguments that are not text or not JSON reach the tool layer as they are", "[providers]")
{
    const auto reply = openAiChat::parseResponse (R"({"choices": [{"message": {"tool_calls": [
        {"function": {"name": "a", "arguments": {"note": 48}}},
        {"function": {"name": "b", "arguments": "{\"changes\": ["}}]}}]})");
    REQUIRE (reply.ok);
    REQUIRE (reply.toolCalls.size() == 2);
    CHECK (reply.toolCalls[0].arguments == R"({"note":48})");
    CHECK (reply.toolCalls[1].arguments == R"({"changes": [)");

    // Neither came with an id: each gets its own, the same in the reply sent back.
    CHECK_FALSE (reply.toolCalls[0].id.empty());
    CHECK (reply.toolCalls[0].id != reply.toolCalls[1].id);
    CHECK (json::parse (reply.wire)["tool_calls"][1]["id"] == reply.toolCalls[1].id);

    // Claude takes only an object as input, so there broken arguments go back empty.
    const std::array messages { ChatMessage { "assistant", {}, reply.toolCalls } };
    const auto claude = json::parse (anthropicMessages::buildRequest ("m", messages));
    CHECK (claude["messages"][0]["content"][1]["input"] == json::object());
}

TEST_CASE ("a tool call printed as text is recovered when tools were offered (PRV-05)", "[providers]")
{
    const std::string text = "Sure.\n```json\n{\"name\": \"set_params\", \"arguments\": " + cutoffTo900.dump()
        + "}\n```\nAn example:\n```json\n{\"note\": 48}\n```\n"
          "```\n{\"name\": \"get_patch\", \"parameters\": {}}\n```\n";
    const auto body = json { { "choices", json::array ({ { { "message", { { "content", text } } } } }) } }.dump();

    const auto reply = openAiChat::parseResponse (body, true);
    REQUIRE (reply.ok);
    REQUIRE (reply.toolCalls.size() == 2);
    CHECK (reply.toolCalls[0].name == "set_params");
    CHECK (json::parse (reply.toolCalls[0].arguments) == cutoffTo900);
    CHECK (reply.toolCalls[1].name == "get_patch");
    CHECK (reply.toolCalls[0].id != reply.toolCalls[1].id);
    CHECK_THAT (reply.text, ContainsSubstring ("Sure.") && ContainsSubstring ("{\"note\": 48}"));
    CHECK_THAT (reply.text, ! ContainsSubstring ("set_params"));

    // It goes back as the calls it meant, so the results have something to answer.
    const auto next = json::parse (openAiChat::buildRequest ("m", answered (reply)))["messages"];
    CHECK (next[2]["tool_calls"].size() == 2);
    CHECK (next[3]["tool_call_id"] == next[2]["tool_calls"][0]["id"]);

    const auto plain = openAiChat::parseResponse (body);
    CHECK (plain.toolCalls.empty());
    CHECK (plain.text == text);

    const auto unclosed = R"({"choices": [{"message": {"content": "```json {\"name\": \"a\", \"arguments\": {}}"}}]})";
    CHECK (openAiChat::parseResponse (unclosed, true).toolCalls.empty());
}

TEST_CASE ("a call cut off half way is an error, never run", "[providers]")
{
    const auto claude = anthropicMessages::parseResponse (
        R"({"stop_reason": "max_tokens", "content": [{"type": "tool_use", "id": "t", "name": "set_params", "input": {}}]})");
    const auto openAi = openAiChat::parseResponse (R"({"choices": [{"finish_reason": "length", "message": {"tool_calls":
        [{"id": "c", "function": {"name": "set_params", "arguments": "{\"changes\""}}]}}]})");

    for (const auto& reply : { claude, openAi })
    {
        CHECK_FALSE (reply.ok);
        CHECK (reply.toolCalls.empty());
        CHECK_THAT (reply.error, ContainsSubstring ("cut off"));
    }
}

TEST_CASE ("tool calls of the wrong shape are an error, never a crash", "[providers]")
{
    for (const auto* body :
         { R"({"choices": [{"message": {"tool_calls": [42]}}]})", R"({"choices": [{"message": {"tool_calls": [{}]}}]})",
           R"({"choices": [{"message": {"tool_calls": {}}}]})", R"({"choices": [{"message": 1}]})",
           R"({"choices": [1]})" })
    {
        INFO (body);
        const auto reply = openAiChat::parseResponse (body, true);
        CHECK_FALSE (reply.ok);
        CHECK_FALSE (reply.error.empty());
        CHECK (reply.toolCalls.empty());
    }

    for (const auto* body : { R"({"stop_reason": "tool_use", "content": [42]})",
                              R"({"stop_reason": "tool_use", "content": [{"type": "tool_use", "input": {}}]})" })
    {
        INFO (body);
        const auto reply = anthropicMessages::parseResponse (body);
        CHECK_FALSE (reply.ok);
        CHECK (reply.toolCalls.empty());
    }
}
