#include "Exchange.h"

#include "synombie/providers/AnthropicMessages.h"
#include "synombie/providers/OpenAiChat.h"

#include <utility>

namespace synombie::agent
{

namespace
{
std::string trimSlash (std::string url)
{
    while (! url.empty() && url.back() == '/')
        url.pop_back();
    return url;
}

/** One plain sentence per failure (CHT-05): no network, bad key, rate limit, unknown model,
    timeout; anything else in the provider's own words. */
std::string describe (const HttpRequest& sent, const HttpResponse& response, const Connection& connection,
                      const std::string& providerError)
{
    const std::string name (connection.preset->name);
    const std::string keyVariable (connection.preset->keyVariable);
    const auto detail = providerError.empty() ? std::string() : " (" + providerError + ")";

    if (response.timedOut)
        return name + " did not answer within " + std::to_string (sent.timeoutMs / 1000) + " s.";
    if (response.status == 0)
        return "Could not reach " + connection.baseUrl + ". Check the network, or that " + name + " is running.";
    if (response.status >= 200 && response.status < 300)
        return name + " sent a reply SYNOMBIE cannot read: " + providerError;
    if (response.status == 401 || response.status == 403)
        return name + " refused the API key" + (keyVariable.empty() ? "" : " in " + keyVariable) + "." + detail;
    if (response.status == 429)
        return name + " is rate limiting: wait a moment and try again." + detail;
    if (response.status == 529)
        return name + " is overloaded: try again in a minute." + detail;
    if (response.status == 404)
        return name + " does not know the model " + connection.model + "." + detail;

    return name + " returned an error (HTTP " + std::to_string (response.status) + ")." + detail;
}
} // namespace

std::string whyNotReady (const Connection& connection)
{
    if (connection.preset == nullptr)
        return "No provider is selected.";

    if (! connection.preset->keyVariable.empty() && connection.apiKey.empty())
        return "Set " + std::string (connection.preset->keyVariable) + " to your API key and restart, to use "
            + std::string (connection.preset->name) + ".";

    return {};
}

providers::ChatReply exchange (IHttpClient& http, const Connection& connection,
                               std::span<const providers::ChatMessage> messages,
                               std::span<const providers::ToolDefinition> tools, const std::atomic<bool>* cancelled)
{
    const bool anthropic = connection.preset->wire == providers::Wire::anthropicMessages;

    HttpRequest post;
    post.headers.emplace_back ("Content-Type", "application/json");
    post.timeoutMs = connection.preset->timeoutSeconds * 1000;
    post.cancelled = cancelled;

    if (anthropic)
    {
        namespace wire = providers::anthropicMessages;
        post.url = trimSlash (connection.baseUrl) + std::string (wire::path);
        if (! connection.apiKey.empty())
            post.headers.emplace_back ("x-api-key", connection.apiKey);
        post.headers.emplace_back ("anthropic-version", std::string (wire::version));
        post.headers.emplace_back ("anthropic-beta", std::string (wire::fallbackBeta));
        post.body = wire::buildRequest (connection.model, messages, tools);
    }
    else
    {
        namespace wire = providers::openAiChat;
        post.url = trimSlash (connection.baseUrl) + std::string (wire::path);
        if (! connection.apiKey.empty())
            post.headers.emplace_back ("Authorization", "Bearer " + connection.apiKey);
        post.body = wire::buildRequest (connection.model, messages, tools);
    }

    const auto response = http.post (post);
    auto reply = anthropic ? providers::anthropicMessages::parseResponse (response.body)
                           : providers::openAiChat::parseResponse (response.body, tools);

    if (response.status >= 200 && response.status < 300 && ! response.timedOut && reply.ok)
        return reply;

    providers::ChatReply failed;
    failed.error = describe (post, response, connection, reply.error);
    failed.inputTokens = reply.inputTokens; // a refused or cut off reply is paid for too
    failed.outputTokens = reply.outputTokens;
    failed.saidNothing = reply.saidNothing && response.status >= 200 && response.status < 300 && ! response.timedOut;
    return failed;
}

} // namespace synombie::agent
