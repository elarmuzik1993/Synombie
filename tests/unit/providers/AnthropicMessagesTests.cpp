// The Anthropic Messages adapter (RDD PRV-01). Fixtures in tests/fixtures/providers/claude_*.json
// are hand-written from Anthropic's documented reply and error shapes, until recorded ones
// replace them.
#include "synombie/providers/AnthropicMessages.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <array>
#include <fstream>
#include <sstream>
#include <string>

using namespace synombie::providers;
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
} // namespace

TEST_CASE ("a Messages request carries the model, max_tokens, fallbacks, and system on top", "[providers]")
{
    const std::array messages { ChatMessage { "system", "You design synth patches." },
                                ChatMessage { "user", "a dark reese bass" }, ChatMessage { "assistant", "Two saws?" },
                                ChatMessage { "user", "yes" } };

    const auto body = json::parse (anthropicMessages::buildRequest ("claude-opus-5-5", messages));
    CHECK (body["model"] == "claude-opus-5-5");
    CHECK (body["max_tokens"] == 16000);
    CHECK (body["fallbacks"] == "default");
    CHECK (body["system"] == "You design synth patches.");
    REQUIRE (body["messages"].size() == 3); // the system message is not in the list
    CHECK (body["messages"][0]["role"] == "user");
    CHECK (body["messages"][1]["role"] == "assistant");
    CHECK (body["messages"][2]["content"] == "yes");
    CHECK_FALSE (body.contains ("stream"));

    const std::array userOnly { ChatMessage { "user", "hi" } };
    CHECK_FALSE (json::parse (anthropicMessages::buildRequest ("m", userOnly, {}, 512)).contains ("system"));
    CHECK (json::parse (anthropicMessages::buildRequest ("m", userOnly, {}, 512))["max_tokens"] == 512);
}

TEST_CASE ("a Messages reply gives its text blocks joined and its token counts", "[providers]")
{
    const auto reply = anthropicMessages::parseResponse (readFixture ("claude_reply.json"));
    REQUIRE (reply.ok);
    CHECK (reply.text == "Try two saws detuned by 7 cents, through a low-pass at 400 Hz.");
    CHECK (reply.inputTokens == 21);
    CHECK (reply.outputTokens == 34);
}

TEST_CASE ("Messages errors and refusals come back as errors", "[providers]")
{
    SECTION ("bad key")
    {
        const auto reply = anthropicMessages::parseResponse (readFixture ("claude_bad_key.json"));
        CHECK_FALSE (reply.ok);
        CHECK (reply.error == "invalid x-api-key");
    }

    SECTION ("refusal")
    {
        const auto reply = anthropicMessages::parseResponse (readFixture ("claude_refusal.json"));
        CHECK_FALSE (reply.ok);
        CHECK (reply.error == "The model declined this request.");
        CHECK (reply.inputTokens == 18);
    }
}

TEST_CASE ("a Messages reply that is not what the format promises is an error, never a crash", "[providers]")
{
    for (const auto* body :
         { "", "not json", "[]", "{}", R"({"content": "text"})", R"({"content": []})",
           R"({"content": [{"type": "text"}]})", R"({"content": [{"type": "tool_use"}]})", R"({"error": 42})" })
    {
        INFO (body);
        const auto reply = anthropicMessages::parseResponse (body);
        CHECK_FALSE (reply.ok);
        CHECK_FALSE (reply.error.empty());
    }
}

TEST_CASE ("tools go out as definitions, with prompt caching on (PRV-01)", "[providers]")
{
    const std::array messages { ChatMessage { "user", "darker" } };
    const std::array tools { ToolDefinition { "set_params", "Set knobs.",
                                              R"({"type":"object","required":["changes"]})" },
                             ToolDefinition { "broken", "Its schema is no JSON.", "{" } };
    const auto body = json::parse (anthropicMessages::buildRequest ("m", messages, tools));
    REQUIRE (body["tools"].size() == 2);
    CHECK (body["tools"][0]["name"] == "set_params");
    CHECK (body["tools"][0]["input_schema"]["required"][0] == "changes");
    CHECK (body["tools"][1]["input_schema"]["type"] == "object");
    CHECK (body["cache_control"]["type"] == "ephemeral");
    CHECK_FALSE (body.contains ("tool_choice")); // the newest models refuse a forced call

    const auto plain = json::parse (anthropicMessages::buildRequest ("m", messages));
    CHECK_FALSE (plain.contains ("tools"));
    CHECK_FALSE (plain.contains ("cache_control"));
}

TEST_CASE ("tool calls come out whole, and the reply goes back unchanged with all results in one message",
           "[providers]")
{
    const auto fixture = nlohmann::ordered_json::parse (readFixture ("claude_tool_use.json"));
    const auto reply = anthropicMessages::parseResponse (fixture.dump());
    REQUIRE (reply.ok);
    CHECK (reply.text == "Let me look at the patch first.");
    CHECK (reply.inputTokens == 4012); // what the cache served counts too
    REQUIRE (reply.toolCalls.size() == 2);
    CHECK (reply.toolCalls[0].name == "get_patch");
    CHECK (reply.toolCalls[0].arguments == "{}");
    CHECK (json::parse (reply.toolCalls[1].arguments)["changes"][0]["value"] == 900);

    const std::array messages {
        ChatMessage { "user", "darker" }, ChatMessage { .role = "assistant", .asReceived = reply.toSendBack },
        ChatMessage { .role = "tool",
                      .results = { { "toolu_01fixture", false, "{}" }, { "toolu_02fixture", true, "No such id" } } }
    };
    const auto body = nlohmann::ordered_json::parse (anthropicMessages::buildRequest ("m", messages));
    REQUIRE (body["messages"].size() == 3);
    // Key order too: thinking blocks are checked against what comes before them.
    CHECK (body["messages"][1]["content"].dump() == fixture["content"].dump());
    CHECK (body["messages"][2]["role"] == "user");
    const auto& results = body["messages"][2]["content"];
    REQUIRE (results.size() == 2);
    CHECK (results[0]["tool_use_id"] == "toolu_01fixture");
    CHECK_FALSE (results[0].contains ("is_error"));
    CHECK (results[1]["is_error"] == true);
}

TEST_CASE ("after a fallback only the serving model's calls run, and its marker goes back", "[providers]")
{
    const auto reply = anthropicMessages::parseResponse (readFixture ("claude_fallback_tool_use.json"));
    REQUIRE (reply.ok);
    CHECK (reply.text == "I will read the patch.");
    REQUIRE (reply.toolCalls.size() == 1);
    CHECK (reply.toolCalls[0].id == "toolu_served");

    const auto back = json::parse (reply.toSendBack);
    REQUIRE (back.size() == 5); // text, fallback, thinking, text, tool_use
    CHECK (back[0]["type"] == "text");
    CHECK (back[1]["type"] == "fallback");
    CHECK (back[2]["signature"] == "sig-served");
}

TEST_CASE ("a Messages call that was cut off never runs", "[providers]")
{
    for (const auto* reason : { "max_tokens", "end_turn", "schema_enforcement_failed" })
    {
        CAPTURE (reason);
        auto body = json::parse (readFixture ("claude_tool_use.json"));
        body["stop_reason"] = reason;
        const auto reply = anthropicMessages::parseResponse (body.dump());
        CHECK_FALSE (reply.ok);
        CHECK (reply.toolCalls.empty());
        CHECK (reply.error.find ("cut off") != std::string::npos);
    }
}
