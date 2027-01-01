#pragma once

#include "synombie/agent/IHttpClient.h"

#include <atomic>

namespace synombie::net
{

/** POST to a server on this computer, at http://127.0.0.1:<port>/<path>, over a plain socket; any other address is
    refused with status 0. The system's HTTP client is not for this: a host's transport rules or a proxy could
    stand in the way of an endpoint that AI apps reach without either. Any thread but the audio or message thread. */
class LocalHttpClient final : public agent::IHttpClient
{
public:
    agent::HttpResponse post (const agent::HttpRequest& request) override;
    void cancel() override { cancelled = true; }

private:
    std::atomic<bool> cancelled { false };
};

} // namespace synombie::net
