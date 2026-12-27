// The real HTTPS client (net::JuceHttpClient) against a small HTTP server on 127.0.0.1 inside the
// test: what goes on the wire, the body of an error reply, a refused connection, and cancel.
// Loopback only, so it runs in CI and sends nothing off the machine (NFR-08).
#include "synombie/net/JuceHttpClient.h"

#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

using synombie::agent::HttpRequest;
using synombie::net::JuceHttpClient;
using Catch::Matchers::ContainsSubstring;
using namespace std::chrono_literals;

namespace
{
/** Accepts one connection, reads one request and answers with `reply` (or never, if empty). */
class OneShotServer
{
public:
    explicit OneShotServer (std::string replyToSend)
        : reply (std::move (replyToSend))
    {
        REQUIRE (listener.createListener (0, "127.0.0.1"));
        port = listener.getBoundPort();
        thread = std::thread ([this] { serve(); });
    }

    ~OneShotServer()
    {
        stop = true;
        listener.close();
        if (thread.joinable())
            thread.join();
    }

    std::string url() const { return "http://127.0.0.1:" + std::to_string (port) + "/v1/chat/completions"; }

    std::string received()
    {
        const std::scoped_lock lock (mutex);
        return request;
    }

private:
    void serve()
    {
        std::unique_ptr<juce::StreamingSocket> client (listener.waitForNextConnection());
        if (client == nullptr)
            return;

        std::string text;
        char buffer[4096];
        while (! stop)
        {
            if (client->waitUntilReady (true, 50) != 1)
                continue;
            const auto n = client->read (buffer, sizeof (buffer), false);
            if (n <= 0)
                break;
            text.append (buffer, static_cast<size_t> (n));

            const auto headerEnd = text.find ("\r\n\r\n");
            if (headerEnd == std::string::npos)
                continue;
            const auto lengthAt = juce::String (text.substr (0, headerEnd)).toLowerCase().indexOf ("content-length:");
            const auto length =
                lengthAt < 0 ? 0 : juce::String (text.substr (static_cast<size_t> (lengthAt) + 15)).getIntValue();
            if (text.size() >= headerEnd + 4 + static_cast<size_t> (length))
                break;
        }

        {
            const std::scoped_lock lock (mutex);
            request = text;
        }

        if (reply.empty())
        {
            while (! stop) // a provider that never answers
                std::this_thread::sleep_for (10ms);
            return;
        }

        client->write (reply.data(), static_cast<int> (reply.size()));
    }

    std::string reply;
    juce::StreamingSocket listener;
    int port = 0;
    std::atomic<bool> stop { false };
    std::mutex mutex;
    std::string request;
    std::thread thread;
};

std::string httpReply (int status, const std::string& reason, const std::string& body)
{
    return "HTTP/1.1 " + std::to_string (status) + " " + reason
        + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + std::to_string (body.size())
        + "\r\n\r\n" + body;
}

HttpRequest requestTo (const std::string& url)
{
    HttpRequest r;
    r.url = url;
    r.headers = { { "Content-Type", "application/json" }, { "Authorization", "Bearer sk-test" } };
    r.body = R"({"model":"qwen2.5:14b","messages":[{"role":"user","content":"hi"}],"stream":false})";
    r.timeoutMs = 10000;
    return r;
}
} // namespace

TEST_CASE ("a POST carries the body and headers, and the reply comes back", "[net]")
{
    const std::string body = R"({"choices":[{"message":{"content":"ready"}}]})";
    OneShotServer server (httpReply (200, "OK", body));
    JuceHttpClient client;

    const auto response = client.post (requestTo (server.url()));

    CHECK (response.status == 200);
    CHECK (response.body == body);
    CHECK_FALSE (response.timedOut);

    const auto sent = server.received();
    CHECK_THAT (sent, ContainsSubstring ("POST /v1/chat/completions"));
    CHECK_THAT (sent, ContainsSubstring ("Authorization: Bearer sk-test"));
    CHECK_THAT (sent, ContainsSubstring ("Content-Type: application/json"));
    CHECK_THAT (sent, ContainsSubstring (R"("content":"hi")"));
}

TEST_CASE ("an error reply keeps its status and body, which carries the provider's message", "[net]")
{
    const std::string body = R"({"error":{"message":"model 'x' not found"}})";
    OneShotServer server (httpReply (404, "Not Found", body));
    JuceHttpClient client;

    const auto response = client.post (requestTo (server.url()));
    CHECK (response.status == 404);
    CHECK (response.body == body);
}

TEST_CASE ("a redirect is not followed: the key would go along to wherever it points (NFR-06)", "[net]")
{
    OneShotServer elsewhere (httpReply (200, "OK", "{}"));
    OneShotServer server ("HTTP/1.1 307 Temporary Redirect\r\nLocation: " + elsewhere.url()
                          + "\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
    JuceHttpClient client;

    CHECK (client.post (requestTo (server.url())).status == 307);
    CHECK (elsewhere.received().empty());
}

TEST_CASE ("nothing listening is status 0, not a timeout", "[net]")
{
    int port = 0;
    {
        juce::StreamingSocket probe; // a port that was free a moment ago
        REQUIRE (probe.createListener (0, "127.0.0.1"));
        port = probe.getBoundPort();
    }

    JuceHttpClient client;
    const auto response =
        client.post (requestTo ("http://127.0.0.1:" + std::to_string (port) + "/v1/chat/completions"));
    CHECK (response.status == 0);
    CHECK_FALSE (response.timedOut);
}

TEST_CASE ("cancel ends a call to a provider that never answers", "[net]")
{
    OneShotServer server ({}); // reads the request, never replies
    JuceHttpClient client;

    std::thread canceller (
        [&client]
        {
            std::this_thread::sleep_for (300ms);
            client.cancel();
        });

    const auto started = std::chrono::steady_clock::now();
    const auto response = client.post (requestTo (server.url()));
    const auto took = std::chrono::steady_clock::now() - started;
    canceller.join();

    CHECK (response.status == 0);
    CHECK_FALSE (response.timedOut);
    CHECK (took < 5s); // not the 10 s timeout
}

TEST_CASE ("a request whose caller has already cancelled is never sent", "[net]")
{
    // The moment between two requests of a chat turn: cancel() finds none in progress to end.
    OneShotServer server (httpReply (200, "OK", "{}"));
    JuceHttpClient client;
    const std::atomic<bool> cancelled { true };
    client.cancel();

    auto request = requestTo (server.url());
    request.cancelled = &cancelled;
    CHECK (client.post (request).status == 0);
    CHECK (server.received().empty());
}
