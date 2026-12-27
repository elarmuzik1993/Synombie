#include "synombie/agent/ChatSession.h"

#include "Exchange.h"

#include "synombie/tools/Arguments.h"

#include <algorithm>
#include <utility>

namespace synombie::agent
{

namespace
{
constexpr std::size_t labelCharacters = 48; // of the prompt, as the undo step's name

/** The first `count` characters of UTF-8 text, none cut in half. */
std::string firstCharacters (const std::string& text, std::size_t count)
{
    std::size_t at = 0;
    for (; at < text.size(); ++at)
        if ((static_cast<unsigned char> (text[at]) & 0xc0) != 0x80 && count-- == 0)
            break;
    return text.substr (0, at);
}

std::vector<providers::ToolDefinition> definitions (const std::vector<tools::Tool>& offered)
{
    std::vector<providers::ToolDefinition> out;
    for (const auto& tool : offered)
        out.push_back ({ tool.name, tool.description, tool.inputSchema.dump() });
    return out;
}

/** Runs one call; whatever is wrong with it is a result the model can read and correct. */
tools::ToolResult runCall (IToolHost& host, const std::vector<tools::Tool>& offered, const providers::ToolCall& call)
{
    const auto isIt = [&call] (const tools::Tool& tool) { return tool.name == call.name; };
    const auto* tool = std::any_of (offered.begin(), offered.end(), isIt) ? tools::findTool (call.name) : nullptr;
    if (tool == nullptr)
    {
        std::string names;
        for (const auto& t : offered)
            names += (names.empty() ? "" : ", ") + t.name;
        return { true, "There is no tool " + call.name + ". The tools are: " + names + "." };
    }

    // Against the tool's own schema, also when the model was sent the basic one (PRV-04).
    const auto arguments = tools::parseArguments (*tool, call.arguments);
    return arguments.ok() ? host.call (*tool, arguments.values) : tools::ToolResult { true, arguments.error };
}

std::string noteFor (TurnEnd end, const Budgets& budgets)
{
    switch (end)
    {
        case TurnEnd::outOfSteps:
            return "Stopped after " + std::to_string (budgets.steps) + " steps, the most one message may take.";
        case TurnEnd::outOfToolCalls:
            return "Stopped after " + std::to_string (budgets.toolCalls)
                + " tool calls, the most one message may make.";
        case TurnEnd::outOfTime:
            return "Stopped after " + std::to_string (budgets.time.count() / 1000)
                + " s, the longest one message may take.";
        case TurnEnd::cancelled:
            return "Cancelled.";
        case TurnEnd::done:
        case TurnEnd::failed:
            break;
    }
    return {};
}
} // namespace

ChatSession::ChatSession (IHttpClient& httpClient, IToolHost& toolHost, const IClock& clockToUse)
    : http (httpClient),
      host (toolHost),
      clock (clockToUse)
{
}

TurnResult ChatSession::run (const Connection& connection, const std::string& prompt,
                             const std::atomic<bool>& cancelled, tools::SchemaLevel schemaLevel, const Budgets& budgets,
                             const std::string& background)
{
    TurnResult result;
    result.note = prompt.empty() ? "Type a prompt first."
        : cancelled.load()       ? std::string() // before its key was read, perhaps: the loop ends it
                                 : whyNotReady (connection);
    if (! result.note.empty())
        return result;

    const auto started = clock.now();
    const auto offered = tools::toolsFor (tools::Client::chat, schemaLevel);
    const auto toolDefinitions = definitions (offered);
    auto sentPrompt = withNews (prompt);

    std::vector<providers::ChatMessage> messages { { "system", tools::instructions() } };
    for (const auto& turn : turns)
    {
        messages.push_back ({ "user", turn.prompt });
        messages.push_back ({ "assistant", turn.reply });
    }
    messages.push_back ({ "user", background + sentPrompt });

    host.beginTurn (firstCharacters (prompt, labelCharacters));

    bool overCalls = false; // the model has been told that its tool calls are used up
    const auto finish = [&] (TurnEnd end)
    {
        result.end = end;
        if (end != TurnEnd::failed)
            result.note = noteFor (end, budgets);
    };

    for (;;)
    {
        if (cancelled)
        {
            finish (TurnEnd::cancelled);
            break;
        }
        if (result.steps >= budgets.steps)
        {
            finish (TurnEnd::outOfSteps);
            break;
        }
        if (clock.now() - started >= budgets.time)
        {
            finish (TurnEnd::outOfTime);
            break;
        }

        auto reply = exchange (http, connection, messages, toolDefinitions, &cancelled);
        ++result.steps;
        result.inputTokens += reply.inputTokens;
        result.outputTokens += reply.outputTokens;

        if (cancelled) // before the reply is judged: a request cut short looks like no network
        {
            finish (TurnEnd::cancelled);
            break;
        }

        // Nothing to add once its tools have run is an answer; as a first reply it is a fault.
        if (! reply.ok && ! (reply.saidNothing && ! result.calls.empty()))
        {
            result.note = std::move (reply.error);
            finish (TurnEnd::failed);
            break;
        }

        if (! reply.text.empty())
            result.text = std::move (reply.text);

        if (reply.toolCalls.empty())
        {
            finish (TurnEnd::done);
            break;
        }
        if (overCalls)
        {
            finish (TurnEnd::outOfToolCalls);
            break;
        }

        providers::ChatMessage asked { "assistant" };
        asked.asReceived = std::move (reply.toSendBack);
        messages.push_back (std::move (asked));

        providers::ChatMessage answers { "tool" };
        for (const auto& call : reply.toolCalls)
        {
            if (cancelled)
                break; // the check above ends the turn: these messages are never sent

            tools::ToolResult given;
            if (static_cast<int> (result.calls.size()) >= budgets.toolCalls)
            {
                overCalls = true;
                given = { true, "The tool calls for this message are used up. Tell the user what you did, and stop." };
            }
            else
            {
                given = runCall (host, offered, call);
                result.calls.push_back ({ call.name, call.arguments, given.isError });
            }
            answers.results.push_back ({ call.id, given.isError, std::move (given.text) });
        }
        messages.push_back (std::move (answers));
    }

    if (result.end == TurnEnd::failed)
        host.rejectTurn();
    else
        result.changes = host.changes();
    result.duration = clock.now() - started;

    if (result.end != TurnEnd::failed) // a failed turn left nothing behind: the user sends it again
        remember (std::move (sentPrompt), result);
    return result;
}

void ChatSession::decided (bool accepted)
{
    if (! turns.empty())
        turns.back().decision = accepted ? Decision::accepted : Decision::rejected;
}

void ChatSession::undone (const std::string& changes)
{
    newsSince.push_back ("The user then undid a turn they had accepted, so the patch no longer has: " + changes + ".");
}

void ChatSession::loaded (const std::string& sound)
{
    newsSince.push_back ("The user then loaded " + sound + ", which replaced the whole patch.");
}

void ChatSession::loadUndone (const std::string& sound)
{
    newsSince.push_back ("The user then took back loading " + sound + ".");
}

std::string ChatSession::withNews (const std::string& prompt) const
{
    std::vector<std::string> news;
    if (! turns.empty() && ! turns.back().changes.empty())
    {
        news.push_back ("Your last turn changed: " + turns.back().changes + ".");
        switch (turns.back().decision)
        {
            case Decision::open:
                news.push_back ("The user has not accepted or rejected it yet.");
                break;
            case Decision::accepted:
                news.push_back ("The user accepted it.");
                break;
            case Decision::rejected:
                news.push_back ("The user rejected it: the patch is as it was before that turn.");
                break;
        }
    }
    news.insert (news.end(), newsSince.begin(), newsSince.end());
    if (news.empty())
        return prompt;

    std::string sent = "[";
    for (const auto& sentence : news)
        sent += (sent.size() > 1 ? " " : "") + sentence;
    return sent + "]\n\n" + prompt;
}

void ChatSession::remember (std::string sentPrompt, const TurnResult& result)
{
    // Every message needs some text, also when the turn stopped before the model said anything.
    auto reply = ! result.text.empty() ? result.text : ! result.note.empty() ? result.note : std::string ("Done.");
    turns.push_back ({ std::move (sentPrompt), std::move (reply), result.changes });
    newsSince.clear(); // told with this prompt

    std::size_t size = 0;
    auto oldest = turns.end();
    while (oldest != turns.begin())
    {
        const auto& turn = *(oldest - 1);
        size += turn.prompt.size() + turn.reply.size();
        if (size > maxHistory && oldest != turns.end())
            break;
        --oldest;
    }
    turns.erase (turns.begin(), oldest);
}

} // namespace synombie::agent
