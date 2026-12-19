#pragma once

#include <span>
#include <string>
#include <string_view>

namespace synombie::providers
{

struct ChatMessage
{
    std::string role; // system, user or assistant
    std::string content;
};

/** A parsed reply: the assistant's text, or what went wrong in the provider's own words. */
struct ChatReply
{
    bool ok = false;
    std::string text;
    std::string error;
    int inputTokens = 0; // from the provider's usage field, when it sends one (EVL-01)
    int outputTokens = 0;
};

/** The OpenAI Chat Completions wire format, used by OpenRouter, Ollama, LM Studio and Gemini's
    OpenAI endpoint (TDD "Agent loop and provider adapters"). Pure functions: no network, so
    they are tested with recorded replies (PRV-01). Any thread. */
namespace openAiChat
{
/** Appended to a preset's base URL. */
inline constexpr std::string_view path = "/chat/completions";

/** The request body: the model, the messages, and stream off (PRV-03: tool steps never stream). */
std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages);

/** The reply body, as the provider sent it: the first choice's message text, or the error the
    provider gave ({"error": {"message": ...}}), or a parse failure. */
ChatReply parseResponse (std::string_view body);
} // namespace openAiChat

} // namespace synombie::providers
