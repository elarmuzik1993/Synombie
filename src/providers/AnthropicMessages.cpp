#include "synombie/providers/AnthropicMessages.h"

#include <nlohmann/json.hpp>

namespace synombie::providers::anthropicMessages
{

namespace
{
using nlohmann::json;

int count (const json& usage, const char* key)
{
    const auto value = usage.find (key);
    return value != usage.end() && value->is_number_integer() ? value->get<int>() : 0;
}
} // namespace

std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages, int maxTokens)
{
    std::string system;
    auto list = json::array();

    for (const auto& m : messages)
    {
        if (m.role == "system")
        {
            if (! system.empty())
                system += "\n\n";
            system += m.content;
        }
        else
        {
            list.push_back ({ { "role", m.role }, { "content", m.content } });
        }
    }

    json body {
        { "model", model }, { "max_tokens", maxTokens }, { "messages", std::move (list) }, { "fallbacks", "default" }
    };
    if (! system.empty())
        body["system"] = system;

    return body.dump();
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
        const auto message = error->is_object() ? error->find ("message") : error->end();
        reply.error = message != error->end() && message->is_string() ? message->get<std::string>() : error->dump();
        return reply;
    }

    if (const auto usage = parsed.find ("usage"); usage != parsed.end() && usage->is_object())
    {
        reply.inputTokens = count (*usage, "input_tokens");
        reply.outputTokens = count (*usage, "output_tokens");
    }

    if (parsed.value ("stop_reason", json()) == "refusal")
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

    bool anyText = false;
    for (const auto& block : *content)
    {
        if (! block.is_object() || block.value ("type", json()) != "text")
            continue; // thinking and other blocks are not shown

        const auto text = block.find ("text");
        if (text == block.end() || ! text->is_string())
            continue;

        reply.text += text->get<std::string>();
        anyText = true;
    }

    if (! anyText)
    {
        reply.error = "The provider's reply has no message text.";
        return reply;
    }

    reply.ok = true;
    return reply;
}

} // namespace synombie::providers::anthropicMessages
