// A turn as the log keeps it (EVL-01): every field of the TDD's table, and no key anywhere (NFR-06).
#include "synombie/agent/TasteSignal.h"
#include "synombie/agent/TurnRecord.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <set>
#include <string>

using namespace synombie;
using Json = nlohmann::json;

namespace
{
agent::TurnRecord record()
{
    agent::TurnRecord r;
    r.turnId = "turn";
    r.sessionId = "session";
    r.instanceId = "instance";
    r.startedAt = "2026-12-25T21:00:00.000+00:00";
    r.provider = "openrouter";
    r.model = "anthropic/claude-sonnet";
    r.prompt = "dark reese bass\nwith slow movement";
    r.turn.end = agent::TurnEnd::done;
    r.turn.changes = "filter.cutoff_hz 8000 → 900 Hz";
    r.turn.calls = { { "get_patch", "{}", false }, { "set_params", "{\"changes\": [", true } };
    r.turn.steps = 3;
    r.turn.inputTokens = 7800;
    r.turn.outputTokens = 600;
    r.turn.duration = std::chrono::milliseconds (18400);
    r.outcome = agent::TurnOutcome::accepted;
    return r;
}
} // namespace

TEST_CASE ("a turn is logged as one line with every field (EVL-01)", "[agent][log]")
{
    const auto text = agent::toJsonLine (record());
    CHECK (text.find ('\n') == std::string::npos);

    const auto line = Json::parse (text);
    std::set<std::string> fields;
    for (const auto& [key, value] : line.items())
        fields.insert (key);
    CHECK (fields
           == std::set<std::string> { "turn_id", "session_id", "instance_id", "time", "front_door", "provider", "model",
                                      "prompt", "steps", "tool_calls", "input_tokens", "output_tokens", "duration_ms",
                                      "tools", "ended", "note", "result", "diff" });
    CHECK (line["front_door"] == "chat");
    CHECK (line["prompt"] == "dark reese bass\nwith slow movement");
    CHECK (line["steps"] == 3);
    CHECK (line["tool_calls"] == 2);
    CHECK (line["input_tokens"] == 7800);
    CHECK (line["output_tokens"] == 600);
    CHECK (line["duration_ms"] == 18400);
    CHECK (line["tools"][0] == Json { { "name", "get_patch" }, { "arguments", Json::object() }, { "error", false } });
    CHECK (line["tools"][1]["arguments"] == "{\"changes\": ["); // not JSON: as the model sent it
    CHECK (line["tools"][1]["error"] == true);
    CHECK (line["ended"] == "done");
    CHECK (line["result"] == "accepted");
    CHECK (line["diff"] == "filter.cutoff_hz 8000 → 900 Hz");
}

TEST_CASE ("a taste signal is one line, with no key in it (SND-04, NFR-06)", "[agent][log]")
{
    const auto text = agent::toJsonLine (agent::TasteSignal { "turn", "now", agent::TasteSignal::Kind::disliked,
                                                              "too thin\nsk-Ab3dEf6hIj9lMn2pQr5tUv8x", false });
    CHECK (text.find ('\n') == std::string::npos);
    CHECK (Json::parse (text)
           == Json { { "turn_id", "turn" },
                     { "time", "now" },
                     { "signal", "disliked" },
                     { "detail", "too thin\n***" },
                     { "liked", false } });
}

TEST_CASE ("no key reaches the log, wherever it was put (NFR-06)", "[agent][log]")
{
    // Made up, in the providers' shapes; put together here so that no scanner takes them for real ones.
    const std::string body = "Ab3dEf6hIj9lMn2pQr5tUv8x";
    for (const auto& key : { "sk-" + body, "sk-ant-api03-" + body, "sk-or-v1-" + body, "AIza" + body, body })
    {
        INFO (key);
        auto r = record();
        r.model = key;
        r.prompt = "my key is " + key + ", make a bass";
        r.turn.note = "OpenRouter refused the API key. (Incorrect key: " + key + ")";
        r.turn.changes = key;
        r.turn.calls = { { "save_preset", Json { { "name", key } }.dump(), false }, { key, "broken " + key, true } };

        const auto text = agent::toJsonLine (r);
        CHECK (text.find (body) == std::string::npos);
        CHECK (Json::parse (text)["prompt"] == "my key is ***, make a bass");
        CHECK (Json::parse (text)["tools"][0]["arguments"]["name"] == "***");
    }
}

TEST_CASE ("ordinary words, model names and scripts are not masked", "[agent][log]")
{
    for (const std::string text :
         { "a desk-shaking bass, risk-free", "sk-8er pad", "anthropic/claude-sonnet-4-5-20250929",
           "deepseek-r1-distill-llama-70b-instruct", "lfo1->filter.cutoff_hz none → 0.3", "sin(2*pi*x)*0.5+saw(x*3)*t",
           "supercalifragilisticexpialidocious", "" })
        CHECK (agent::maskKeys (text) == text);
}

TEST_CASE ("broken UTF-8 from a model still makes a line", "[agent][log]")
{
    auto r = record();
    r.prompt = "caf\xc3";
    CHECK_FALSE (Json::parse (agent::toJsonLine (r), nullptr, false).is_discarded());
}
