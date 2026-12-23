// Chat turns (RDD CHT-02, CHT-04, CHT-05) with a scripted model on both wires and a real patch behind
// the tools: ports of the prototype's agent tests, plus history, cancel and failures.
#include "fakes/FakeClock.h"
#include "fakes/FakeHttpClient.h"
#include "fakes/PatchToolHost.h"
#include "fakes/ScriptedModel.h"
#include "synombie/agent/ChatSession.h"
#include "synombie/providers/Preset.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>

using namespace synombie;
using agent::TurnEnd;
using Catch::Matchers::ContainsSubstring;
using Json = nlohmann::json;
using Results = std::vector<test::ScriptedModel::Result>;
using Says = test::ScriptedModel::Says;

namespace
{
agent::Connection connectionTo (std::string_view presetId)
{
    const auto* preset = providers::findPreset (presetId);
    REQUIRE (preset != nullptr);
    return { preset, std::string (preset->baseUrl), "test-model", "sk-test" };
}

Json change (const char* id, Json value)
{
    return { { "id", id }, { "value", std::move (value) } };
}

Json changes (std::vector<Json> list)
{
    return { { "changes", std::move (list) } };
}

/** Makes a typo, reads the error, corrects it, checks the measurement, then answers. */
Says darkerWithWobble (const Results& results, int step)
{
    if (step == 0)
        return { "",
                 { { "get_patch", Json::object() },
                   { "set_params", changes ({ change ("filter.cutof_hz", 900), change ("lfo1.rate_hz", 0.5) }) } } };

    const auto last = results.empty() ? std::string() : results.back().text;
    if (last.find ("Did you mean: filter.cutoff_hz") != std::string::npos
        || last.find ("not valid JSON") != std::string::npos)
        return { "",
                 { { "set_params", changes ({ change ("filter.cutoff_hz", 900), change ("lfo1.rate_hz", 0.5) }) },
                   { "add_modulation",
                     { { "source", "lfo1" }, { "target", "filter.cutoff_hz" }, { "amount", 0.3 } } } } };
    if (last.find ("\"added\"") != std::string::npos)
        return { "", { { "render_and_analyze", { { "note", 48 }, { "hold_s", 4 } } } } };
    if (last.find ("centroid_hz") != std::string::npos)
        return { "Darker, with a 0.5 Hz filter wobble." };
    throw std::runtime_error ("the script did not expect: " + last);
}

Says malformedFirst (const Results& results, int step)
{
    if (step == 0)
        return { "", { { "set_params", R"({"changes": [{"id": "filter.cutoff_hz", "value": 900})" } } };
    return darkerWithWobble (results, step);
}

/** One tool call that sets the cutoff, then an answer. */
test::ScriptedModel::Brain setsCutoff (double hz)
{
    return [hz] (const Results& results, int) -> Says
    {
        if (results.empty())
            return { "", { { "set_params", changes ({ change ("filter.cutoff_hz", hz) }) } } };
        return { "Done, darker." };
    };
}

/** A session on a scripted model, and all it needs. */
struct Chat
{
    explicit Chat (test::ScriptedModel::Brain brain, bool printsCalls = false)
        : model (std::move (brain), printsCalls)
    {
    }

    agent::TurnResult run (const std::string& prompt, std::string_view preset = "claude",
                           const agent::Budgets& budgets = {}, tools::SchemaLevel level = tools::SchemaLevel::full)
    {
        return session.run (connectionTo (preset), prompt, cancelled, level, budgets);
    }

    double cutoff() const { return host.patch.state().value ("filter.cutoff_hz"); }

    test::ScriptedModel model;
    test::PatchToolHost host;
    test::FakeClock clock;
    std::atomic<bool> cancelled { false };
    agent::ChatSession session { model, host, clock };
};
} // namespace

TEST_CASE ("a turn runs the model's tools until it answers, on both wires", "[agent]") // test_turn_end_to_end
{
    struct Case
    {
        const char* preset;
        test::ScriptedModel::Brain brain;
        bool printsCalls;
        tools::SchemaLevel level;
    };
    const auto c = GENERATE (values<Case> ({
        { "claude", darkerWithWobble, false, tools::SchemaLevel::full },
        { "openrouter", darkerWithWobble, false, tools::SchemaLevel::full },
        { "openrouter", malformedFirst, false, tools::SchemaLevel::full },
        { "ollama", darkerWithWobble, true, tools::SchemaLevel::full },
        { "gemini", darkerWithWobble, false, tools::SchemaLevel::basic },
    }));

    Chat chat (c.brain, c.printsCalls);
    const auto result = chat.run ("Make it darker with a slow wobble", c.preset, {}, c.level);

    CHECK (result.end == TurnEnd::done);
    CHECK (result.text == "Darker, with a 0.5 Hz filter wobble.");
    CHECK (result.note.empty());
    CHECK (result.steps == 4);
    CHECK (result.inputTokens == 4000);
    CHECK (result.outputTokens == 200);
    CHECK (std::count_if (result.calls.begin(), result.calls.end(), [] (const auto& call) { return call.isError; })
           == 1);
    CHECK_THAT (result.changes,
                ContainsSubstring ("filter.cutoff_hz 8000") && ContainsSubstring ("lfo1.rate_hz 1")
                    && ContainsSubstring ("lfo1->filter.cutoff_hz none"));
    const bool hasUnions = chat.model.requests[0].dump().find ("anyOf") != std::string::npos;
    CHECK (hasUnions == (c.level == tools::SchemaLevel::full)); // PRV-04

    // The user decides: until then the transaction is open.
    REQUIRE (chat.host.patch.inTransaction());
    CHECK (chat.cutoff() == 900.0);

    SECTION ("reject puts everything back")
    {
        chat.host.patch.reject();
        CHECK (chat.host.patch.state() == patch::PatchState());
    }
    SECTION ("accept makes one undo step") // test_accept_then_undo
    {
        chat.host.patch.commit();
        CHECK (chat.cutoff() == 900.0);
        CHECK (chat.host.patch.undo() == "Make it darker with a slow wobble");
        CHECK (chat.host.patch.state() == patch::PatchState());
    }
}

TEST_CASE ("a model that never stops is stopped at each budget, with the reason (CHT-02)", "[agent]")
{
    const std::string preset = GENERATE ("claude", "openrouter");

    SECTION ("steps")
    {
        Chat chat ([] (const Results&, int) -> Says { return { "", { { "get_patch", Json::object() } } }; });
        const auto result = chat.run ("x", preset);
        CHECK (result.end == TurnEnd::outOfSteps);
        CHECK (chat.model.requests.size() == 8);
        CHECK (chat.host.called.size() == 8);
        CHECK_THAT (result.note, ContainsSubstring ("8 steps"));
    }
    SECTION ("tool calls: the model is told, and stopped if it goes on")
    {
        Chat chat ([] (const Results&, int) -> Says
                   { return { "", std::vector<test::ScriptedModel::Call> (10, { "get_patch", Json::object() }) }; });
        const auto result = chat.run ("x", preset);
        CHECK (result.end == TurnEnd::outOfToolCalls);
        CHECK (chat.host.called.size() == 24);
        CHECK (result.calls.size() == 24);
        CHECK (chat.model.requests.size() == 4); // 10, 10, 4 of 10, then the one it was told to end with
        CHECK_THAT (result.note, ContainsSubstring ("24 tool calls"));
    }
    SECTION ("tool calls: a model that listens ends the turn itself")
    {
        Chat chat (
            [] (const Results& results, int) -> Says
            {
                if (! results.empty() && results.back().isError)
                    return { results.back().text };
                return { "", std::vector<test::ScriptedModel::Call> (25, { "get_patch", Json::object() }) };
            });
        const auto result = chat.run ("x", preset);
        CHECK (result.end == TurnEnd::done);
        CHECK (chat.host.called.size() == 24);
        CHECK_THAT (result.text, ContainsSubstring ("used up"));
    }
    SECTION ("time")
    {
        Chat* running = nullptr;
        Chat chat (
            [&running] (const Results&, int) -> Says
            {
                running->clock.time += std::chrono::seconds (50);
                return { "", { { "get_patch", Json::object() } } };
            });
        running = &chat;
        const auto result = chat.run ("x", preset);
        CHECK (result.end == TurnEnd::outOfTime);
        CHECK (chat.model.requests.size() == 3); // at 0, 50 and 100 s
        CHECK (result.duration == std::chrono::seconds (150));
        CHECK_THAT (result.note, ContainsSubstring ("120 s"));
    }
}

TEST_CASE ("the next prompt works on the last sound, and the model knows what became of it (CHT-04)", "[agent]")
{
    const std::string preset = GENERATE ("claude", "openrouter");
    double hz = 4000;
    Chat chat ([&hz] (const Results& results, int step) { return setsCutoff (hz) (results, step); });

    REQUIRE (chat.run ("darker", preset).end == TurnEnd::done);
    chat.host.patch.commit();
    chat.session.decided (true);

    hz = 2000;
    const auto second = chat.run ("darker still", preset);
    CHECK_THAT (second.changes, ContainsSubstring ("filter.cutoff_hz 4000"));
    chat.host.patch.reject();
    chat.session.decided (false);
    CHECK (chat.cutoff() == 4000.0);

    hz = 3000;
    REQUIRE (chat.run ("a little darker", preset).end == TurnEnd::done);

    // The last request: earlier turns as text, no tool results of theirs.
    auto messages = chat.model.requests.back()["messages"];
    if (messages[0]["role"] == "system")
        messages.erase (0);
    REQUIRE (messages.size() == 7); // two turns of two, this prompt, its call and result
    CHECK (messages[0]["content"] == "darker");
    CHECK (messages[1]["content"] == "Done, darker.");
    CHECK_THAT (messages[2]["content"].get<std::string>(),
                ContainsSubstring ("filter.cutoff_hz 8000") && ContainsSubstring ("The user accepted it.")
                    && ContainsSubstring ("darker still"));
    CHECK_THAT (messages[4]["content"].get<std::string>(),
                ContainsSubstring ("The user rejected it") && ContainsSubstring ("a little darker"));

    chat.host.patch.reject();
    chat.session.clear();
    REQUIRE (chat.run ("new chat", preset).end == TurnEnd::done);
    CHECK (chat.model.requests.back().dump().find ("a little darker") == std::string::npos);
}

TEST_CASE ("a long chat forgets its oldest turns, never the last (NFR-05)", "[agent]")
{
    Chat chat ([] (const Results&, int) -> Says { return { "ok" }; });
    const std::string filler (agent::ChatSession::maxHistory / 3, 'x');
    for (const auto* name : { "first ", "second ", "third ", "fourth " })
        chat.run (name + filler);

    chat.run ("last");
    auto sent = chat.model.requests.back()["messages"].dump();
    CHECK (sent.find ("second") == std::string::npos);
    CHECK (sent.find ("third") != std::string::npos);
    CHECK (sent.find ("fourth") != std::string::npos);

    chat.run ("huge " + std::string (agent::ChatSession::maxHistory * 2, 'x'));
    chat.run ("after");
    sent = chat.model.requests.back()["messages"].dump();
    CHECK (sent.find ("huge") != std::string::npos);
    CHECK (sent.find ("fourth") == std::string::npos);
}

TEST_CASE ("cancel stops a turn before its next request or tool, and what it did can be rejected", "[agent]")
{
    Chat* running = nullptr;
    const auto cancelAt = GENERATE (0, 1);
    Chat chat (
        [&running, cancelAt] (const Results& results, int step)
        {
            if (step == cancelAt)
                running->cancelled = true;
            return setsCutoff (900) (results, 0);
        });
    running = &chat;

    const auto result = chat.run ("darker");
    CHECK (result.end == TurnEnd::cancelled);
    CHECK (result.note == "Cancelled.");
    CHECK (chat.model.requests.size() == static_cast<std::size_t> (cancelAt + 1));
    CHECK (chat.host.called.size() == static_cast<std::size_t> (cancelAt)); // a cancelled reply's calls never run
    CHECK (result.changes.empty() == (cancelAt == 0));

    REQUIRE (chat.host.patch.inTransaction());
    chat.host.patch.reject();
    CHECK (chat.cutoff() == 8000.0);

    chat.session.decided (false);

    chat.cancelled = false; // the next turn runs, and knows of this one
    CHECK (chat.run ("try again").end == TurnEnd::done);
    CHECK (chat.model.requests.back()["messages"][1]["content"] == "Cancelled.");
}

TEST_CASE ("a request cut short by cancel is a cancelled turn, not a network error", "[agent]")
{
    test::FakeHttpClient http; // answers as the real client does after cancel(): status 0
    test::PatchToolHost host;
    test::FakeClock clock;

    struct CancelsWhileSending final : agent::IHttpClient
    {
        agent::HttpResponse post (const agent::HttpRequest&) override
        {
            cancelled = true;
            return {};
        }
        void cancel() override {}
        std::atomic<bool> cancelled { false };
    } cutShort;

    agent::ChatSession session (cutShort, host, clock);
    CHECK (session.run (connectionTo ("claude"), "x", cutShort.cancelled).end == TurnEnd::cancelled);

    const std::atomic<bool> notCancelled { false };
    agent::ChatSession offline (http, host, clock);
    host.patch.reject();
    const auto result = offline.run (connectionTo ("claude"), "x", notCancelled);
    CHECK (result.end == TurnEnd::failed);
    CHECK_THAT (result.note, ContainsSubstring ("Could not reach"));
}

TEST_CASE ("a turn that fails leaves the patch as it was and is not remembered (CHT-05)", "[agent]")
{
    /** Lets the model's first call through, then fails as told; well again after that. */
    struct FailsSecond final : agent::IHttpClient
    {
        explicit FailsSecond (agent::HttpResponse toGive)
            : failure (std::move (toGive))
        {
        }
        agent::HttpResponse post (const agent::HttpRequest& request) override
        {
            return ++sent == 2 ? failure : model.post (request);
        }
        void cancel() override {}

        test::ScriptedModel model { setsCutoff (900) };
        agent::HttpResponse failure;
        int sent = 0;
    };

    const auto [response, sentence] = GENERATE (table<agent::HttpResponse, std::string> ({
        { { 0, {} }, "Could not reach" },
        { { 0, {}, true }, "did not answer within 120 s" },
        { { 401, R"({"error": {"message": "invalid x-api-key"}})" }, "refused the API key" },
        { { 429, {} }, "rate limiting" },
        { { 200, R"({"content": [], "stop_reason": "refusal"})" }, "declined" },
        { { 200, R"({"content": [], "stop_reason": "max_tokens"})" }, "ran out of room" },
    }));

    FailsSecond http (response);
    test::PatchToolHost host;
    test::FakeClock clock;
    const std::atomic<bool> cancelled { false };
    agent::ChatSession session (http, host, clock);

    const auto failed = session.run (connectionTo ("claude"), "darker", cancelled);
    CHECK (failed.end == TurnEnd::failed);
    CHECK_THAT (failed.note, ContainsSubstring (sentence));
    CHECK (failed.changes.empty());
    CHECK (host.called.size() == 1); // it had changed the patch
    CHECK (host.patch.state() == patch::PatchState());
    CHECK_FALSE (host.patch.inTransaction());

    CHECK (session.run (connectionTo ("claude"), "again", cancelled).end == TurnEnd::done);
    CHECK (http.model.requests.back().dump().find ("\"darker\"") == std::string::npos);
}

TEST_CASE ("a model with nothing to add after its tools has answered", "[agent]")
{
    const std::string preset = GENERATE ("claude", "openrouter");

    Chat quiet (
        [] (const Results& results, int) -> Says
        {
            if (results.empty())
                return { "Closing the filter.", { { "set_params", changes ({ change ("filter.cutoff_hz", 900) }) } } };
            return {};
        });
    const auto result = quiet.run ("darker", preset);
    CHECK (result.end == TurnEnd::done);
    CHECK (result.text == "Closing the filter."); // its last words
    CHECK (quiet.cutoff() == 900.0);

    Chat silent ([] (const Results&, int) -> Says { return {}; });
    CHECK (silent.run ("darker", preset).end == TurnEnd::failed);
}

TEST_CASE ("a call to a tool that is not on offer tells the model which are", "[agent]")
{
    const std::string name = GENERATE ("make_coffee", "undo"); // undo is the diff card's in the chat
    std::string told;
    Chat chat (
        [&] (const Results& results, int) -> Says
        {
            if (results.empty())
                return { "", { { name, Json::object() } } };
            told = results.back().isError ? results.back().text : "";
            return { "ok" };
        });
    chat.run ("x");
    CHECK_THAT (told, ContainsSubstring ("no tool " + name) && ContainsSubstring ("set_params"));
    CHECK (chat.host.called.empty());
}

TEST_CASE ("nothing is sent or opened without a prompt, a provider or a key", "[agent]")
{
    Chat chat ([] (const Results&, int) -> Says { return { "ok" }; });
    CHECK (chat.run ("").end == TurnEnd::failed);

    auto noKey = connectionTo ("claude");
    noKey.apiKey.clear();
    const auto result = chat.session.run (noKey, "x", chat.cancelled);
    CHECK (result.end == TurnEnd::failed);
    CHECK_THAT (result.note, ContainsSubstring ("ANTHROPIC_API_KEY"));
    CHECK (chat.session.run ({}, "x", chat.cancelled).end == TurnEnd::failed);

    CHECK (chat.model.requests.empty());
    CHECK (chat.host.labels.empty());
}

TEST_CASE ("the undo step is named with the prompt's first 48 characters, none cut in half", "[agent]")
{
    Chat chat ([] (const Results&, int) -> Says { return { "ok" }; });
    std::string prompt, expected;
    for (int i = 0; i < 60; ++i)
    {
        prompt += "é";
        if (i < 48)
            expected += "é";
    }
    chat.run (prompt);
    CHECK (chat.host.labels == std::vector<std::string> { expected });
}
