#pragma once

#include "synombie/agent/Connection.h"
#include "synombie/agent/IClock.h"
#include "synombie/agent/IHttpClient.h"
#include "synombie/agent/IToolHost.h"
#include "synombie/providers/Chat.h"
#include "synombie/tools/Registry.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace synombie::agent
{

/** What one turn may use (CHT-02). */
struct Budgets
{
    int steps = 8; // requests to the model
    int toolCalls = 24;
    std::chrono::milliseconds time { 120000 }; // checked before each request, whose own limit is the preset's
};

/** Why a turn ended. */
enum class TurnEnd
{
    done,
    outOfSteps,
    outOfToolCalls,
    outOfTime,
    cancelled,
    failed
};

/** What a turn did: for the chat panel and the turn log (EVL-01). */
struct TurnResult
{
    TurnEnd end = TurnEnd::failed;
    std::string text;    // the model's last words; may be empty
    std::string note;    // one plain sentence, unless done: what stopped it or went wrong (CHT-05)
    std::string changes; // as IToolHost::changes(); empty when nothing is left to accept or reject

    struct Call
    {
        std::string name;
        std::string arguments; // as the model sent them
        bool isError = false;
    };
    std::vector<Call> calls;

    int steps = 0;
    int inputTokens = 0;
    int outputTokens = 0;
    std::chrono::milliseconds duration {};
};

/** One chat (CHT-04): runs its turns, one at a time, and remembers them.

    Runs on the chat worker: run() blocks on the network and on the host. No call may overlap
    another. */
class ChatSession
{
public:
    ChatSession (IHttpClient& httpClient, IToolHost& toolHost, const IClock& clockToUse);

    /** One turn: the prompt, then the model and the tools by turns until it answers or a budget runs
        out. It leaves the host's transaction open for the user to accept or reject, unless the turn
        failed: then the patch is put back (CHT-05).

        `cancelled` may be set from any thread, one flag per turn; IHttpClient::cancel() after it
        ends a request in progress. The turn then stops before its next request or tool.

        `background` goes before the prompt, for this turn only: it is not remembered (SND-05). */
    TurnResult run (const Connection& connection, const std::string& prompt, const std::atomic<bool>& cancelled,
                    tools::SchemaLevel schemaLevel = tools::SchemaLevel::full, const Budgets& budgets = {},
                    const std::string& background = {});

    /** What the user did with the last turn's changes. The model is told with the next prompt. */
    void decided (bool accepted);

    /** The user took back a turn they had accepted, not always the last: `changes` is what it had
        changed. The model is told with the next prompt. */
    void undone (const std::string& changes);

    /** The user loaded a sound, or took that load back. `sound` names it within a sentence: `the preset
        "Pad"`. The model is told with the next prompt. */
    void loaded (const std::string& sound);
    void loadUndone (const std::string& sound);

    /** Starts a new chat. */
    void clear()
    {
        turns.clear();
        newsSince.clear();
    }

    /** About 3000 tokens of earlier turns go with a prompt; the oldest are forgotten first, the last
        one never (NFR-05). In bytes. */
    static constexpr std::size_t maxHistory = 12000;

private:
    enum class Decision
    {
        open,
        accepted,
        rejected
    };

    /** An earlier turn: text only, never tool results or a reply's own JSON (TDD "Session history"). */
    struct Turn
    {
        std::string prompt; // as it was sent, with the news of the turn before it
        std::string reply;
        std::string changes;
        Decision decision = Decision::open;
    };

    std::string withNews (const std::string& prompt) const;
    void remember (std::string sentPrompt, const TurnResult& result);

    IHttpClient& http;
    IToolHost& host;
    const IClock& clock;
    std::vector<Turn> turns;
    std::vector<std::string> newsSince; // what the user did after the last remembered turn, a sentence each
};

} // namespace synombie::agent
