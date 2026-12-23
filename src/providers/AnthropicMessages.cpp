#include "synombie/providers/AnthropicMessages.h"

#include "WireJson.h"

#include <cstddef>

namespace synombie::providers::anthropicMessages
{

namespace
{
using wire::Json;

/** The blocks of an assistant message: as they came when it has them, else made from its text and calls. */
Json assistantBlocks (const ChatMessage& message)
{
    if (auto blocks = wire::parse (message.wire); blocks.is_array() && ! blocks.empty())
        return blocks;

    auto blocks = Json::array();
    if (! message.content.empty())
        blocks.push_back ({ { "type", "text" }, { "text", message.content } });
    for (const auto& call : message.toolCalls)
    {
        auto input = wire::parse (call.arguments);
        if (! input.is_object())
            input = Json::object(); // the format takes nothing else; the tool's result says what was wrong
        blocks.push_back (
            { { "type", "tool_use" }, { "id", call.id }, { "name", call.name }, { "input", std::move (input) } });
    }
    return blocks;
}

Json resultBlocks (const ChatMessage& message)
{
    auto blocks = Json::array();
    for (const auto& result : message.toolResults)
        blocks.push_back ({ { "type", "tool_result" },
                            { "tool_use_id", result.id },
                            { "content", result.content },
                            { "is_error", result.isError } });
    return blocks;
}

/** Where the last model to answer starts: after the last fallback block, which marks a declined
    request going on with another model. */
std::size_t startOfAnswer (const Json& content)
{
    std::size_t start = 0;
    for (std::size_t i = 0; i < content.size(); ++i)
        if (wire::stringIn (content[i], "type") == "fallback")
            start = i + 1;
    return start;
}
} // namespace

std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages, int maxTokens,
                          const Toolset& toolset)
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
            list.push_back ({ { "role", "user" }, { "content", resultBlocks (m) } });
        }
        else if (m.role == "assistant" && ! (m.toolCalls.empty() && m.wire.empty()))
        {
            list.push_back ({ { "role", m.role }, { "content", assistantBlocks (m) } });
        }
        else
        {
            list.push_back ({ { "role", m.role }, { "content", m.content } });
        }
    }

    Json body {
        { "model", model }, { "max_tokens", maxTokens }, { "messages", std::move (list) }, { "fallbacks", "default" }
    };
    if (! system.empty())
        body["system"] = system;

    for (const auto& tool : toolset.tools)
        body["tools"].push_back ({ { "name", tool.name },
                                   { "description", tool.description },
                                   { "input_schema", wire::inputSchema (tool, toolset.level) } });

    return wire::dump (body);
}

ChatReply parseResponse (std::string_view body)
{
    ChatReply reply;
    const auto parsed = wire::parse (body);

    if (! parsed.is_object())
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
        reply.inputTokens = wire::countIn (*usage, "input_tokens");
        reply.outputTokens = wire::countIn (*usage, "output_tokens");
    }

    const auto stop = wire::stringIn (parsed, "stop_reason");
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

    const auto answer = startOfAnswer (*content);
    auto echo = Json::array();
    bool anyText = false;

    for (std::size_t i = 0; i < content->size(); ++i)
    {
        const auto& block = (*content)[i];
        const auto type = wire::stringIn (block, "type");

        // Of what a declined model left behind, only the text goes back, and the marks between models.
        if (i >= answer || type == "text" || type == "fallback")
            echo.push_back (block);

        if (type == "text" && block.contains ("text") && block["text"].is_string())
        {
            reply.text += block["text"].get<std::string>();
            anyText = true;
        }
        else if (type == "tool_use" && i >= answer)
        {
            ToolCall call { wire::stringIn (block, "id"), wire::stringIn (block, "name"),
                            wire::argumentsText (block.value ("input", Json())) };
            if (! call.id.empty() && ! call.name.empty())
                reply.toolCalls.push_back (std::move (call));
        }
        // thinking and other blocks are not shown
    }

    if (! reply.toolCalls.empty() && stop != "tool_use")
    {
        reply.toolCalls.clear(); // its input may stop half way
        reply.error = wire::cutOff;
        return reply;
    }

    if (! anyText && reply.toolCalls.empty())
    {
        reply.error = "The provider's reply has no message text.";
        return reply;
    }

    reply.ok = true;
    reply.wire = wire::dump (echo);
    return reply;
}

} // namespace synombie::providers::anthropicMessages
