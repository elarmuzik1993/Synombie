// A chat turn's request to each provider preset (RDD PRV-02), against a fake HTTP client: what is sent, and one plain
// sentence for each way it can fail (CHT-05).
#include "fakes/FakeHttpClient.h"
#include "synombie/agent/ChatSession.h"
#include "synombie/providers/Preset.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>

using namespace synombie;
using Catch::Matchers::ContainsSubstring;

namespace
{
struct Request
{
    agent::Connection connection;
    std::string prompt;
};

struct Reply
{
    bool ok = false;
    std::string text, error;
};

/** One turn whose model calls no tools. */
Reply sendPrompt (agent::IHttpClient& http, const Request& request)
{
    struct NoTools final : agent::IToolHost
    {
        void beginTurn (std::string_view) override {}
        tools::ToolResult call (const tools::Tool&, const nlohmann::json&) override { return { true, "none here" }; }
        std::string changes() override { return {}; }
        void rejectTurn() override {}
    } host;
    struct StoppedClock final : agent::IClock
    {
        std::chrono::milliseconds now() const override { return {}; }
    } clock;
    const std::atomic<bool> cancelled { false };
    const auto turn = agent::ChatSession (http, host, clock).run (request.connection, request.prompt, cancelled);
    return { turn.end == agent::TurnEnd::done, turn.text, turn.note };
}

Request request (std::string_view presetId, std::string key = {})
{
    const auto* preset = providers::findPreset (presetId);
    REQUIRE (preset != nullptr);
    return { { preset, std::string (preset->baseUrl), std::string (preset->defaultModel), std::move (key) },
             "a dark reese bass" };
}

const auto okReply = R"({"choices": [{"message": {"role": "assistant", "content": "Try a detuned saw."}}]})";
} // namespace

TEST_CASE ("a prompt goes to the preset's chat endpoint with the model and, if any, the key", "[agent]")
{
    test::FakeHttpClient http ({ 200, okReply });
    const auto result = sendPrompt (http, request ("openrouter", "sk-test"));

    REQUIRE (result.ok);
    CHECK (result.text == "Try a detuned saw.");

    const auto sent = http.requests();
    REQUIRE (sent.size() == 1);
    CHECK (sent[0].url == "https://openrouter.ai/api/v1/chat/completions");
    CHECK (sent[0].timeoutMs == 60000);

    const auto body = nlohmann::json::parse (sent[0].body);
    CHECK (body["model"] == "openrouter/auto");
    CHECK (body["messages"][1]["content"] == "a dark reese bass");

    const auto auth = std::find_if (sent[0].headers.begin(), sent[0].headers.end(),
                                    [] (const auto& h) { return h.first == "Authorization"; });
    REQUIRE (auth != sent[0].headers.end());
    CHECK (auth->second == "Bearer sk-test");
}

TEST_CASE ("a local preset sends no key, and an edited base URL is used as typed", "[agent]")
{
    test::FakeHttpClient http ({ 200, okReply });
    auto r = request ("ollama");
    r.connection.baseUrl = "http://192.168.1.20:11434/v1/"; // trailing slash typed by the user

    REQUIRE (sendPrompt (http, r).ok);
    const auto sent = http.requests();
    CHECK (sent[0].url == "http://192.168.1.20:11434/v1/chat/completions");
    CHECK (sent[0].timeoutMs == 180000); // a cold local model takes a while to load
    for (const auto& [name, value] : sent[0].headers)
        CHECK (name != "Authorization");
}

TEST_CASE ("Claude gets the Messages endpoint, its key header and the fallback beta (PRV-01)", "[agent]")
{
    const auto claudeReply =
        R"({"content": [{"type": "text", "text": "Try a detuned saw."}], "stop_reason": "end_turn"})";
    test::FakeHttpClient http ({ 200, claudeReply });
    const auto result = sendPrompt (http, request ("claude", "sk-ant-test"));

    REQUIRE (result.ok);
    CHECK (result.text == "Try a detuned saw.");

    const auto sent = http.requests();
    REQUIRE (sent.size() == 1);
    CHECK (sent[0].url == "https://api.anthropic.com/v1/messages");
    CHECK (sent[0].timeoutMs == 120000);

    auto header = [&sent] (std::string_view name) -> std::string
    {
        for (const auto& [key, value] : sent[0].headers)
            if (key == name)
                return value;
        return "(missing)";
    };
    CHECK (header ("x-api-key") == "sk-ant-test");
    CHECK (header ("anthropic-version") == "2026-10-21");
    CHECK (header ("anthropic-beta") == "server-side-fallback-2026-07-01");
    CHECK (header ("Authorization") == "(missing)"); // the key goes only in x-api-key

    const auto body = nlohmann::json::parse (sent[0].body);
    CHECK (body["model"] == "claude-opus-5-5");
    CHECK (body["messages"][0]["content"] == "a dark reese bass");

    test::FakeHttpClient refused ({ 200, R"({"content": [], "stop_reason": "refusal"})" });
    CHECK_THAT (sendPrompt (refused, request ("claude", "k")).error, ContainsSubstring ("declined"));

    test::FakeHttpClient busy (
        { 529, R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}})" });
    CHECK_THAT (sendPrompt (busy, request ("claude", "k")).error,
                ContainsSubstring ("Claude is overloaded") && ContainsSubstring ("Overloaded"));
}

TEST_CASE ("Gemini goes to Google's OpenAI endpoint with a Bearer key", "[agent]")
{
    test::FakeHttpClient http ({ 200, okReply });
    REQUIRE (sendPrompt (http, request ("gemini", "g-test")).ok);

    const auto sent = http.requests();
    CHECK (sent[0].url == "https://generativelanguage.googleapis.com/v1beta/openai/chat/completions");
    const auto auth = std::find_if (sent[0].headers.begin(), sent[0].headers.end(),
                                    [] (const auto& h) { return h.first == "Authorization"; });
    REQUIRE (auth != sent[0].headers.end());
    CHECK (auth->second == "Bearer g-test");
    CHECK (nlohmann::json::parse (sent[0].body)["model"] == "gemini-3.8-flash");
}

TEST_CASE ("a preset that needs a key makes no call without one", "[agent]")
{
    test::FakeHttpClient http ({ 200, okReply });
    const auto result = sendPrompt (http, request ("openrouter"));

    CHECK_FALSE (result.ok);
    CHECK_THAT (result.error, ContainsSubstring ("OPENROUTER_API_KEY"));

    auto canSave = request ("openrouter");
    canSave.connection.canSaveKey = true;
    CHECK_THAT (sendPrompt (http, canSave).error, ContainsSubstring ("press Save"));
    CHECK (http.requests().empty()); // NFR-08: nothing leaves the machine
}

TEST_CASE ("a key goes over https or to this computer, nowhere else (NFR-06)", "[agent]")
{
    const auto sent = [] (std::string url, std::string key = "made-up")
    {
        test::FakeHttpClient http ({ 200, okReply });
        auto r = request (key.empty() ? "ollama" : "openrouter", key);
        r.connection.baseUrl = std::move (url);
        const auto reply = sendPrompt (http, r);
        CHECK (reply.ok == ! http.requests().empty());
        if (! reply.ok)
            CHECK_THAT (reply.error, ContainsSubstring ("was not sent") && ContainsSubstring ("https"));
        return reply.ok;
    };

    for (const auto* url : { "https://example.com/v1", "HTTPS://example.com", "http://localhost:8080/v1",
                             "http://LOCALHOST", "http://127.0.0.1:1234", "http://[::1]:1234/v1" })
    {
        INFO (url);
        CHECK (sent (url));
    }
    for (const auto* url :
         { "http://example.com/v1", "http://localhost.example.com", "http://127.0.0.1.example.com",
           "http://localhost@example.com", "http://localhost:80@example.com/", "http://example.com/localhost",
           "http://example.com#@localhost", "http://[::1].example.com", "ftp://localhost", "example.com", "" })
    {
        INFO (url);
        CHECK_FALSE (sent (url));
    }
    CHECK (sent ("http://192.168.1.5:11434/v1", "")); // Ollama on another computer: there is no key to lose
}

TEST_CASE ("a key that was not read is the turn's one sentence, and an error never quotes it", "[agent]")
{
    test::FakeHttpClient http ({ 401, R"({"error":{"message":"Bad key made-up, made-up!"}})" });
    auto r = request ("openrouter", "made-up");
    r.connection.keyWasSaved = true;
    CHECK (sendPrompt (http, r).error == "OpenRouter refused the API key you saved. (Bad key ***, ***!)");

    r.connection.apiKey.clear();
    r.connection.keyProblem = "The keychain is locked.";
    CHECK (sendPrompt (http, r).error == "The keychain is locked.");
    CHECK (http.requests().size() == 1);
}

TEST_CASE ("each failure is one plain sentence (CHT-05)", "[agent]")
{
    auto failWith = [] (agent::HttpResponse response, std::string_view preset = "openrouter")
    {
        test::FakeHttpClient http (std::move (response));
        return sendPrompt (http, request (preset, "sk-test"));
    };

    CHECK_THAT (failWith ({ 0, {} }, "ollama").error, ContainsSubstring ("Could not reach http://localhost:11434/v1"));
    CHECK_THAT (failWith ({ 0, {}, true }).error, ContainsSubstring ("did not answer within 60 s"));
    CHECK_THAT (failWith ({ 401, R"({"error":{"message":"No auth credentials found"}})" }).error,
                ContainsSubstring ("refused the API key in OPENROUTER_API_KEY")
                    && ContainsSubstring ("No auth credentials found"));
    CHECK_THAT (failWith ({ 429, {} }).error, ContainsSubstring ("rate limiting"));
    CHECK_THAT (failWith ({ 404, R"({"error":{"message":"model 'x' not found"}})" }, "ollama").error,
                ContainsSubstring ("does not know the model qwen2.5:14b"));
    CHECK_THAT (failWith ({ 500, "<html>oops</html>" }).error, ContainsSubstring ("HTTP 500"));
    CHECK_THAT (failWith ({ 200, "not json" }).error, ContainsSubstring ("cannot read"));
}

TEST_CASE ("an empty prompt or no preset makes no call", "[agent]")
{
    test::FakeHttpClient http ({ 200, okReply });
    auto r = request ("ollama");
    r.prompt.clear();
    CHECK_FALSE (sendPrompt (http, r).ok);

    r.connection.preset = nullptr;
    CHECK_FALSE (sendPrompt (http, r).ok);
    CHECK (http.requests().empty());
}
