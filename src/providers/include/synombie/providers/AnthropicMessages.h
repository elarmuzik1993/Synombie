#pragma once

#include "synombie/providers/Chat.h"

#include <span>
#include <string>
#include <string_view>

namespace synombie::providers
{

/** Anthropic's Messages wire format, used by the Claude preset (RDD PRV-01; TDD "Agent loop and
    provider adapters"). Pure functions, tested with replies in the documented shapes. Any thread. */
namespace anthropicMessages
{
/** Appended to a preset's base URL. */
inline constexpr std::string_view path = "/messages";

/** Sent as the anthropic-version header. */
inline constexpr std::string_view version = "2026-10-21";

/** Sent as the anthropic-beta header: lets the server retry a refused request on another model. */
inline constexpr std::string_view fallbackBeta = "server-side-fallback-2026-07-01";

/** The request body: the model, max_tokens, the messages, the tools, and server-side fallbacks on.
    System messages go to the top-level system field, which is where this format takes them. With
    tools it also turns on prompt caching: a turn sends the same start again at every step. */
std::string buildRequest (std::string_view model, std::span<const ChatMessage> messages,
                          std::span<const ToolDefinition> tools = {}, int maxTokens = 16000);

/** The reply body: the text blocks joined and the tool calls, or the error the provider gave
    ({"type": "error", "error": {"message": ...}}), or a refusal, a reply cut off in a tool call, or a
    parse failure. When another model took over part way (fallbacks), the calls before that are left
    out, as they must not run. */
ChatReply parseResponse (std::string_view body);
} // namespace anthropicMessages

} // namespace synombie::providers
