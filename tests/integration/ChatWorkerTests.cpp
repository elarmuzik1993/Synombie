// The chat as the editor will drive it (RDD CHT-02 to CHT-05, PAT-03 to PAT-06): a scripted model
// changes a real instance off the message thread, and the user accepts, rejects, cancels or closes.
#include "fakes/FakeHttpClient.h"
#include "fakes/ScriptedModel.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/McpTools.h"
#include "synombie/engine/Parameters.h"
#include "synombie/engine/SynthProcessor.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <thread>

using namespace synombie;
using namespace std::chrono_literals;
using Catch::Matchers::ContainsSubstring;
using Json = nlohmann::json;
using Results = std::vector<test::ScriptedModel::Result>;
using Says = test::ScriptedModel::Says;

namespace
{
Says setsCutoff (double hz)
{
    return { "", { { "set_params", { { "changes", { { { "id", "filter.cutoff_hz" }, { "value", hz } } } } } } } };
}

/** Closes the filter to 900 Hz, adds a wobble, listens, then answers with what it measured. */
Says darkerWithWobble (const Results& results, int)
{
    if (results.empty())
    {
        auto says = setsCutoff (900);
        says.calls.push_back (
            { "add_modulation", { { "source", "lfo1" }, { "target", "filter.cutoff_hz" }, { "amount", 0.3 } } });
        return says;
    }
    if (results.back().text.find ("centroid_hz") == std::string::npos)
        return { "", { { "render_and_analyze", { { "note", 48 }, { "hold_s", 0.3 } } } } };
    return { "Darker: " + Json::parse (results.back().text)["centroid_hz"].dump() + " Hz." };
}

/** An instance and a chat on it whose provider is the test's. Presets go nowhere: none are saved. */
struct Fixture
{
    explicit Fixture (std::unique_ptr<agent::IHttpClient> client)
        : chat (std::make_unique<engine::ChatWorker> (processor.getPatchBinding(), std::move (client)))
    {
    }

    explicit Fixture (test::ScriptedModel::Brain brain)
        : Fixture (std::make_unique<test::ScriptedModel> (std::move (brain)))
    {
    }

    bool send (const juce::String& prompt)
    {
        reply.reset();
        return chat->send ("ollama", "http://localhost:11434/v1", "test-model", prompt,
                           [this] (const engine::ChatWorker::Reply& r)
                           {
                               CHECK (juce::MessageManager::existsAndIsCurrentThread());
                               reply = r;
                           });
    }

    /** Runs the message loop until the turn's reply is here. */
    const engine::ChatWorker::Reply& waitForReply()
    {
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (! reply && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE (reply.has_value());
        return *reply;
    }

    const engine::ChatWorker::Reply& turn (const juce::String& prompt)
    {
        REQUIRE (send (prompt));
        return waitForReply();
    }

    juce::RangedAudioParameter& knob (std::string_view id)
    {
        return *processor.getState().getParameter (engine::params::idFor (id).getParamID());
    }

    /** What the host sees. */
    double hostCutoff()
    {
        auto& cutoff = knob ("filter.cutoff_hz");
        return static_cast<double> (cutoff.convertFrom0to1 (cutoff.getValue()));
    }

    const patch::Patch& patch() { return processor.getPatchBinding().patch(); }

    engine::SynthProcessor processor;
    std::unique_ptr<engine::ChatWorker> chat;
    std::optional<engine::ChatWorker::Reply> reply;
};
} // namespace

TEST_CASE ("a chat turn changes the instance, and the user accepts or rejects it", "[engine][chat]")
{
    Fixture f (darkerWithWobble);
    const auto start = f.patch().state();

    const auto& reply = f.turn ("darker with a wobble");
    CHECK (reply.ok);
    CHECK_THAT (reply.text.toStdString(), ContainsSubstring ("Darker: ")); // it was really rendered and measured
    CHECK (reply.note.isEmpty());
    REQUIRE (reply.changes.size() == 2);
    CHECK (reply.changes[0].id == "filter.cutoff_hz");
    CHECK (reply.changes[1].id == "lfo1->filter.cutoff_hz");
    CHECK_FALSE (f.chat->isBusy());
    CHECK (f.chat->isUndecided());
    CHECK (f.hostCutoff() == Catch::Approx (900.0).margin (0.1)); // heard before it is decided

    SECTION ("accept is one undo step")
    {
        f.chat->accept();
        CHECK_FALSE (f.chat->isUndecided());
        CHECK (f.hostCutoff() == Catch::Approx (900.0).margin (0.1));
        const auto label = f.processor.getPatchBinding().edit ([] (patch::Patch& p) { return p.undo(); });
        CHECK (label == "darker with a wobble");
        CHECK (f.patch().state() == start);
    }
    SECTION ("reject puts back the patch and the host's knobs, but not one the user moved since (PAT-06)")
    {
        f.knob ("fx.drive").setValueNotifyingHost (0.5f);
        f.chat->reject();
        CHECK_FALSE (f.chat->isUndecided());
        CHECK (f.hostCutoff() == Catch::Approx (8000.0).margin (0.1));
        CHECK (f.patch().state().mods.empty());
        CHECK (f.patch().state().value ("fx.drive") == Catch::Approx (0.5));
        CHECK_FALSE (f.patch().newestStep().has_value());
    }
}

TEST_CASE ("a turn never blocks the message thread, and one runs at a time (CHT-03)", "[engine][chat]")
{
    const auto body = R"({"choices": [{"message": {"content": "Hello."}, "finish_reason": "stop"}]})";
    Fixture f (std::make_unique<test::FakeHttpClient> (agent::HttpResponse { 200, body }, 300ms));

    const auto started = std::chrono::steady_clock::now();
    REQUIRE (f.send ("hi"));
    CHECK (std::chrono::steady_clock::now() - started < 50ms);
    CHECK (f.chat->isBusy());
    CHECK_FALSE (f.chat->send ("ollama", "x", "y", "another", {}));
    CHECK_FALSE (f.chat->startNewChat());

    CHECK (f.waitForReply().text == "Hello.");
    CHECK (f.reply->changes.empty());
    CHECK_FALSE (f.chat->isUndecided()); // it changed nothing: nothing to decide
    CHECK_FALSE (f.patch().inTransaction());
    CHECK_FALSE (f.chat->send ("no such preset", "x", "y", "z", {}));
}

TEST_CASE ("a new prompt accepts the changes still waiting and builds on them (CHT-04)", "[engine][chat]")
{
    double hz = 4000;
    auto model = std::make_unique<test::ScriptedModel> (
        [&hz] (const Results& results, int) { return results.empty() ? setsCutoff (hz) : Says { "Done." }; });
    const auto* sent = model.get();
    Fixture f (std::move (model));

    f.turn ("darker");
    hz = 2000;
    const auto& second = f.turn ("darker still");
    REQUIRE (second.changes.size() == 1);
    CHECK (second.changes[0].from == 4000.0);
    CHECK (sent->requests.back().dump().find ("The user accepted it.") != std::string::npos);

    f.chat->reject(); // only the second
    CHECK (f.patch().state().value ("filter.cutoff_hz") == Catch::Approx (4000.0));

    REQUIRE (f.chat->startNewChat());
    f.turn ("fresh");
    CHECK (sent->requests.back().dump().find ("darker still") == std::string::npos);
}

TEST_CASE ("accepted turns are undone newest first, and the model is told (PAT-05)", "[engine][chat]")
{
    double hz = 4000;
    auto model = std::make_unique<test::ScriptedModel> (
        [&hz] (const Results& results, int) { return results.empty() ? setsCutoff (hz) : Says { "Done." }; });
    const auto* sent = model.get();
    Fixture f (std::move (model));
    using State = engine::ChatWorker::Turn::State;

    CHECK_FALSE (f.chat->canUndo());
    f.turn ("darker");
    CHECK_FALSE (f.chat->canUndo()); // undecided: that is Reject's
    hz = 2000;
    f.turn ("darker still"); // accepts the first
    f.chat->accept();
    REQUIRE (f.chat->canUndo());

    f.knob ("fx.drive").setValueNotifyingHost (0.5f); // the user's own, since
    f.chat->undo();
    CHECK (f.hostCutoff() == Catch::Approx (4000.0).margin (0.1));
    CHECK (f.chat->turns()[1].state == State::undone);
    CHECK (f.chat->turns()[0].state == State::accepted);
    REQUIRE (f.chat->canUndo());
    f.chat->undo();
    CHECK (f.hostCutoff() == Catch::Approx (8000.0).margin (0.1));
    CHECK (f.chat->turns()[0].state == State::undone);
    CHECK (f.patch().state().value ("fx.drive") == Catch::Approx (0.5));

    CHECK_FALSE (f.chat->canUndo());
    f.chat->undo(); // does nothing
    CHECK (f.hostCutoff() == Catch::Approx (8000.0).margin (0.1));

    f.turn ("something else");
    CHECK_THAT (sent->requests.back().dump(), ContainsSubstring ("no longer has: filter.cutoff_hz 8000"));
    f.chat->reject();
    f.turn ("and again"); // told once: the second time it is only in the history
    const auto messages = sent->requests.back()["messages"];
    std::string prompt;
    for (const auto& m : messages)
        if (m["role"] == "user" && m["content"].is_string())
            prompt = m["content"].get<std::string>();
    CHECK_THAT (prompt, ContainsSubstring ("and again") && ! ContainsSubstring ("no longer has"));
}

TEST_CASE ("undo takes back the chat's own turn and nothing made since", "[engine][chat][mcp]")
{
    Fixture f ([] (const Results& results, int) { return results.empty() ? setsCutoff (900) : Says { "Done." }; });
    auto& binding = f.processor.getPatchBinding();
    engine::McpTools agentTools (binding);
    const auto* drive = R"({"changes":[{"id":"fx.drive","value":0.3}]})";
    f.turn ("darker");
    f.chat->accept();
    REQUIRE (f.chat->canUndo());

    SECTION ("an agent's edit comes first, until the agent undoes it")
    {
        REQUIRE_FALSE (agentTools.call ("set_params", drive).isError);
        CHECK_FALSE (f.chat->canUndo());
        REQUIRE_FALSE (agentTools.call ("undo", "{}").isError);
        CHECK (f.chat->canUndo());
    }
    SECTION ("a route added by hand is not lost")
    {
        REQUIRE (binding.addModulation ("lfo1", "fx.drive", 0.2).ok());
        CHECK_FALSE (f.chat->canUndo());
        f.chat->undo();
        CHECK (f.patch().state().mods.size() == 1);
        REQUIRE (binding.removeModulation ("lfo1", "fx.drive").ok());
        CHECK (f.chat->canUndo());
    }
    SECTION ("a loaded project has no turns to undo, whatever is edited in it")
    {
        REQUIRE (binding.loadPresetJson (patch::toPresetJson (patch::PatchState())).ok());
        CHECK_FALSE (f.chat->canUndo());
        REQUIRE_FALSE (agentTools.call ("set_params", drive).isError);
        CHECK_FALSE (f.chat->canUndo());
    }
    SECTION ("a new chat keeps the sound")
    {
        REQUIRE (f.chat->startNewChat());
        CHECK_FALSE (f.chat->canUndo());
        CHECK (f.hostCutoff() == Catch::Approx (900.0).margin (0.1));
    }
}

TEST_CASE ("an agent cannot edit, load or undo while a chat turn is undecided", "[engine][chat][mcp]")
{
    Fixture f ([] (const Results& results, int) { return results.empty() ? setsCutoff (900) : Says { "Done." }; });
    engine::McpTools agentTools (f.processor.getPatchBinding());
    const auto* drive = R"({"changes":[{"id":"fx.drive","value":0.3}]})";
    REQUIRE_FALSE (agentTools.call ("set_params", drive).isError);

    f.turn ("darker");
    const auto during = f.patch().state();
    for (const auto& [name, arguments] :
         { std::pair { "set_params", R"({"changes":[{"id":"fx.drive","value":0.9}]})" }, std::pair { "undo", "{}" } })
    {
        const auto refused = agentTools.call (name, arguments);
        CHECK (refused.isError);
        CHECK_THAT (refused.text, ContainsSubstring ("not accepted"));
    }
    CHECK_FALSE (agentTools.call ("get_patch", "{}").isError); // looking is fine
    CHECK (f.patch().state() == during);
    CHECK (f.chat->isUndecided());

    f.chat->reject();
    CHECK_FALSE (agentTools.call ("undo", "{}").isError); // its own edit is still the newest step
}

TEST_CASE ("a failed turn leaves the patch as it was (CHT-05)", "[engine][chat]")
{
    /** The model's first call goes through; then the network is gone. */
    struct Fails final : agent::IHttpClient
    {
        agent::HttpResponse post (const agent::HttpRequest& request) override
        {
            return sent++ == 0 ? model.post (request) : agent::HttpResponse {};
        }
        void cancel() override {}
        test::ScriptedModel model { [] (const Results&, int) { return setsCutoff (900); } };
        int sent = 0;
    };
    Fixture f (std::make_unique<Fails>());
    const auto start = f.patch().state();

    const auto& reply = f.turn ("darker");
    CHECK_FALSE (reply.ok);
    CHECK_THAT (reply.note.toStdString(), ContainsSubstring ("Could not reach"));
    CHECK (reply.changes.empty());
    CHECK (f.patch().state() == start);
    CHECK (f.hostCutoff() == Catch::Approx (8000.0).margin (0.1));
    CHECK_FALSE (f.chat->isUndecided());
}

TEST_CASE ("cancel ends a turn waiting for its provider, and the next one runs", "[engine][chat]")
{
    /** The first request hangs until cancelled; later ones are answered. */
    struct HangsFirst final : agent::IHttpClient
    {
        agent::HttpResponse post (const agent::HttpRequest& request) override
        {
            return sent++ == 0 ? slow.post (request) : model.post (request);
        }
        void cancel() override { slow.cancel(); }
        test::FakeHttpClient slow { {}, 30s };
        test::ScriptedModel model { [] (const Results&, int) { return Says { "Here." }; } };
        int sent = 0;
    };
    Fixture f (std::make_unique<HangsFirst>());

    const auto started = std::chrono::steady_clock::now();
    REQUIRE (f.send ("hi"));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    f.chat->cancel();
    const auto& reply = f.waitForReply();
    CHECK (std::chrono::steady_clock::now() - started < 2s);
    CHECK_FALSE (reply.ok);
    CHECK (reply.note == "Cancelled.");

    CHECK (f.turn ("again").text == "Here.");
}

TEST_CASE ("closing during a turn neither hangs nor crashes, and drops the reply", "[engine][chat]")
{
    SECTION ("while the provider is asked")
    {
        Fixture f (std::make_unique<test::FakeHttpClient> (agent::HttpResponse {}, 30s));
        REQUIRE (f.send ("hi"));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        const auto closing = std::chrono::steady_clock::now();
        f.chat.reset();
        CHECK (std::chrono::steady_clock::now() - closing < 1s);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK_FALSE (f.reply.has_value());
    }
    SECTION ("while the turn waits for the message thread")
    {
        Fixture f (darkerWithWobble);
        REQUIRE (f.send ("hi"));
        std::this_thread::sleep_for (100ms); // the message loop stands still, so the turn waits to begin

        const auto closing = std::chrono::steady_clock::now();
        f.chat.reset();
        CHECK (std::chrono::steady_clock::now() - closing < 1s);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK_FALSE (f.reply.has_value());
        CHECK_FALSE (f.patch().inTransaction());
    }
}

TEST_CASE ("a project loaded during a turn is not edited by the rest of it", "[engine][chat]")
{
    engine::SynthProcessor* instance = nullptr;
    std::string told;
    Fixture f (
        [&] (const Results& results, int step) -> Says
        {
            if (step == 0)
                return setsCutoff (900);
            if (step == 1)
            {
                // The host puts a project back between two tool calls.
                juce::WaitableEvent loaded;
                juce::MessageManager::callAsync (
                    [&]
                    {
                        const std::string preset = patch::toPresetJson (patch::PatchState());
                        instance->setStateInformation (preset.data(), static_cast<int> (preset.size()));
                        loaded.signal();
                    });
                loaded.wait (5000);
                return setsCutoff (500);
            }
            told = results.back().text;
            return { "Stopped." };
        });
    instance = &f.processor;

    const auto& reply = f.turn ("darker");
    CHECK_THAT (told, ContainsSubstring ("reloaded"));
    CHECK (reply.changes.empty());
    CHECK (f.patch().state().value ("filter.cutoff_hz") == Catch::Approx (8000.0));
}
