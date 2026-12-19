#include "synombie/agent/PromptCall.h"

#include "synombie/providers/OpenAiChat.h"

#include <array>

namespace synombie::agent
{

namespace
{
PromptResult failure (std::string message)
{
    return { false, {}, std::move (message) };
}

std::string trimSlash (std::string url)
{
    while (! url.empty() && url.back() == '/')
        url.pop_back();
    return url;
}

/** One plain sentence per failure (CHT-05): no network, bad key, rate limit, unknown model,
    timeout; anything else in the provider's own words. */
PromptResult describe (const HttpRequest& sent, const HttpResponse& response, const PromptRequest& request,
                       const providers::ChatReply& reply)
{
    const std::string name (request.preset->name);
    const std::string keyVariable (request.preset->keyVariable);
    const auto detail = reply.error.empty() ? std::string() : " (" + reply.error + ")";

    if (response.timedOut)
        return failure (name + " did not answer within " + std::to_string (sent.timeoutMs / 1000) + " s.");
    if (response.status == 0)
        return failure ("Could not reach " + request.baseUrl + ". Check the network, or that " + name + " is running.");
    if (response.status == 401 || response.status == 403)
        return failure (name + " refused the API key" + (keyVariable.empty() ? "" : " in " + keyVariable) + "."
                        + detail);
    if (response.status == 429)
        return failure (name + " is rate limiting: wait a moment and try again." + detail);
    if (response.status == 404)
        return failure (name + " does not know the model " + request.model + "." + detail);

    return failure (name + " returned an error (HTTP " + std::to_string (response.status) + ")." + detail);
}
} // namespace

PromptResult sendPrompt (IHttpClient& http, const PromptRequest& request)
{
    if (request.preset == nullptr)
        return failure ("No provider is selected.");

    if (! request.preset->keyVariable.empty() && request.apiKey.empty())
        return failure ("Set " + std::string (request.preset->keyVariable) + " to your API key and restart, to use "
                        + std::string (request.preset->name) + ".");

    if (request.prompt.empty())
        return failure ("Type a prompt first.");

    const std::array messages { providers::ChatMessage { "user", request.prompt } };

    HttpRequest post;
    post.url = trimSlash (request.baseUrl) + std::string (providers::openAiChat::path);
    post.headers.emplace_back ("Content-Type", "application/json");
    if (! request.apiKey.empty())
        post.headers.emplace_back ("Authorization", "Bearer " + request.apiKey);
    post.body = providers::openAiChat::buildRequest (request.model, messages);
    post.timeoutMs = request.preset->timeoutSeconds * 1000;

    const auto response = http.post (post);
    const auto reply = providers::openAiChat::parseResponse (response.body);

    if (response.status >= 200 && response.status < 300 && ! response.timedOut && reply.ok)
        return { true, reply.text, {} };

    if (response.status >= 200 && response.status < 300 && ! response.timedOut)
        return failure (std::string (request.preset->name) + " sent a reply SYNOMBIE cannot read: " + reply.error);

    return describe (post, response, request, reply);
}

} // namespace synombie::agent
