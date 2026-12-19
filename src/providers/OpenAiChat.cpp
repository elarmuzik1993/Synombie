#include "synombie/providers/OpenAiChat.h"

#include <nlohmann/json.hpp>

namespace synombie::providers::openAiChat
{

namespace
{
using nlohmann::json;

/** An error object's message: OpenAI and OpenRouter send {"error": {"message": ...}}, some
    servers a plain string. */
std::string errorText (const json& error)
{
    if (error.is_string())
        return error.get<std::string>();

    if (error.is_object())
    {
        const auto message = error.find ("message");
        if (message != error.end() && message->is_string())
            return message->get<std::string>();
    }

    return error.dump();
}

int count (const json& usage, const char* key)
{
    const auto value = usage.find (key);
    return value != usage.end() && value->is_number_integer() ? value->get<int>() : 0;
}
} // namespace

std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages)
{
    auto list = json::array();
    for (const auto& m : messages)
        list.push_back ({ { "role", m.role }, { "content", m.content } });

    return json { { "model", model }, { "messages", std::move (list) }, { "stream", false } }.dump();
}

ChatReply parseResponse (std::string_view body)
{
    ChatReply reply;
    const auto parsed = json::parse (body, nullptr, false); // no exceptions: a bad body is a value

    if (parsed.is_discarded() || ! parsed.is_object())
    {
        reply.error = "The provider's reply is not JSON.";
        return reply;
    }

    if (const auto error = parsed.find ("error"); error != parsed.end() && ! error->is_null())
    {
        reply.error = errorText (*error);
        return reply;
    }

    if (const auto usage = parsed.find ("usage"); usage != parsed.end() && usage->is_object())
    {
        reply.inputTokens = count (*usage, "prompt_tokens");
        reply.outputTokens = count (*usage, "completion_tokens");
    }

    const auto choices = parsed.find ("choices");
    if (choices == parsed.end() || ! choices->is_array() || choices->empty())
    {
        reply.error = "The provider's reply has no choices.";
        return reply;
    }

    const auto& message = choices->front().value ("message", json::object());
    const auto content = message.find ("content");

    if (content == message.end() || ! content->is_string())
    {
        reply.error = "The provider's reply has no message text.";
        return reply;
    }

    reply.ok = true;
    reply.text = content->get<std::string>();
    return reply;
}

} // namespace synombie::providers::openAiChat
