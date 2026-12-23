#include "synombie/providers/OpenAiChat.h"

#include "WireJson.h"

#include <cstddef>
#include <functional>

namespace synombie::providers::openAiChat
{

namespace
{
using wire::Json;

Json callJson (const ToolCall& call)
{
    return { { "id", call.id },
             { "type", "function" },
             { "function", { { "name", call.name }, { "arguments", call.arguments } } } };
}

Json assistantMessage (const ChatMessage& message)
{
    if (auto sent = wire::parse (message.wire); sent.is_object())
        return sent;

    Json out { { "role", "assistant" }, { "content", message.content } };
    if (message.toolCalls.empty())
        return out;

    if (message.content.empty())
        out["content"] = nullptr;
    for (const auto& call : message.toolCalls)
        out["tool_calls"].push_back (callJson (call));
    return out;
}

/** The parts of a reply's message that go back: not every server takes the others it sends. The
    calls keep all they came with, such as Gemini's thought signature. */
Json messageToReturn (const Json& message, const Json& calls)
{
    Json out { { "role", "assistant" }, { "content", message.value ("content", Json()) } };
    for (const auto* key : { "reasoning_details", "extra_content" }) // OpenRouter's, Gemini's
        if (const auto part = message.find (key); part != message.end() && ! part->is_null())
            out[key] = *part;
    if (! calls.empty())
        out["tool_calls"] = calls;
    return out;
}

/** An id for a call that came without one: the same reply always gets the same. */
std::string madeUpId (std::string_view body, std::size_t index)
{
    return "call_" + std::to_string (std::hash<std::string_view> {}(body)) + "_" + std::to_string (index);
}

/** Moves the calls printed as ```json {"name": ..., "arguments": {...}} ``` from the text to the calls. */
void recoverPrintedCalls (ChatReply& reply, std::string_view body)
{
    constexpr std::string_view fence = "```";
    constexpr const char* space = " \t\r\n";
    std::string rest;
    std::size_t at = 0;

    for (;;)
    {
        const auto open = reply.text.find (fence, at);
        const auto close = open == std::string::npos ? open : reply.text.find (fence, open + fence.size());
        if (close == std::string::npos)
            break;

        auto inside = std::string_view (reply.text).substr (open + fence.size(), close - open - fence.size());
        if (inside.starts_with ("json"))
            inside.remove_prefix (4);

        const auto printed = wire::parse (inside);
        const auto name = wire::stringIn (printed, "name");
        const auto* key = printed.is_object() && printed.contains ("arguments") ? "arguments" : "parameters";
        const auto end = close + fence.size();

        if (! name.empty() && printed.contains (key))
        {
            reply.toolCalls.push_back (
                { madeUpId (body, reply.toolCalls.size()), name, wire::argumentsText (printed[key]) });
            rest += reply.text.substr (at, open - at);
        }
        else
        {
            rest += reply.text.substr (at, end - at);
        }
        at = end;
    }

    if (reply.toolCalls.empty())
        return;

    rest += reply.text.substr (at);
    const auto first = rest.find_first_not_of (space);
    reply.text = first == std::string::npos ? "" : rest.substr (first, rest.find_last_not_of (space) - first + 1);
}
} // namespace

std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages, const Toolset& toolset)
{
    auto list = Json::array();
    for (const auto& m : messages)
    {
        if (m.role == "tool")
            for (const auto& result : m.toolResults)
                list.push_back ({ { "role", "tool" },
                                  { "tool_call_id", result.id },
                                  { "content", (result.isError ? "ERROR: " : "") + result.content } });
        else if (m.role == "assistant")
            list.push_back (assistantMessage (m));
        else
            list.push_back ({ { "role", m.role }, { "content", m.content } });
    }

    Json body { { "model", model }, { "messages", std::move (list) }, { "stream", false } };
    for (const auto& tool : toolset.tools)
        body["tools"].push_back ({ { "type", "function" },
                                   { "function",
                                     { { "name", tool.name },
                                       { "description", tool.description },
                                       { "parameters", wire::inputSchema (tool, toolset.level) } } } });
    if (! toolset.tools.empty())
        body["tool_choice"] = "auto";

    return wire::dump (body);
}

ChatReply parseResponse (std::string_view body, bool toolsOffered)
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
        reply.inputTokens = wire::countIn (*usage, "prompt_tokens");
        reply.outputTokens = wire::countIn (*usage, "completion_tokens");
    }

    const auto choices = parsed.find ("choices");
    if (choices == parsed.end() || ! choices->is_array() || choices->empty() || ! choices->front().is_object())
    {
        reply.error = "The provider's reply has no choices.";
        return reply;
    }

    const auto& choice = choices->front();
    const auto message = choice.value ("message", Json::object());
    const bool hasText = message.is_object() && message.contains ("content") && message["content"].is_string();
    if (hasText)
        reply.text = message["content"].get<std::string>();

    auto calls = message.is_object() ? message.value ("tool_calls", Json()) : Json();
    if (! calls.is_array())
        calls = Json::array();
    for (auto& call : calls)
    {
        const auto function = call.is_object() ? call.value ("function", Json()) : Json();
        if (! function.is_object())
        {
            reply.error = "The provider's reply has a tool call that cannot be read.";
            reply.toolCalls.clear();
            return reply;
        }
        if (wire::stringIn (call, "id").empty())
            call["id"] = madeUpId (body, reply.toolCalls.size());
        // A name that is missing stays empty: the tool layer tells the model.
        reply.toolCalls.push_back ({ wire::stringIn (call, "id"), wire::stringIn (function, "name"),
                                     wire::argumentsText (function.value ("arguments", Json())) });
    }

    if (! reply.toolCalls.empty() && wire::stringIn (choice, "finish_reason") == "length")
    {
        reply.toolCalls.clear(); // the last one's arguments stop half way
        reply.error = wire::cutOff;
        return reply;
    }

    if (! hasText && reply.toolCalls.empty())
    {
        reply.error = "The provider's reply has no message text.";
        return reply;
    }

    reply.ok = true;
    if (toolsOffered && reply.toolCalls.empty())
        recoverPrintedCalls (reply, body);
    if (calls.empty() && ! reply.toolCalls.empty())
        return reply; // recovered: goes back as the calls it meant

    reply.wire = wire::dump (messageToReturn (message, calls));
    return reply;
}

} // namespace synombie::providers::openAiChat
