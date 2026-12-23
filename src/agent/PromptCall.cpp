#include "synombie/agent/PromptCall.h"

#include "Exchange.h"

#include <array>

namespace synombie::agent
{

PromptResult sendPrompt (IHttpClient& http, const PromptRequest& request)
{
    if (auto problem = whyNotReady (request.connection); ! problem.empty())
        return { false, {}, std::move (problem) };

    if (request.prompt.empty())
        return { false, {}, "Type a prompt first." };

    const std::array messages { providers::ChatMessage { "user", request.prompt } };
    auto reply = exchange (http, request.connection, messages);
    return { reply.ok, std::move (reply.text), std::move (reply.error) };
}

} // namespace synombie::agent
