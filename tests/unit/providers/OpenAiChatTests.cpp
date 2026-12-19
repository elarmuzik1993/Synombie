// The OpenAI Chat Completions adapter against recorded replies (RDD PRV-01) and the presets
// (PRV-02). Fixtures in tests/fixtures/providers/: ollama_*.json were recorded from a local
// Ollama 0.40 (qwen2.5:14b); openrouter_no_key.json is hand-written from OpenRouter's documented
// error shape, until a recorded one replaces it.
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
