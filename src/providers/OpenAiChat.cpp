#include "synombie/providers/OpenAiChat.h"

#include "WireJson.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <utility>

namespace synombie::providers::openAiChat
{

namespace
{
using wire::Json;

std::string_view trimmed (std::string_view s)
{
    constexpr std::string_view space = " \t\r\n";
    const auto first = s.find_first_not_of (space);
    return first == std::string_view::npos ? std::string_view()
                                           : s.substr (first, s.find_last_not_of (space) - first + 1);
}

/** Arguments as this format sends them, text; some servers send the object itself. */
std::string argumentsText (const Json& holder, const char* key)
{
    const auto arguments = holder.find (key);
    if (arguments == holder.end() || arguments->is_null())
        return "{}";
    return arguments->is_string() ? arguments->get<std::string>() : wire::dump (*arguments);
}

/** An id for a call that came without one. With the name in it, a server that finds a result's tool
    by its id finds the right one even if a later step reuses the id. */
std::string madeUpId (const std::string& name, std::size_t index)
{
    return "call_" + name + "_" + std::to_string (index);
}

/** The call a piece of text spells out, if it is one to a tool on offer. */
std::optional<ToolCall> callIn (std::string_view text, std::span<const ToolDefinition> tools)
{
    const auto spelled = Json::parse (trimmed (text), nullptr, false);
    if (! spelled.is_object())
        return {};
    const auto name = wire::text (spelled, "name");
    const auto* key = spelled.contains ("arguments") ? "arguments" : "parameters";
    if (! spelled.contains (key)
        || std::none_of (tools.begin(), tools.end(), [&] (const ToolDefinition& t) { return t.name == name; }))
        return {};
    return ToolCall { {}, name, argumentsText (spelled, key) };
}

/** Takes the calls printed in `text` out of it (PRV-05). */
std::vector<ToolCall> takePrintedCalls (std::string& text, std::span<const ToolDefinition> tools)
{
    if (auto whole = callIn (text, tools))
    {
        text.clear();
        return { std::move (*whole) };
    }

    struct Marks
    {
        std::string_view open, close;
    };
    constexpr std::array marks { Marks { "```", "```" }, Marks { "<tool_call>", "</tool_call>" } };

    std::vector<ToolCall> calls;
    for (const auto& mark : marks)
    {
        std::size_t at = 0;
        while ((at = text.find (mark.open, at)) != std::string::npos)
        {
            const auto start = at + mark.open.size();
            const auto end = text.find (mark.close, start);
            if (end == std::string::npos)
                break;
            const auto after = end + mark.close.size();
            const auto inside = std::string_view (text).substr (start, end - start);
            const auto brace = inside.find ('{'); // past a fence's "json"
            auto call = brace == std::string_view::npos ? std::nullopt : callIn (inside.substr (brace), tools);
            if (! call)
            {
                at = after;
                continue;
            }
            calls.push_back (std::move (*call));
            text.erase (at, after - at);
        }
    }
    if (! calls.empty())
        text = std::string (trimmed (text));
    return calls;
}

Json nativeCall (const ToolCall& call)
{
    return { { "id", call.id },
             { "type", "function" },
             { "function", { { "name", call.name }, { "arguments", call.arguments } } } };
}
} // namespace

std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages,
                          std::span<const ToolDefinition> tools)
{
    auto list = Json::array();
    for (const auto& m : messages)
    {
        if (m.role == "tool")
        {
            for (const auto& result : m.results)
                list.push_back ({ { "role", "tool" },
                                  { "tool_call_id", result.callId },
                                  { "content", (result.isError ? "ERROR: " : "") + result.text } });
            continue;
        }
        auto received = Json::parse (m.asReceived, nullptr, false);
        list.push_back (received.is_object() ? std::move (received)
                                             : Json { { "role", m.role }, { "content", m.content } });
    }

    Json body { { "model", model }, { "messages", std::move (list) }, { "stream", false } };
    if (! tools.empty())
    {
        auto offered = Json::array();
        for (const auto& tool : tools)
            offered.push_back ({ { "type", "function" },
                                 { "function",
                                   { { "name", tool.name },
                                     { "description", tool.description },
                                     { "parameters", wire::schemaOf (tool.inputSchema) } } } });
        body["tools"] = std::move (offered);
    }
    return wire::dump (body);
}

ChatReply parseResponse (std::string_view body, std::span<const ToolDefinition> tools)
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
        reply.inputTokens = wire::count (*usage, "prompt_tokens");
        reply.outputTokens = wire::count (*usage, "completion_tokens");
    }

    const auto choices = parsed.find ("choices");
    if (choices == parsed.end() || ! choices->is_array() || choices->empty())
    {
        reply.error = "The provider's reply has no choices.";
        return reply;
    }

    const auto& choice = choices->front();
    const auto found = choice.is_object() ? choice.find ("message") : choice.end();
    const auto message = choice.is_object() && found != choice.end() ? *found : Json::object();
    reply.text = wire::text (message, "content");

    // Each call goes back whole, fields this format does not define included: a provider may keep a
    // signature there that it wants to see again. Only what the format needs is put right.
    auto calls = Json::array();
    if (const auto sent = message.is_object() ? message.find ("tool_calls") : message.end();
        message.is_object() && sent != message.end() && sent->is_array())
        for (auto call : *sent)
        {
            const auto function = call.is_object() ? call.find ("function") : call.end();
            const auto name =
                call.is_object() && function != call.end() ? wire::text (*function, "name") : std::string();
            if (name.empty())
            {
                reply.toolCalls.clear();
                reply.error = "The provider's reply has a tool call without a name.";
                return reply;
            }
            auto id = wire::text (call, "id");
            if (id.empty())
                id = madeUpId (name, calls.size());
            const auto arguments = argumentsText (*function, "arguments");
            (*function)["arguments"] = arguments;
            call["id"] = id;
            call["type"] = "function";
            reply.toolCalls.push_back ({ id, name, arguments });
            calls.push_back (std::move (call));
        }

    // A call cut off at the token limit can still be valid JSON: it must not run.
    const auto cutOff = wire::text (choice, "finish_reason") == "length";
    if (cutOff && ! reply.toolCalls.empty())
    {
        reply.toolCalls.clear();
        reply.error = "The reply was cut off in the middle of a tool call.";
        return reply;
    }

    if (reply.toolCalls.empty() && ! tools.empty() && ! cutOff)
    {
        reply.toolCalls = takePrintedCalls (reply.text, tools);
        for (auto& call : reply.toolCalls)
        {
            call.id = madeUpId (call.name, calls.size());
            calls.push_back (nativeCall (call));
        }
    }

    if (reply.toolCalls.empty() && reply.text.empty())
    {
        reply.saidNothing = wire::text (choice, "finish_reason") == "stop";
        reply.error =
            cutOff ? "The model ran out of room before it answered." : "The provider's reply has no message text.";
        return reply;
    }

    if (! reply.toolCalls.empty())
    {
        Json back { { "role", "assistant" },
                    { "content", reply.text.empty() ? Json (nullptr) : Json (reply.text) },
                    { "tool_calls", std::move (calls) } };
        // OpenRouter: the thinking behind the calls, which the model checks at the next step.
        if (const auto thinking = message.find ("reasoning_details"); thinking != message.end())
            back["reasoning_details"] = *thinking;
        reply.toSendBack = wire::dump (back);
    }
    reply.ok = true;
    return reply;
}

} // namespace synombie::providers::openAiChat
