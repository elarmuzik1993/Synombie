#include "synombie/net/McpServer.h"

#include "synombie/net/McpProtocol.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace synombie::net
{

namespace
{
constexpr size_t maxHeaderBytes = 16 * 1024;
constexpr size_t maxBodyBytes = 1024 * 1024;
constexpr auto requestDeadline = std::chrono::seconds (10);

struct Request
{
    std::string method, path;
    std::vector<std::pair<std::string, std::string>> headers; // names in lower case
    std::string body;

    std::optional<std::string> header (std::string_view lowerName) const
    {
        for (const auto& [name, value] : headers)
            if (name == lowerName)
                return value;
        return std::nullopt;
    }
};

std::string lower (std::string text)
{
    for (auto& c : text)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char> (c - 'A' + 'a');
    return text;
}

std::string trim (std::string_view text)
{
    const auto first = text.find_first_not_of (" \t");
    if (first == std::string_view::npos)
        return {};
    return std::string (text.substr (first, text.find_last_not_of (" \t") - first + 1));
}

/** Headers and request line; false when they are malformed. */
bool parseHead (std::string_view head, Request& request)
{
    auto lineEnd = head.find ("\r\n");
    const auto requestLine = head.substr (0, lineEnd);
    const auto firstSpace = requestLine.find (' ');
    const auto secondSpace = requestLine.find (' ', firstSpace + 1);
    if (firstSpace == std::string_view::npos || secondSpace == std::string_view::npos)
        return false;
    request.method = std::string (requestLine.substr (0, firstSpace));
    request.path = std::string (requestLine.substr (firstSpace + 1, secondSpace - firstSpace - 1));

    while (lineEnd != std::string_view::npos)
    {
        const auto start = lineEnd + 2;
        lineEnd = head.find ("\r\n", start);
        const auto line =
            head.substr (start, lineEnd == std::string_view::npos ? std::string_view::npos : lineEnd - start);
        if (line.empty())
            continue;
        const auto colon = line.find (':');
        if (colon == std::string_view::npos)
            return false;
        request.headers.emplace_back (lower (std::string (line.substr (0, colon))), trim (line.substr (colon + 1)));
    }
    return true;
}

/** The host part of `Host` or of an Origin's authority, without the port. */
std::string hostOnly (std::string_view authority)
{
    if (authority.starts_with ("["))
        return std::string (authority.substr (0, authority.find (']') + 1));
    return std::string (authority.substr (0, authority.find (':')));
}

bool isLoopbackHost (const std::string& host)
{
    const auto name = lower (host);
    return name == "127.0.0.1" || name == "localhost" || name == "[::1]";
}

/** A page in a browser sends Origin; agents do not, or send a localhost one (NFR-07). */
bool originAllowed (const std::optional<std::string>& origin)
{
    if (! origin.has_value())
        return true;
    const auto schemeEnd = origin->find ("://");
    if (schemeEnd == std::string::npos)
        return false; // "null" included: a sandboxed page or a file
    const auto scheme = lower (origin->substr (0, schemeEnd));
    if (scheme != "http" && scheme != "https")
        return false;
    const auto authority = std::string_view (*origin).substr (schemeEnd + 3);
    return isLoopbackHost (hostOnly (authority.substr (0, authority.find ('/'))));
}

/** Same length and bytes, in time that does not depend on where they differ. */
bool sameSecret (std::string_view given, std::string_view expected)
{
    if (given.size() != expected.size())
        return false;
    unsigned difference = 0;
    for (size_t i = 0; i < given.size(); ++i)
        difference |=
            static_cast<unsigned> (static_cast<unsigned char> (given[i]) ^ static_cast<unsigned char> (expected[i]));
    return difference == 0;
}

std::string_view reason (int status)
{
    switch (status)
    {
        case 200:
            return "OK";
        case 202:
            return "Accepted";
        case 400:
            return "Bad Request";
        case 401:
            return "Unauthorized";
        case 403:
            return "Forbidden";
        case 404:
            return "Not Found";
        case 405:
            return "Method Not Allowed";
        case 411:
            return "Length Required";
        case 413:
            return "Content Too Large";
        default:
            return "Error";
    }
}

void respond (juce::StreamingSocket& client, int status, const std::string& body, std::string_view extraHeaders = {})
{
    std::string text = "HTTP/1.1 " + std::to_string (status) + " " + std::string (reason (status)) + "\r\n";
    if (! body.empty())
        text += std::string ("Content-Type: ") + (status == 200 ? "application/json" : "text/plain; charset=utf-8")
            + "\r\n";
    text += "Content-Length: " + std::to_string (body.size()) + "\r\nConnection: close\r\n";
    text += extraHeaders;
    text += "\r\n" + body;

    const auto* data = text.data();
    auto left = static_cast<int> (text.size());
    while (left > 0)
    {
        const auto sent = client.write (data, left);
        if (sent <= 0)
            return;
        data += sent;
        left -= sent;
    }
}
} // namespace

McpServer::McpServer (IMcpTools& toolsToServe, std::string serverVersion)
    : juce::Thread ("SYNOMBIE MCP"),
      tools (toolsToServe),
      version (std::move (serverVersion))
{
}

McpServer::~McpServer()
{
    stop();
}

bool McpServer::start (std::string bearerToken, int from, int to)
{
    if (isRunning())
        return true;

    auto socket = std::make_unique<juce::StreamingSocket>();
    for (int candidate = from; candidate <= to; ++candidate)
    {
        if (socket->createListener (candidate, "127.0.0.1")) // loopback only (NFR-07)
        {
            token = std::move (bearerToken);
            listener = std::move (socket);
            port = candidate;
            return startThread();
        }
    }
    return false;
}

void McpServer::stop()
{
    signalThreadShouldExit();
    if (listener != nullptr)
        listener->close(); // wakes the worker out of accept
    stopThread (5000);
    listener.reset();
    port = 0;
}

std::string McpServer::makeToken()
{
    std::random_device source; // the OS's random source on Windows, macOS and Linux
    static constexpr char digits[] = "0123456789abcdef";
    std::string text;
    for (int word = 0; word < 8; ++word) // 8 x 4 bytes
    {
        auto bits = static_cast<std::uint32_t> (source());
        for (int nibble = 0; nibble < 8; ++nibble, bits >>= 4)
            text += digits[bits & 0xfu];
    }
    return text;
}

void McpServer::run()
{
    while (! threadShouldExit())
    {
        std::unique_ptr<juce::StreamingSocket> client (listener->waitForNextConnection());
        if (client == nullptr)
        {
            if (! threadShouldExit())
                wait (50); // a failed accept: do not spin
            continue;
        }
        serve (*client);
    }
}

void McpServer::serve (juce::StreamingSocket& client)
{
    const auto deadline = std::chrono::steady_clock::now() + requestDeadline;
    std::string received;
    Request request;
    size_t headEnd = std::string::npos;
    size_t length = 0;
    char buffer[4096];

    for (;;)
    {
        if (threadShouldExit() || std::chrono::steady_clock::now() > deadline)
            return;
        if (client.waitUntilReady (true, 50) != 1)
            continue;
        const auto n = client.read (buffer, sizeof (buffer), false);
        if (n <= 0)
            return;
        received.append (buffer, static_cast<size_t> (n));

        if (headEnd == std::string::npos)
        {
            headEnd = received.find ("\r\n\r\n");
            if (headEnd == std::string::npos)
            {
                if (received.size() > maxHeaderBytes)
                    return respond (client, 413, "Headers too large.\n");
                continue;
            }
            if (! parseHead (std::string_view (received).substr (0, headEnd), request))
                return respond (client, 400, "Malformed request.\n");
            if (request.header ("transfer-encoding").has_value())
                return respond (client, 411, "Send a Content-Length.\n");
            const auto declared = request.header ("content-length").value_or ("0");
            length = static_cast<size_t> (std::strtoull (declared.c_str(), nullptr, 10));
            if (length > maxBodyBytes)
                return respond (client, 413, "Request too large.\n");
        }

        if (received.size() >= headEnd + 4 + length)
            break;
    }
    request.body = received.substr (headEnd + 4, length);

    // Security first, before the path says anything about what is served (NFR-07).
    const auto host = request.header ("host");
    if (! host.has_value() || ! isLoopbackHost (hostOnly (*host)))
        return respond (client, 403, "Only local requests are served.\n");
    if (! originAllowed (request.header ("origin")))
        return respond (client, 403, "Requests from web pages are refused.\n");

    const auto authorization = request.header ("authorization").value_or ("");
    const std::string_view bearer = "Bearer ";
    if (! authorization.starts_with (bearer)
        || ! sameSecret (std::string_view (authorization).substr (bearer.size()), token))
        return respond (client, 401, "Missing or wrong token.\n", "WWW-Authenticate: Bearer\r\n");

    if (request.path != "/mcp")
        return respond (client, 404, "The MCP endpoint is /mcp.\n");
    if (request.method != "POST") // no server push: GET has no stream to open (Streamable HTTP)
        return respond (client, 405, "POST JSON-RPC messages to /mcp.\n", "Allow: POST\r\n");

    const auto reply = handleMcpMessage (request.body, tools, version);
    respond (client, reply.status, reply.body);
}

} // namespace synombie::net
