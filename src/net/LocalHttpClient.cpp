#include "synombie/net/LocalHttpClient.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>
#include <string_view>

namespace synombie::net
{

namespace
{
constexpr std::string_view here = "http://127.0.0.1:";
constexpr std::size_t mostBytes = 1024 * 1024;
} // namespace

agent::HttpResponse LocalHttpClient::post (const agent::HttpRequest& request)
{
    using Clock = std::chrono::steady_clock;
    agent::HttpResponse response;
    const auto slash = request.url.find ('/', here.size());
    if (! request.url.starts_with (here) || slash == std::string::npos)
        return response;
    const auto host = request.url.substr (7, slash - 7);
    const auto port = juce::String (request.url.substr (here.size(), slash - here.size())).getIntValue();

    const auto until = Clock::now() + std::chrono::milliseconds (request.timeoutMs);
    const auto givenUp = [&]
    { return cancelled.load() || (request.cancelled != nullptr && request.cancelled->load()); };

    juce::StreamingSocket socket;
    if (givenUp() || ! socket.connect ("127.0.0.1", port, std::min (request.timeoutMs, 2000)))
        return response;

    auto text = "POST " + request.url.substr (slash) + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n";
    for (const auto& [name, value] : request.headers)
        text += name + ": " + value + "\r\n";
    text += "Content-Length: " + std::to_string (request.body.size()) + "\r\n\r\n" + request.body;
    if (socket.write (text.data(), static_cast<int> (text.size())) != static_cast<int> (text.size()))
        return response;

    std::string answer; // until the server closes, as it was asked to
    for (;;)
    {
        if (givenUp())
            return response;
        if (Clock::now() >= until)
        {
            response.timedOut = true;
            return response;
        }
        const auto ready = socket.waitUntilReady (true, 50);
        if (ready == 0)
            continue;
        char buffer[4096];
        const auto count = ready < 0 ? -1 : socket.read (buffer, sizeof (buffer), false);
        if (count <= 0 || answer.size() > mostBytes)
            break;
        answer.append (buffer, static_cast<std::size_t> (count));
    }

    const auto end = answer.find ("\r\n\r\n");
    if (! answer.starts_with ("HTTP/1.") || end == std::string::npos)
        return response;
    response.status = juce::String (answer.substr (9, 3)).getIntValue();
    response.body = answer.substr (end + 4);
    return response;
}

} // namespace synombie::net
