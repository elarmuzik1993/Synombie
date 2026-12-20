// The M0 MCP spike (RDD MCP-01, MCP-06, NFR-07): the JSON-RPC protocol on its own, the HTTP
// endpoint on 127.0.0.1 with its security checks, and set_params turning real host parameters.
// Loopback only, so it runs in CI.
#include "synombie/engine/McpTools.h"
#include "synombie/engine/Parameters.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/net/McpProtocol.h"
#include "synombie/net/McpServer.h"
#include "synombie/schema/Schema.h"

#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

using namespace synombie;
using Catch::Matchers::ContainsSubstring;
using json = nlohmann::json;

namespace
{
// Ports for tests: away from the plugin's 47800 to 47809, so a running SYNOMBIE does not interfere.
constexpr int testFirstPort = 47900;
constexpr int testLastPort = 47919;

class FakeTools final : public net::IMcpTools
{
public:
    std::string instructions() const override { return "Use set_params."; }

    std::vector<net::McpTool> list() const override
    {
        return { { "set_params", "Set parameters.", R"({"type":"object"})" } };
    }

    net::McpToolResult call (const std::string& name, const std::string& arguments) override
    {
        lastArguments = arguments;
        return { false, "called " + name };
    }

    std::string lastArguments;
};

json reply (const net::McpReply& r)
{
    REQUIRE (r.status == 200);
    return json::parse (r.body);
}

std::string rpc (const char* method, json params = json::object(), int id = 1)
{
    return json { { "jsonrpc", "2.0" }, { "id", id }, { "method", method }, { "params", std::move (params) } }.dump();
}

/** Sends `head` (request line and headers, no blank line) with `body` and reads until the server
    closes: the whole response, status line included, or a line saying what failed. No Catch2
    assertions, so it may run on a thread of its own: callers check what it returns. */
std::string sendRaw (int port, const std::string& head, const std::string& body = {})
{
    juce::StreamingSocket socket;
    if (! socket.connect ("127.0.0.1", port, 2000))
        return "no connection";
    const auto text = head + "Content-Length: " + std::to_string (body.size()) + "\r\n\r\n" + body;
    if (socket.write (text.data(), static_cast<int> (text.size())) != static_cast<int> (text.size()))
        return "short write";

    std::string response;
    char buffer[4096];
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    while (std::chrono::steady_clock::now() < until)
    {
        if (socket.waitUntilReady (true, 50) != 1)
            continue;
        const auto n = socket.read (buffer, sizeof (buffer), false);
        if (n <= 0)
            break;
        response.append (buffer, static_cast<size_t> (n));
    }
    return response;
}

std::string post (int port, const std::string& token, const std::string& body, const std::string& extraHeaders = {})
{
    return sendRaw (port,
                    "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string (port)
                        + "\r\nContent-Type: application/json\r\nAccept: application/json, text/event-stream\r\n"
                        + (token.empty() ? "" : "Authorization: Bearer " + token + "\r\n") + extraHeaders,
                    body);
}

std::string bodyOf (const std::string& response)
{
    return response.substr (response.find ("\r\n\r\n") + 4);
}

float valueOf (engine::SynthProcessor& p, std::string_view id)
{
    auto* parameter = p.getState().getParameter (engine::params::idFor (id).getParamID());
    REQUIRE (parameter != nullptr);
    return parameter->convertFrom0to1 (parameter->getValue());
}

/** Runs `tools.call` on another thread, as the MCP worker does, pumping the message loop here. */
net::McpToolResult callFromWorker (net::IMcpTools& tools, const std::string& arguments)
{
    net::McpToolResult result;
    std::atomic<bool> done { false };
    std::thread worker (
        [&]
        {
            result = tools.call ("set_params", arguments);
            done = true;
        });
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    while (! done && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    worker.join();
    return result;
}
} // namespace

TEST_CASE ("initialize answers with the client's version when known, and the instructions", "[mcp]")
{
    FakeTools tools;

    const auto known =
        reply (net::handleMcpMessage (rpc ("initialize", { { "protocolVersion", "2025-03-26" } }), tools, "0.1.0"));
    CHECK (known["id"] == 1);
    CHECK (known["result"]["protocolVersion"] == "2025-03-26");
    CHECK (known["result"]["serverInfo"]["name"] == "synombie");
    CHECK (known["result"]["serverInfo"]["version"] == "0.1.0");
    CHECK (known["result"]["instructions"] == "Use set_params.");
    CHECK (known["result"]["capabilities"].contains ("tools"));

    const auto unknown =
        reply (net::handleMcpMessage (rpc ("initialize", { { "protocolVersion", "1999-01-01" } }), tools, "0.1.0"));
    CHECK (unknown["result"]["protocolVersion"] == std::string (net::mcpProtocolVersions.front()));
}

TEST_CASE ("tools/list and tools/call reach the tools; errors are JSON-RPC errors", "[mcp]")
{
    FakeTools tools;

    const auto listed = reply (net::handleMcpMessage (rpc ("tools/list"), tools, "0"));
    REQUIRE (listed["result"]["tools"].size() == 1);
    CHECK (listed["result"]["tools"][0]["name"] == "set_params");
    CHECK (listed["result"]["tools"][0]["inputSchema"]["type"] == "object");

    const auto called = reply (net::handleMcpMessage (
        rpc ("tools/call", { { "name", "set_params" }, { "arguments", { { "changes", json::array() } } } }, 7), tools,
        "0"));
    CHECK (called["id"] == 7);
    CHECK (called["result"]["isError"] == false);
    CHECK (called["result"]["content"][0]["text"] == "called set_params");
    CHECK (json::parse (tools.lastArguments)["changes"].is_array());

    CHECK (reply (net::handleMcpMessage (rpc ("tools/call", { { "name", "nope" } }), tools, "0"))["error"]["code"]
           == -32602);
    CHECK (reply (net::handleMcpMessage (rpc ("resources/list"), tools, "0"))["error"]["code"] == -32601);
    CHECK (reply (net::handleMcpMessage ("{not json", tools, "0"))["error"]["code"] == -32700);
    CHECK (reply (net::handleMcpMessage ("[]", tools, "0"))["error"]["code"] == -32600);
    CHECK (reply (net::handleMcpMessage (rpc ("ping"), tools, "0"))["result"].empty());
}

TEST_CASE ("notifications and client responses get 202 and no body", "[mcp]")
{
    FakeTools tools;
    const auto notified =
        net::handleMcpMessage (R"({"jsonrpc":"2.0","method":"notifications/initialized"})", tools, "0");
    CHECK (notified.status == 202);
    CHECK (notified.body.empty());
    CHECK (net::handleMcpMessage (R"({"jsonrpc":"2.0","id":3,"result":{}})", tools, "0").status == 202);
}

TEST_CASE ("The endpoint serves MCP on 127.0.0.1 and refuses what NFR-07 refuses", "[mcp][net]")
{
    FakeTools tools;
    net::McpServer server (tools, "0.1.0");
    const auto token = net::McpServer::makeToken();
    CHECK (token.size() == 64);
    CHECK (token != net::McpServer::makeToken());

    REQUIRE (server.start (token, testFirstPort, testLastPort));
    const auto port = server.getPort();
    REQUIRE (server.isRunning());

    const auto good = post (port, token, rpc ("initialize", { { "protocolVersion", "2025-06-18" } }));
    CHECK_THAT (good, ContainsSubstring ("HTTP/1.1 200"));
    CHECK_THAT (good, ContainsSubstring ("application/json"));
    CHECK (json::parse (bodyOf (good))["result"]["serverInfo"]["name"] == "synombie");

    CHECK_THAT (post (port, token, R"({"jsonrpc":"2.0","method":"notifications/initialized"})"),
                ContainsSubstring ("HTTP/1.1 202"));

    SECTION ("no token or a wrong one")
    {
        CHECK_THAT (post (port, {}, rpc ("tools/list")), ContainsSubstring ("HTTP/1.1 401"));
        CHECK_THAT (post (port, std::string (token.size(), '0'), rpc ("tools/list")),
                    ContainsSubstring ("HTTP/1.1 401"));
    }
    SECTION ("a web page, or a name that resolves here (DNS rebinding)")
    {
        CHECK_THAT (post (port, token, rpc ("tools/list"), "Origin: https://evil.example\r\n"),
                    ContainsSubstring ("HTTP/1.1 403"));
        CHECK_THAT (post (port, token, rpc ("tools/list"), "Origin: null\r\n"), ContainsSubstring ("HTTP/1.1 403"));
        CHECK_THAT (post (port, token, rpc ("tools/list"), "Origin: http://localhost:3000\r\n"),
                    ContainsSubstring ("HTTP/1.1 200"));
        CHECK_THAT (sendRaw (port,
                             "POST /mcp HTTP/1.1\r\nHost: evil.example\r\nAuthorization: Bearer " + token + "\r\n",
                             rpc ("tools/list")),
                    ContainsSubstring ("HTTP/1.1 403"));
    }
    SECTION ("other paths and methods")
    {
        CHECK_THAT (sendRaw (port, "GET /mcp HTTP/1.1\r\nHost: localhost\r\nAuthorization: Bearer " + token + "\r\n"),
                    ContainsSubstring ("HTTP/1.1 405"));
        CHECK_THAT (sendRaw (port, "POST /other HTTP/1.1\r\nHost: localhost\r\nAuthorization: Bearer " + token + "\r\n",
                             rpc ("tools/list")),
                    ContainsSubstring ("HTTP/1.1 404"));
    }
    SECTION ("a second server takes the next free port")
    {
        net::McpServer second (tools, "0.1.0");
        REQUIRE (second.start (token, port, testLastPort));
        CHECK (second.getPort() > port);
    }

    const auto started = std::chrono::steady_clock::now();
    server.stop();
    CHECK (std::chrono::steady_clock::now() - started < std::chrono::seconds (2));
    CHECK_FALSE (server.isRunning());
}

TEST_CASE ("set_params turns host parameters: all or none, clamped and reported", "[mcp][engine]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());

    const auto list = tools.list();
    REQUIRE (list.size() == 1);
    CHECK (json::parse (list[0].inputSchema)["required"][0] == "changes");
    CHECK_THAT (tools.instructions(), ContainsSubstring ("master.volume_db"));

    SECTION ("a change from the MCP worker lands on the message thread")
    {
        const auto result = callFromWorker (tools, R"({"changes":[{"id":"master.volume_db","value":-12}]})");
        INFO (result.text);
        REQUIRE_FALSE (result.isError);
        CHECK_THAT (valueOf (p, "master.volume_db"), Catch::Matchers::WithinAbs (-12.0, 0.01));
        CHECK (json::parse (result.text)["applied"][0]["id"] == "master.volume_db");
    }
    SECTION ("out of range is clamped with a warning")
    {
        const auto* spec = schema::find ("master.volume_db");
        REQUIRE (spec != nullptr);
        const auto result = callFromWorker (tools, R"({"changes":[{"id":"master.volume_db","value":1000}]})");
        REQUIRE_FALSE (result.isError);
        CHECK_THAT (valueOf (p, "master.volume_db"), Catch::Matchers::WithinAbs (spec->maximum, 0.01));
        CHECK_THAT (json::parse (result.text)["warnings"][0].get<std::string>(), ContainsSubstring ("out of range"));
    }
    SECTION ("one bad change applies none")
    {
        const auto before = valueOf (p, "master.volume_db");
        const auto result = callFromWorker (
            tools, R"({"changes":[{"id":"master.volume_db","value":-20},{"id":"filter.no_such","value":1}]})");
        CHECK (result.isError);
        CHECK_THAT (result.text, ContainsSubstring ("No changes applied"));
        CHECK_THAT (result.text, ContainsSubstring ("filter.no_such"));
        CHECK_THAT (valueOf (p, "master.volume_db"), Catch::Matchers::WithinAbs (before, 0.001));
    }
    SECTION ("an enum takes its option by name")
    {
        for (const auto& spec : schema::parameters())
        {
            if (spec.kind != schema::Kind::choice || spec.options.size() < 2)
                continue;
            const auto option = std::string (spec.options.back());
            const auto result = callFromWorker (
                tools,
                json { { "changes", json::array ({ { { "id", std::string (spec.id) }, { "value", option } } }) } }
                    .dump());
            INFO (result.text);
            REQUIRE_FALSE (result.isError);
            CHECK_THAT (valueOf (p, spec.id),
                        Catch::Matchers::WithinAbs (static_cast<double> (spec.options.size() - 1), 0.001));
            break;
        }
    }
    SECTION ("after shutdown a call returns at once and changes nothing")
    {
        // The message thread is busy (here: not pumping), as it is while it stops the server.
        tools.shutdown();
        const auto before = valueOf (p, "master.volume_db");
        net::McpToolResult result;
        const auto started = std::chrono::steady_clock::now();
        std::thread worker (
            [&] { result = tools.call ("set_params", R"({"changes":[{"id":"master.volume_db","value":-30}]})"); });
        worker.join();
        CHECK (std::chrono::steady_clock::now() - started < std::chrono::seconds (1));
        CHECK (result.isError);
        CHECK_THAT (result.text, ContainsSubstring ("closing"));

        juce::MessageManager::getInstance()->runDispatchLoopUntil (20); // the posted change runs now: dropped
        CHECK_THAT (valueOf (p, "master.volume_db"), Catch::Matchers::WithinAbs (before, 0.001));
    }
}

TEST_CASE ("The processor's endpoint is off until started, and closes cleanly", "[mcp][engine]")
{
    auto p = std::make_unique<engine::SynthProcessor>();
    CHECK_FALSE (p->getMcpServer().isRunning()); // MCP-06

    if (! p->startMcp())
        SKIP ("ports 47800 to 47809 are all taken here");
    const auto port = p->getMcpServer().getPort();
    const auto token = p->getMcpToken().toStdString();
    CHECK (token.size() >= 16);

    // A real call through the socket, the worker and the message thread.
    std::string response; // written by the client thread, read here only after `done`
    std::atomic<bool> done { false };
    std::thread client (
        [&]
        {
            response = post (
                port, token,
                rpc ("tools/call",
                     { { "name", "set_params" },
                       { "arguments",
                         { { "changes", json::array ({ { { "id", "master.volume_db" }, { "value", -6 } } }) } } } }));
            done = true;
        });
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    while (! done && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    client.join();

    INFO (response);
    CHECK_THAT (response, ContainsSubstring ("HTTP/1.1 200"));
    CHECK (json::parse (bodyOf (response))["result"]["isError"] == false);
    CHECK_THAT (valueOf (*p, "master.volume_db"), Catch::Matchers::WithinAbs (-6.0, 0.01));

    p->stopMcp();
    CHECK_FALSE (p->getMcpServer().isRunning());
    REQUIRE (p->startMcp()); // starts again after a stop
    p.reset();               // and the destructor stops it
}
