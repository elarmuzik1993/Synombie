#include "synombie/agent/TurnRecord.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>

namespace synombie::agent
{

namespace
{
using json = nlohmann::json;

bool isLetter (char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool isDigit (char c)
{
    return c >= '0' && c <= '9';
}

bool isWordCharacter (char c)
{
    return isLetter (c) || isDigit (c) || c == '-' || c == '_';
}

bool looksLikeKey (std::string_view word)
{
    constexpr std::array<std::string_view, 5> starts { "sk-", "sk_", "AIza", "gsk_", "xai-" };
    if (word.size() >= 12
        && std::any_of (starts.begin(), starts.end(), [&] (auto start) { return word.starts_with (start); }))
        return true;

    // Model names are long too, but in short pieces: "deepseek-r1-distill-llama-70b-instruct".
    constexpr int longestPiece = 20;
    int length = 0;
    bool letters = false, digits = false;
    for (const char c : word)
    {
        if (! isLetter (c) && ! isDigit (c))
        {
            length = 0;
            letters = digits = false;
            continue;
        }
        ++length;
        letters = letters || isLetter (c);
        digits = digits || isDigit (c);
        if (length >= longestPiece && letters && digits)
            return true;
    }
    return false;
}

std::string_view toString (TurnEnd end)
{
    switch (end)
    {
        case TurnEnd::done:
            return "done";
        case TurnEnd::outOfSteps:
            return "out_of_steps";
        case TurnEnd::outOfToolCalls:
            return "out_of_tool_calls";
        case TurnEnd::outOfTime:
            return "out_of_time";
        case TurnEnd::cancelled:
            return "cancelled";
        case TurnEnd::failed:
            break;
    }
    return "error";
}

std::string_view toString (TurnOutcome outcome)
{
    switch (outcome)
    {
        case TurnOutcome::accepted:
            return "accepted";
        case TurnOutcome::rejected:
            return "rejected";
        case TurnOutcome::unchanged:
            return "unchanged";
        case TurnOutcome::undecided:
            return "undecided";
        case TurnOutcome::cancelled:
            return "cancelled";
        case TurnOutcome::failed:
            break;
    }
    return "error";
}

/** A call's arguments as JSON, or as the text the model sent when they are not. */
json argumentsOf (const TurnResult::Call& call)
{
    const auto text = maskKeys (call.arguments);
    auto parsed = json::parse (text, nullptr, false);
    return parsed.is_discarded() ? json (text) : parsed;
}
} // namespace

std::string maskKeys (std::string_view text)
{
    std::string out;
    out.reserve (text.size());
    for (std::size_t at = 0; at < text.size();)
    {
        auto end = at;
        while (end < text.size() && isWordCharacter (text[end]))
            ++end;
        if (end == at)
        {
            out += text[at++];
            continue;
        }
        const auto word = text.substr (at, end - at);
        out += looksLikeKey (word) ? std::string_view ("***") : word;
        at = end;
    }
    return out;
}

std::string toJsonLine (const TurnRecord& record)
{
    const auto& turn = record.turn;
    auto calls = json::array();
    for (const auto& call : turn.calls)
        calls.push_back (
            json { { "name", maskKeys (call.name) }, { "arguments", argumentsOf (call) }, { "error", call.isError } });

    const json line { { "turn_id", record.turnId },
                      { "session_id", record.sessionId },
                      { "instance_id", record.instanceId },
                      { "time", record.startedAt },
                      { "front_door", "chat" }, // MCP edits belong to no turn
                      { "provider", record.provider },
                      { "model", maskKeys (record.model) },
                      { "prompt", maskKeys (record.prompt) },
                      { "steps", turn.steps },
                      { "tool_calls", turn.calls.size() },
                      { "input_tokens", turn.inputTokens },
                      { "output_tokens", turn.outputTokens },
                      { "duration_ms", turn.duration.count() },
                      { "tools", std::move (calls) },
                      { "ended", toString (turn.end) },
                      { "note", maskKeys (turn.note) },
                      { "result", toString (record.outcome) },
                      { "diff", maskKeys (turn.changes) } };
    return line.dump (-1, ' ', false, json::error_handler_t::replace); // a model may send broken UTF-8
}

} // namespace synombie::agent
