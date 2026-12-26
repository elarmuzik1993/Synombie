#pragma once

#include "synombie/agent/ChatSession.h"

#include <string>
#include <string_view>

namespace synombie::agent
{

/** What came of a turn, for the turn log. */
enum class TurnOutcome
{
    accepted,
    rejected,
    unchanged, // it answered and left nothing to decide
    undecided, // it was never decided: the plugin closed, or a project was loaded over it
    cancelled,
    failed
};

/** One turn as the log keeps it (EVL-01). */
struct TurnRecord
{
    std::string turnId, sessionId, instanceId;
    std::string startedAt; // ISO 8601, local time with its offset
    std::string provider;  // the preset's id
    std::string model;
    std::string prompt;
    TurnResult turn;
    TurnOutcome outcome = TurnOutcome::undecided;
};

/** The record as one line of JSON, without the line's end (TDD "Turn log"). Whatever looks like a key
    is masked, wherever it was typed or quoted (NFR-06). */
std::string toJsonLine (const TurnRecord& record);

/** `text` with everything that looks like an API key as "***": a word that starts as the providers' keys
    do, or one with a long run of letters and digits mixed. */
std::string maskKeys (std::string_view text);

} // namespace synombie::agent
