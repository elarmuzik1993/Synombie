#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace synombie::providers
{

/** A tool the model may call: its input schema is JSON Schema text. */
struct ToolDefinition
{
    std::string name;
    std::string description;
    std::string inputSchema;
};

/** How much JSON Schema a provider takes (PRV-04): all of it, or `basic`, without union types. */
enum class SchemaLevel
{
    full,
    basic
};

/** The tools a request offers. Views the definitions, which must outlive the call. */
struct Toolset
{
    std::span<const ToolDefinition> tools {};
    SchemaLevel level = SchemaLevel::full;
};

/** A call the model made. `arguments` is JSON text, and not always valid: the tool layer says so
    to the model, which then tries again. */
struct ToolCall
{
    std::string id;
    std::string name;
    std::string arguments;
};

/** What a call returned, answering the ToolCall with this id. */
struct ToolResult
{
    std::string id;
    std::string content;
    bool isError = false;
};

/** One message of a conversation, the same for both wire formats. */
struct ChatMessage
{
    std::string role;    // system, user, assistant, or tool
    std::string content; // unused by role tool

    std::vector<ToolCall> toolCalls {};     // role assistant
    std::vector<ToolResult> toolResults {}; // role tool: every result of the calls just before

    /** Role assistant: ChatReply::wire, sent back in place of content and toolCalls. Clear it once
        an earlier message was dropped or changed, or the provider is another: the reasoning in it is
        valid only after the messages that produced it. */
    std::string wire {};
};

/** A parsed reply: the assistant's text and tool calls, or what went wrong, in the provider's own
    words where it gave any. */
struct ChatReply
{
    bool ok = false;
    std::string text;
    std::string error;
    int inputTokens = 0; // from the provider's usage field, when it sends one (EVL-01)
    int outputTokens = 0;

    std::vector<ToolCall> toolCalls {}; // run them all, then answer in one role tool message

    /** The reply as the provider wants it back in the next request, with the signed reasoning that
        Claude, Gemini and OpenRouter expect beside tool calls. Opaque JSON; empty when `text` and
        `toolCalls` say it all. */
    std::string wire {};
};

} // namespace synombie::providers
