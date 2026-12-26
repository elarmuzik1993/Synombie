#pragma once

#include <atomic>
#include <string>
#include <utility>
#include <vector>

namespace synombie::agent
{

struct HttpRequest
{
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers; // may hold an API key: never log them
    std::string body;
    int timeoutMs = 60000; // per request; the preset sets it (TDD: 60 s for hosted providers)

    /** The caller's own cancel flag, if it has one: once set, the request is not sent. Set it before
        cancel(), and no moment between two requests is missed. */
    const std::atomic<bool>* cancelled = nullptr;
};

struct HttpResponse
{
    int status = 0; // 0: no connection was made (no network, refused, cancelled)
    std::string body;
    bool timedOut = false;
};

/** HTTPS POST, the one way `agent` reaches the network (docs/ARCHITECTURE.md: contracts). `net`
    implements it (net::JuceHttpClient); tests use a fake. post() blocks and runs on the chat worker,
    never the audio or message thread (CHT-03). cancel() may be called from any thread: a post()
    in progress returns as soon as it can, with status 0. */
class IHttpClient
{
public:
    virtual ~IHttpClient() = default;

    virtual HttpResponse post (const HttpRequest& request) = 0;
    virtual void cancel() = 0;
};

} // namespace synombie::agent
