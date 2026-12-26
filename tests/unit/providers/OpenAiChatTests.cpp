// The OpenAI Chat Completions adapter against recorded replies (RDD PRV-01) and the presets
// (PRV-02). Fixtures in tests/fixtures/providers/: ollama_*.json were recorded from a local
// Ollama 0.40 (qwen2.5:14b); openrouter_no_key.json is hand-written from OpenRouter's documented
// error shape, until a recorded one replaces it, and so are the openai_tool_call*.json ones.
#include "synombie/providers/OpenAiChat.h"
#include "synombie/providers/Preset.h"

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

TEST_CASE ("a request carries the model, the messages in order, and stream off (PRV-03)", "[providers]")
{
    const std::array messages { ChatMessage { "system", "You design synth sounds." },
                                ChatMessage { "user", "a dark \"reese\" bass" } };
    const auto body = json::parse (openAiChat::buildRequest ("qwen2.5:14b", messages));

    CHECK (body["model"] == "qwen2.5:14b");
    CHECK (body["stream"] == false);
    REQUIRE (body["messages"].size() == 2);
    CHECK (body["messages"][0]["role"] == "system");
    CHECK (body["messages"][1]["content"] == "a dark \"reese\" bass"); // escaped, not broken
}

TEST_CASE ("a recorded Ollama reply gives its text and token counts", "[providers]")
{
    const auto reply = openAiChat::parseResponse (readFixture ("ollama_chat_reply.json"));

    REQUIRE (reply.ok);
    CHECK (reply.text == "ready");
    CHECK (reply.inputTokens == 34);
    CHECK (reply.outputTokens == 2);
    CHECK (reply.error.empty());
}

TEST_CASE ("errors come back in the provider's own words", "[providers]")
{
    SECTION ("Ollama, unknown model (recorded)")
    {
        const auto reply = openAiChat::parseResponse (readFixture ("ollama_model_not_found.json"));
        CHECK_FALSE (reply.ok);
        CHECK (reply.error == "model 'no-such-model' not found");
    }

    SECTION ("OpenRouter, no key")
    {
        const auto reply = openAiChat::parseResponse (readFixture ("openrouter_no_key.json"));
        CHECK_FALSE (reply.ok);
        CHECK (reply.error == "No auth credentials found");
    }

    SECTION ("a plain string error")
    {
        CHECK (openAiChat::parseResponse (R"({"error": "overloaded"})").error == "overloaded");
    }
}

TEST_CASE ("a reply that is not what the format promises is an error, never a crash", "[providers]")
{
    for (const auto* body : { "", "<html>502 Bad Gateway</html>", "[]", "{}", R"({"choices": []})",
                              R"({"choices": [{"message": {"content": null}}]})", R"({"choices": [{}]})" })
    {
        INFO (body);
        const auto reply = openAiChat::parseResponse (body);
        CHECK_FALSE (reply.ok);
        CHECK_FALSE (reply.error.empty());
    }
}

TEST_CASE ("presets: OpenRouter needs a key, Ollama is local and needs none (PRV-02)", "[providers]")
{
    REQUIRE (presets().size() == 4);

    const auto* claude = findPreset ("claude");
    REQUIRE (claude != nullptr);
    CHECK (claude->wire == Wire::anthropicMessages);
    CHECK (claude->baseUrl == "https://api.anthropic.com/v1");
    CHECK (claude->defaultModel == "claude-opus-5-5");
    CHECK (claude->keyVariable == "ANTHROPIC_API_KEY");

    const auto* gemini = findPreset ("gemini");
    REQUIRE (gemini != nullptr);
    CHECK (gemini->wire == Wire::openAiChat); // Google's OpenAI-compatible endpoint
    CHECK (gemini->baseUrl == "https://generativelanguage.googleapis.com/v1beta/openai");
    CHECK (gemini->keyVariable == "GEMINI_API_KEY");

    const auto* openRouter = findPreset ("openrouter");
    REQUIRE (openRouter != nullptr);
    CHECK (openRouter->baseUrl == "https://openrouter.ai/api/v1");
    CHECK (openRouter->keyVariable == "OPENROUTER_API_KEY");

    const auto* ollama = findPreset ("ollama");
    REQUIRE (ollama != nullptr);
    CHECK (ollama->baseUrl == "http://localhost:11434/v1");
    CHECK (ollama->keyVariable.empty());
    CHECK (ollama->timeoutSeconds > openRouter->timeoutSeconds); // the first call loads the model
    CHECK (openRouter->timeoutSeconds == 60);                    // TDD

    for (const auto& p : presets())
    {
        INFO (std::string (p.id));
        CHECK (p.baseUrl.back() != '/'); // the adapter's path starts with one
        CHECK (! p.defaultModel.empty());
    }

    CHECK (findPreset ("lmstudio") == nullptr);
}

namespace
{
const std::array toolset { ToolDefinition { "get_patch", "Read it.", R"({"type":"object","properties":{}})" },
                           ToolDefinition { "set_params", "Set knobs.",
                                            R"({"type":"object","required":["changes"]})" } };

ChatReply replyWithText (const std::string& text)
{
    return openAiChat::parseResponse (
        json { { "choices", json::array ({ { { "message", { { "content", text } } } } }) } }.dump(), toolset);
}
} // namespace

TEST_CASE ("tools go out as functions, stream still off (PRV-01, PRV-03)", "[providers]")
{
    const std::array messages { ChatMessage { "user", "darker" } };
    const auto body = json::parse (openAiChat::buildRequest ("m", messages, toolset));
    REQUIRE (body["tools"].size() == 2);
    CHECK (body["tools"][1]["type"] == "function");
    CHECK (body["tools"][1]["function"]["name"] == "set_params");
    CHECK (body["tools"][1]["function"]["parameters"]["required"][0] == "changes");
    CHECK (body["stream"] == false);
    CHECK_FALSE (json::parse (openAiChat::buildRequest ("m", messages)).contains ("tools"));
}

TEST_CASE ("tool calls go back whole, each result after them in order (PRV-01)", "[providers]")
{
    const auto reply = openAiChat::parseResponse (readFixture ("openai_tool_calls.json"), toolset);
    REQUIRE (reply.ok);
    CHECK (reply.text.empty());
    REQUIRE (reply.toolCalls.size() == 2);
    CHECK (reply.toolCalls[0].id == "call_a");
    CHECK (json::parse (reply.toolCalls[1].arguments)["changes"][0]["id"] == "filter.cutoff_hz");

    const std::array messages {
        ChatMessage { "user", "darker" }, ChatMessage { .role = "assistant", .asReceived = reply.toSendBack },
        ChatMessage { .role = "tool", .results = { { "call_a", false, "{}" }, { "call_b", true, "No" } } }
    };
    const auto sent = json::parse (openAiChat::buildRequest ("m", messages, toolset))["messages"];
    REQUIRE (sent.size() == 4);
    CHECK (sent[1]["role"] == "assistant");
    CHECK (sent[1]["content"].is_null());
    CHECK (sent[1]["tool_calls"][0]["extra_content"]["vendor"]["signature"] == "keep-me");
    CHECK (sent[1]["tool_calls"][1]["function"]["arguments"].is_string());
    CHECK (sent[1]["reasoning_details"][0]["data"] == "opaque");
    CHECK (sent[2]["tool_call_id"] == "call_a");
    CHECK (sent[2]["content"] == "{}");
    CHECK (sent[3]["tool_call_id"] == "call_b");
    CHECK (sent[3]["content"] == "ERROR: No");
}

TEST_CASE ("a call without an id gets one, and arguments sent as an object become text", "[providers]")
{
    const auto reply = openAiChat::parseResponse (
        R"({"choices":[{"message":{"tool_calls":[{"function":{"name":"get_patch"}},
           {"function":{"name":"set_params","arguments":{"changes":[]}}}]}}]})",
        toolset);
    REQUIRE (reply.ok);
    REQUIRE (reply.toolCalls.size() == 2);
    CHECK_FALSE (reply.toolCalls[0].id.empty());
    CHECK (reply.toolCalls[0].id != reply.toolCalls[1].id);
    CHECK (reply.toolCalls[0].arguments == "{}");
    CHECK (reply.toolCalls[1].arguments == R"({"changes":[]})");
    CHECK (json::parse (reply.toSendBack)["tool_calls"][1]["id"] == reply.toolCalls[1].id);
}

TEST_CASE ("malformed arguments are passed on, a cut-off or nameless call is not", "[providers]")
{
    const auto with = [] (const char* finish, const char* function)
    {
        return openAiChat::parseResponse (std::string (R"({"choices":[{"finish_reason":")") + finish
                                              + R"(","message":{"tool_calls":[{"id":"c","function":)" + function
                                              + "}]}}]}",
                                          toolset);
    };
    const auto malformed = with ("tool_calls", R"({"name":"set_params","arguments":"{\"changes\": ["})");
    REQUIRE (malformed.ok);
    CHECK (malformed.toolCalls[0].arguments == "{\"changes\": ["); // the tool layer tells the model

    for (const auto& bad : { with ("length", R"({"name":"set_params","arguments":"{}"})"), with ("stop", R"({})"),
                             with ("stop", "null") })
    {
        CHECK_FALSE (bad.ok);
        CHECK (bad.toolCalls.empty());
        CHECK_FALSE (bad.error.empty());
    }
}

TEST_CASE ("a call printed as text is recovered and sent back as a real one (PRV-05)", "[providers]")
{
    const auto reply = openAiChat::parseResponse (readFixture ("openai_tool_call_as_text.json"), toolset);
    REQUIRE (reply.ok);
    CHECK (reply.text == "I'll make it darker.");
    REQUIRE (reply.toolCalls.size() == 1);
    CHECK (reply.toolCalls[0].name == "set_params");
    const auto back = json::parse (reply.toSendBack);
    CHECK (back["tool_calls"][0]["function"]["name"] == "set_params");
    CHECK (back["content"] == "I'll make it darker.");

    const auto two = replyWithText ("<tool_call>\n{\"name\":\"get_patch\",\"arguments\":{}}\n</tool_call>\n"
                                    "<tool_call>{\"name\":\"get_patch\",\"parameters\":{}}</tool_call>");
    REQUIRE (two.toolCalls.size() == 2);
    CHECK (two.toolCalls[0].id != two.toolCalls[1].id);
    CHECK (two.text.empty());
    CHECK (replyWithText (R"({"name":"get_patch","arguments":{}})").toolCalls.size() == 1);
}

TEST_CASE ("text that only looks like a call stays text", "[providers]")
{
    for (const auto* text : { "```json\n{\"name\":\"rm\",\"arguments\":{}}\n```", // no such tool
                              "```json\n{\"name\":\"get_patch\"}\n```",           // no arguments
                              "```\nget_patch\n```", "Use ```{ and never close it", "Try {cutoff}." })
    {
        CAPTURE (text);
        const auto reply = replyWithText (text);
        REQUIRE (reply.ok);
        CHECK (reply.toolCalls.empty());
        CHECK (reply.text == text);
    }
}
