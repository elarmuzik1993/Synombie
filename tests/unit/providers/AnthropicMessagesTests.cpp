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
    CHECK_FALSE (json::parse (anthropicMessages::buildRequest ("m", userOnly, 512)).contains ("system"));
    CHECK (json::parse (anthropicMessages::buildRequest ("m", userOnly, 512))["max_tokens"] == 512);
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
