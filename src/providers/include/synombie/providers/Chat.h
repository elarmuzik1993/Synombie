#pragma once

#include <string>
#include <vector>

namespace synombie::providers
{

/** What both wire formats build requests from and parse replies into (TDD "Agent loop and provider
    adapters"). Plain values; JSON is kept as text, so that no caller needs a JSON library. */

/** A tool as the model is told of it. */
struct ToolDefinition
{
    std::string name;
    std::string description;
    std::string inputSchema; // a JSON Schema object, as text
};

/** One tool the model wants called. */
struct ToolCall
{
    std::string id; // ties the result to the call
    std::string name;
    std::string arguments; // as the model sent them: maybe not valid JSON, which the tool layer reports to it
};

/** What a tool call gave. */
struct ToolCallResult
{
    std::string callId;
    bool isError = false;
    std::string text;
};

/** One message of the conversation. A request must hold a result for every call, in the message
    right after the one that made them. */
struct ChatMessage
{
    std::string role; // system, user, assistant, or tool for the results of the calls before it
    std::string content {};
    std::vector<ToolCallResult> results {}; // role tool: all the results of one reply, in the order of its calls

    /** Role assistant: a reply's ChatReply::toSendBack, sent in place of `content`. Only for the
        provider and model that wrote it. */
    std::string asReceived {};
};

/** A parsed reply: the assistant's text, the tools it wants called, or what went wrong in the
    provider's own words. */
struct ChatReply
{
    bool ok = false;
    std::string text; // may be empty when there are tool calls
    std::string error;
    bool saidNothing = false; // not ok only because the model finished without a word or a call
    int inputTokens = 0;      // from the provider's usage field, when it sends one (EVL-01); cached ones included
    int outputTokens = 0;
    std::vector<ToolCall> toolCalls; // only calls that arrived whole: safe to run

    /** The reply as the provider wants it back while its tool calls are answered: JSON text, with the
        parts models check there (thinking and its signatures) untouched. Set when there are calls. */
    std::string toSendBack;
};

} // namespace synombie::providers
