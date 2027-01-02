#pragma once

#include "synombie/net/IMcpTools.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace synombie::net
{

/** The local MCP endpoint (RDD MCP-01, TDD "Local MCP endpoint"): Streamable HTTP at
    http://127.0.0.1:<port>/mcp, JSON replies only, one connection at a time on its own thread.
    Off until start() (MCP-06).

    Security (NFR-07): listens on 127.0.0.1 only; refuses a Host that is not this machine (DNS
    rebinding), any Origin that is not localhost (a web page) and any request without
    `Authorization: Bearer <token>` or, when it has no such header, the token in its address (readTarget).

    It knows nothing of instances: engine::McpHub owns the one of the process and hands calls on (MCP-03). */
class McpServer final : private juce::Thread
{
public:
    static constexpr int firstPort = 47800;
    static constexpr int lastPort = 47809;

    McpServer (IMcpTools& toolsToServe, std::string serverVersion);
    ~McpServer() override;

    /** The token a request must show. Asked on the server's thread for each one, so a new token counts at once;
        while it is empty every request is refused. */
    using Token = std::function<std::string()>;

    /** Listens on the first free port from `from` to `to`; false if none is free. Message thread. */
    bool start (Token expectedToken, int from = firstPort, int to = lastPort);

    /** Stops listening and waits for the worker. A call in progress is dropped. Message thread. */
    void stop();

    bool isRunning() const noexcept { return port.load() != 0; }

    /** The port in use, or 0 when stopped. */
    int getPort() const noexcept { return port.load(); }

private:
    void run() override;
    void serve (juce::StreamingSocket& client);

    IMcpTools& tools;
    const std::string version;
    Token token; // set before the worker starts, read only by it
    std::unique_ptr<juce::StreamingSocket> listener;
    std::atomic<int> port { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpServer)
};

} // namespace synombie::net
