#include "synombie/providers/AnthropicMessages.h"

#include "WireJson.h"

#include <cstddef>
#include <utility>

namespace synombie::providers::anthropicMessages
{

namespace
{
using wire::Json;

/** The results of one reply's calls: a single user message holds them all. */
Json resultsMessage (const ChatMessage& message)
{
    auto blocks = Json::array();
    for (const auto& result : message.results)
    {
        Json block { { "type", "tool_result" }, { "tool_use_id", result.callId }, { "content", result.text } };
        if (result.isError)
            block["is_error"] = true;
        blocks.push_back (std::move (block));
    }
    return { { "role", "user" }, { "content", std::move (blocks) } };
}

/** Where the model that finished the reply took over: the last fallback block, or 0. */
std::size_t lastFallback (const Json& content)
{
    std::size_t last = 0;
    for (std::size_t i = 0; i < content.size(); ++i)
        if (wire::text (content[i], "type") == "fallback")
            last = i;
    return last;
}
} // namespace

std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages,
                          std::span<const ToolDefinition> tools, int maxTokens)
{
    std::string system;
    auto list = Json::array();

    for (const auto& m : messages)
    {
        if (m.role == "system")
        {
            if (! system.empty())
                system += "\n\n";
            system += m.content;
        }
        else if (m.role == "tool")
        {
            list.push_back (resultsMessage (m));
        }
        else
        {
            auto received = Json::parse (m.asReceived, nullptr, false);
            list.push_back (
                { { "role", m.role }, { "content", received.is_array() ? std::move (received) : Json (m.content) } });
        }
    }

    Json body {
        { "model", model }, { "max_tokens", maxTokens }, { "messages", std::move (list) }, { "fallbacks", "default" }
    };
    if (! system.empty())
        body["system"] = system;
    if (! tools.empty())
    {
        auto offered = Json::array();
        for (const auto& tool : tools)
            offered.push_back ({ { "name", tool.name },
                                 { "description", tool.description },
                                 { "input_schema", wire::schemaOf (tool.inputSchema) } });
        body["tools"] = std::move (offered);
        body["cache_control"] = { { "type", "ephemeral" } };
    }

    return wire::dump (body);
}

ChatReply parseResponse (std::string_view body)
{
    ChatReply reply;
    const auto parsed = Json::parse (body, nullptr, false); // no exceptions: a bad body is a value

    if (parsed.is_discarded() || ! parsed.is_object())
    {
        reply.error = "The provider's reply is not JSON.";
        return reply;
    }

    if (const auto error = parsed.find ("error"); error != parsed.end() && ! error->is_null())
    {
        reply.error = wire::errorText (*error);
        return reply;
    }

    if (const auto usage = parsed.find ("usage"); usage != parsed.end() && usage->is_object())
    {
        // This format counts what the cache served or stored apart from the rest.
        reply.inputTokens = wire::count (*usage, "input_tokens") + wire::count (*usage, "cache_read_input_tokens")
            + wire::count (*usage, "cache_creation_input_tokens");
        reply.outputTokens = wire::count (*usage, "output_tokens");
    }

    const auto stop = wire::text (parsed, "stop_reason");
    if (stop == "refusal")
    {
        reply.error = "The model declined this request.";
        return reply;
    }

    const auto content = parsed.find ("content");
    if (content == parsed.end() || ! content->is_array())
    {
        reply.error = "The provider's reply has no content.";
        return reply;
    }

    // Goes back as it came, but for what a model that was then replaced left besides its text: its
    // thinking and calls are refused there. The fallback block itself must stay in its place.
    const auto takeOver = lastFallback (*content);
    auto toSendBack = Json::array();
    for (std::size_t i = 0; i < content->size(); ++i)
    {
        const auto& block = (*content)[i];
        const auto type = wire::text (block, "type");
        if (i < takeOver && type != "text" && type != "fallback")
            continue;

        toSendBack.push_back (block);
        if (type == "text")
            reply.text += wire::text (block, "text");
        if (type != "tool_use")
            continue; // thinking and other blocks are not shown

        const auto input = block.find ("input");
        ToolCall call { wire::text (block, "id"), wire::text (block, "name"),
                        input != block.end() ? wire::dump (*input) : std::string ("{}") };
        if (call.id.empty() || call.name.empty())
        {
            reply.toolCalls.clear();
            reply.error = "The provider's reply has a tool call without an id or a name.";
            return reply;
        }
        reply.toolCalls.push_back (std::move (call));
    }

    // Any other reason to stop can leave a call half written, and half a call can still be valid JSON.
    if (! reply.toolCalls.empty() && stop != "tool_use")
    {
        reply.toolCalls.clear();
        reply.error = "The reply was cut off in the middle of a tool call.";
        return reply;
    }

    if (reply.toolCalls.empty() && reply.text.empty())
    {
        reply.saidNothing = stop == "end_turn";
        reply.error = stop == "max_tokens" ? "The model ran out of room before it answered."
                                           : "The provider's reply has no message text.";
        return reply;
    }

    if (! reply.toolCalls.empty())
        reply.toSendBack = wire::dump (toSendBack);
    reply.ok = true;
    return reply;
}

} // namespace synombie::providers::anthropicMessages
