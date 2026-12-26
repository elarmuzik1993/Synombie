#pragma once

#include "synombie/agent/Connection.h"
#include "synombie/agent/IHttpClient.h"
#include "synombie/providers/Chat.h"

#include <atomic>
#include <span>
#include <string>

namespace synombie::agent
{

/** Why nothing can be sent yet (no provider, no key), as one plain sentence; empty when it can. */
std::string whyNotReady (const Connection& connection);

/** One request and its reply, on whichever wire the preset speaks. When it went wrong the reply is
    not ok and its error is one plain sentence for the user (CHT-05). Blocks on `http`, until
    `cancelled` is set and IHttpClient::cancel() called. */
providers::ChatReply exchange (IHttpClient& http, const Connection& connection,
                               std::span<const providers::ChatMessage> messages,
                               std::span<const providers::ToolDefinition> tools = {},
                               const std::atomic<bool>* cancelled = nullptr);

} // namespace synombie::agent
