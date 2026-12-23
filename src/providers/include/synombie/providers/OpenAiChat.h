#pragma once

#include "synombie/providers/Chat.h"

#include <span>
#include <string>
#include <string_view>

namespace synombie::providers
{

/** The OpenAI Chat Completions wire format, used by OpenRouter, Ollama, LM Studio and Gemini's
    OpenAI endpoint (TDD "Agent loop and provider adapters"). Pure functions: no network, so
    they are tested with recorded replies (PRV-01). Any thread. */
namespace openAiChat
{
/** Appended to a preset's base URL. */
inline constexpr std::string_view path = "/chat/completions";

/** The request body: the model, the messages, the tools if any, and stream off (PRV-03: tool steps
    never stream). A failed tool's result starts with "ERROR: ", since this format has no flag for it. */
std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages, const Toolset& toolset = {});

/** The reply body, as the provider sent it: the first choice's text and tool calls, or the error
    the provider gave ({"error": {"message": ...}}), or a parse failure. With `toolsOffered`, a call
    that a small local model printed as fenced JSON text is recovered (PRV-05). */
ChatReply parseResponse (std::string_view body, bool toolsOffered = false);
} // namespace openAiChat

} // namespace synombie::providers
