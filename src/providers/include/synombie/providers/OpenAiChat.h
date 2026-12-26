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

/** The request body: the model, the messages, the tools, and stream off (PRV-03: tool steps never
    stream). This format has no flag for a failed tool: its result starts with "ERROR: ". */
std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages,
                          std::span<const ToolDefinition> tools = {});

/** The reply body, as the provider sent it: the first choice's text and tool calls, or the error the
    provider gave ({"error": {"message": ...}}), or a parse failure.

    Small local models sometimes print a call as text. When there is no real call, JSON that names
    one of `tools`, in a code fence, in <tool_call> tags or as the whole text, is taken as one and
    leaves the text (PRV-05). */
ChatReply parseResponse (std::string_view body, std::span<const ToolDefinition> tools = {});
} // namespace openAiChat

} // namespace synombie::providers
