// The turn log (EVL-01): what a chat hands to it and when, and the file it makes. Always in a
// temporary folder, never the user's.
#include "fakes/FakeHttpClient.h"
#include "fakes/ScriptedModel.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/McpTools.h"
#include "synombie/engine/Parameters.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/storage/TasteMemory.h"
#include "synombie/storage/TurnLog.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <set>
#include <thread>
#include <vector>

using namespace synombie;
using namespace std::chrono_literals;
using agent::TurnOutcome;
using Catch::Matchers::ContainsSubstring;
using Json = nlohmann::json;
using Results = std::vector<test::ScriptedModel::Result>;
using Says = test::ScriptedModel::Says;

namespace
{
struct FakeTurnLog final : agent::ITurnLog
{
    void append (const agent::TurnRecord& record) override { records.push_back (record); }
    void noteTaste (const agent::TasteSignal& signal) override { signals.push_back (signal); }
    std::vector<agent::TurnRecord> records;
    std::vector<agent::TasteSignal> signals;
};

Says closesTheFilter (const Results& results, int)
{
    if (! results.empty())
        return { "Darker." };
    return { "", { { "set_params", { { "changes", { { { "id", "filter.cutoff_hz" }, { "value", 900 } } } } } } } };
}

struct Fixture
{
    explicit Fixture (std::unique_ptr<agent::IHttpClient> client)
        : chat (std::make_unique<engine::ChatWorker> (processor.getPatchBinding(), std::move (client),
                                                      storage::PresetLibrary (storage::PresetLibrary::defaultFolder()),
                                                      settings, log))
    {
    }

    explicit Fixture (test::ScriptedModel::Brain brain = closesTheFilter)
        : Fixture (std::make_unique<test::ScriptedModel> (std::move (brain)))
    {
    }

    void send (const juce::String& prompt)
    {
        REQUIRE (chat->send ("ollama", "http://localhost:11434/v1", "test-model", prompt, {}));
    }

    void turn (const juce::String& prompt)
    {
        send (prompt);
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (chat->isBusy() && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE_FALSE (chat->isBusy());
    }

    std::vector<TurnOutcome> outcomes() const
    {
        std::vector<TurnOutcome> out;
        for (const auto& r : log->records)
            out.push_back (r.outcome);
        return out;
    }

    std::shared_ptr<storage::UserSettings> settings = std::make_shared<storage::UserSettings>();
    std::shared_ptr<FakeTurnLog> log = std::make_shared<FakeTurnLog>();
    engine::SynthProcessor processor;
    std::unique_ptr<engine::ChatWorker> chat;
};

using Outcomes = std::vector<TurnOutcome>;

struct TemporaryFolder
{
    juce::File parent = juce::File::createTempFile ("synombie-log");
    juce::File logs = parent.getChildFile ("Library").getChildFile ("Logs");
    ~TemporaryFolder() { parent.deleteRecursively(); }
};

juce::StringArray linesIn (const juce::File& folder)
{
    juce::StringArray lines;
    for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, "turns-*.jsonl"))
        lines.addLines (file.loadFileAsString());
    lines.removeEmptyStrings();
    return lines;
}
} // namespace

TEST_CASE ("a turn is logged once, when the user decides it (EVL-01)", "[engine][chat][log]")
{
    Fixture f;
    f.turn ("darker");
    CHECK (f.log->records.empty()); // not decided yet

    SECTION ("accepted")
    {
        f.chat->accept();
        f.chat->accept();
        CHECK (f.outcomes() == Outcomes { TurnOutcome::accepted });
    }
    SECTION ("rejected")
    {
        f.chat->reject();
        CHECK (f.outcomes() == Outcomes { TurnOutcome::rejected });
    }
    SECTION ("the plugin closes")
    {
        f.chat.reset();
        CHECK (f.outcomes() == Outcomes { TurnOutcome::undecided });
    }
    SECTION ("a project is loaded over it")
    {
        const auto preset = patch::toPresetJson (patch::PatchState());
        f.processor.setStateInformation (preset.data(), static_cast<int> (preset.size()));
        f.chat->accept(); // nothing waits
        CHECK (f.log->records.empty());
        REQUIRE (f.chat->startNewChat());
        CHECK (f.outcomes() == Outcomes { TurnOutcome::undecided });
    }

    REQUIRE (f.log->records.size() == 1);
    const auto& r = f.log->records[0];
    CHECK (r.provider == "ollama");
    CHECK (r.model == "test-model");
    CHECK (r.prompt == "darker");
    CHECK (r.turn.end == agent::TurnEnd::done);
    CHECK (r.turn.steps == 2);
    CHECK (r.turn.inputTokens == 2000);
    CHECK (r.turn.outputTokens == 100);
    REQUIRE (r.turn.calls.size() == 1);
    CHECK (r.turn.calls[0].name == "set_params");
    CHECK_THAT (r.turn.changes, ContainsSubstring ("filter.cutoff_hz"));
    CHECK (juce::Time::fromISO8601 (juce::String (r.startedAt)).toMilliseconds() > 0);
}

TEST_CASE ("what the user does with a sound says whether they like it (SND-04)", "[engine][chat][taste]")
{
    using Kind = agent::TasteSignal::Kind;
    using Rating = engine::History::Rating;
    Fixture f;
    auto& binding = f.processor.getPatchBinding();
    const auto entry = [&f] (std::size_t i = 0) -> const engine::History::Entry&
    { return f.chat->getHistory().entries().at (i); };
    const auto kinds = [&f]
    {
        std::vector<Kind> out;
        for (const auto& s : f.log->signals)
            out.push_back (s.kind);
        return out;
    };
    const auto turnDrive = [&f] (float value)
    {
        f.processor.getState()
            .getParameter (engine::params::idFor ("fx.drive").getParamID())
            ->setValueNotifyingHost (value);
    };
    f.turn ("darker");
    CHECK_FALSE (entry().isLiked().has_value());

    SECTION ("accepted, then undone")
    {
        f.chat->accept();
        CHECK (entry().isLiked() == true);
        f.chat->undo();
        CHECK (entry().isLiked() == false);
        CHECK (kinds() == std::vector { Kind::kept, Kind::undone });
        CHECK (f.log->signals[1].turnId == f.log->records.at (0).turnId);
    }
    SECTION ("rejected, then loaded again")
    {
        f.chat->reject();
        CHECK (entry().isLiked() == false);
        f.chat->loadResult (entry().id);
        CHECK (entry().isLiked() == true);
        CHECK (kinds() == std::vector { Kind::rejected, Kind::reloaded });
        f.chat->loadResult (entry().id); // it plays already
        CHECK (kinds().size() == 2);
    }
    SECTION ("accepted by a new chat or the switch is no opinion")
    {
        f.chat->startNewChat();
        CHECK_FALSE (entry().isLiked().has_value());
        CHECK (kinds().empty());
    }
    SECTION ("a rating outranks what they did, until it is taken back")
    {
        f.chat->rate (entry().id, Rating::down, "too dull");
        f.chat->accept();
        CHECK (entry().isLiked() == false);
        f.chat->rate (entry().id, Rating::none);
        CHECK (entry().isLiked() == true);
        CHECK (entry().note.isEmpty());
        CHECK (kinds() == std::vector { Kind::disliked, Kind::kept, Kind::unrated });
        CHECK (f.log->signals[0].detail == "too dull");
    }
    SECTION ("knobs moved by hand are tweaks, told once, when the sound is left")
    {
        f.chat->accept();
        turnDrive (0.5f);
        CHECK (f.chat->currentResult() == entry().id);
        f.chat->undo();
        CHECK (kinds() == std::vector { Kind::kept, Kind::tweaked, Kind::undone });
        CHECK (f.log->signals[1].detail == "fx.drive 0 → 0.5");
        REQUIRE (entry().tweaked.has_value());
        CHECK_FALSE (f.chat->currentResult().has_value());
    }
    SECTION ("closing the synth keeps the tweaks")
    {
        f.chat->accept();
        turnDrive (0.5f);
        binding.pullFromHost(); // its timer's work
        f.chat.reset();
        CHECK (kinds() == std::vector { Kind::kept, Kind::tweaked });
    }
    SECTION ("an agent's edit is not the user's tweak")
    {
        f.chat->accept();
        engine::McpTools agentTools (binding);
        REQUIRE_FALSE (agentTools.call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.3}]})").isError);
        CHECK_FALSE (f.chat->currentResult().has_value());
        f.chat.reset();
        CHECK (kinds() == std::vector { Kind::kept });
    }
    SECTION ("nor is a project loaded over it")
    {
        SECTION ("undecided") {}
        SECTION ("accepted")
        {
            f.chat->accept();
        }
        const auto before = kinds().size();
        REQUIRE (binding.loadPresetJson (R"({"format":"aisynth-preset","version":1,"values":{"fx.drive":0.9}})").ok());
        CHECK_FALSE (f.chat->currentResult().has_value());
        f.turn ("again");
        CHECK (kinds().size() == before);
        CHECK (f.chat->getHistory().entries().size() == 2);
    }
}

TEST_CASE ("a sound the chat's switch took back was not judged", "[engine][chat][taste]")
{
    Fixture f (
        [] (const Results& results, int) -> Says
        {
            if (! results.empty())
                std::this_thread::sleep_for (300ms);
            return closesTheFilter (results, 0);
        });
    f.send ("darker");
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    f.chat->setOn (false);
    const auto until = std::chrono::steady_clock::now() + 20s;
    while (f.chat->isBusy() && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    CHECK (f.log->signals.empty());
    for (const auto& entry : f.chat->getHistory().entries())
        CHECK_FALSE (entry.isLiked().has_value());
}

TEST_CASE ("rate, tweak, save: the preset holds it all, and what comes later (SND-04)",
           "[engine][chat][taste][storage]")
{
    const TemporaryFolder temp;
    const storage::PresetLibrary library (temp.parent.getChildFile ("Library"));
    engine::SynthProcessor processor;
    const auto worker = std::make_shared<storage::IoWorker>();
    auto log = std::make_shared<storage::TurnLog> (temp.logs, worker);
    auto chat = std::make_unique<engine::ChatWorker> (processor.getPatchBinding(),
                                                      std::make_unique<test::ScriptedModel> (closesTheFilter), library,
                                                      std::make_shared<storage::UserSettings>(), log, worker);
    const auto waitUntil = [] (const std::function<bool()>& done)
    {
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (! done() && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE (done());
    };
    REQUIRE (chat->send ("ollama", "http://localhost:11434/v1", "test-model", "darker", {}));
    waitUntil ([&] { return ! chat->isBusy(); });
    const auto id = chat->getHistory().entries().at (0).id;

    chat->accept();
    chat->rate (id, engine::History::Rating::up, "the low end");
    processor.getState().getParameter (engine::params::idFor ("fx.drive").getParamID())->setValueNotifyingHost (0.5f);
    std::optional<engine::SavedResult> saved;
    REQUIRE (chat->saveResult (id, [&saved] (const engine::SavedResult& s) { saved = s; }));
    waitUntil ([&] { return saved.has_value(); });
    REQUIRE (saved->error.empty());

    const auto taste = [&]
    {
        std::promise<void> written; // everything given to the worker before this is on the disk
        worker->post ([&written] { written.set_value(); });
        written.get_future().wait();
        auto kept = Json::parse (saved->folder.getChildFile ("info.json").loadFileAsString().toStdString())["taste"];
        CHECK (juce::Time::fromISO8601 (juce::String (kept["at"].get<std::string>())).toMilliseconds() > 0);
        kept.erase ("at");
        return kept;
    };
    CHECK (taste()
           == Json { { "liked", true },
                     { "decision", "accepted" },
                     { "rating", "up" },
                     { "note", "the low end" },
                     { "tweaks", "fx.drive 0 → 0.5" } });
    CHECK (library.load (saved->name).state.value ("fx.drive") == Catch::Approx (0.5)); // as it was heard

    chat->rate (id, engine::History::Rating::down);
    CHECK (taste()["liked"] == false);
    CHECK (taste()["rating"] == "down");

    chat.reset();
    std::set<std::string> kinds;
    for (const auto& file : temp.logs.findChildFiles (juce::File::findFiles, false, "taste-*.jsonl"))
        for (const auto& line : juce::StringArray::fromLines (file.loadFileAsString().trim()))
            kinds.insert (Json::parse (line.toStdString())["signal"].get<std::string>());
    CHECK (kinds == std::set<std::string> { "kept", "liked", "tweaked", "saved", "disliked" });
}

TEST_CASE ("a request goes with the closest liked and disliked sounds, until they are forgotten (SND-05)",
           "[engine][chat][taste][storage]")
{
    const TemporaryFolder temp;
    const auto folder = temp.parent.getChildFile ("Library");
    const storage::PresetLibrary library (folder);
    const auto put = [&library] (const std::string& name, const Json& liked, double cutoff)
    {
        patch::Patch p;
        REQUIRE (p.setParams (std::vector<patch::ParamEdit> { { "filter.cutoff_hz", cutoff } }).ok());
        auto state = p.state();
        state.meta = { { "name", name }, { "tags", { "bass" } } };
        const auto at = (juce::Time::getCurrentTime() - juce::RelativeTime::minutes (5)).toISO8601 (true).toStdString();
        REQUIRE (library.save (state, { { "prompt", "a bass" }, { "taste", { { "liked", liked }, { "at", at } } } })
                     .error.empty());
    };
    put ("Good bass", true, 777);
    put ("Bad bass", false, 555);
    put ("Unjudged bass", nullptr, 333);

    engine::SynthProcessor processor;
    const auto worker = std::make_shared<storage::IoWorker>();
    auto model = std::make_unique<test::ScriptedModel> (closesTheFilter);
    const auto* sent = model.get();
    engine::ChatWorker chat (processor.getPatchBinding(), std::move (model), library,
                             std::make_shared<storage::UserSettings>(),
                             std::make_shared<storage::TurnLog> (temp.logs, worker), worker,
                             std::make_shared<const storage::TasteMemory> (folder, temp.logs));
    const auto ask = [&] (const juce::String& prompt) -> const engine::ChatWorker::Reply&
    {
        std::promise<void> written; // what was logged before is on the disk
        worker->post ([&written] { written.set_value(); });
        written.get_future().wait();
        REQUIRE (chat.send ("ollama", "http://localhost:11434/v1", "test-model", prompt, {}));
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (chat.isBusy() && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE_FALSE (chat.isBusy());
        return chat.turns().back().reply;
    };

    const auto first = ask ("a thick bass");
    CHECK (first.liked == juce::StringArray { "Good bass" });
    CHECK (first.disliked.isEmpty());
    auto request = sent->requests.back().dump();
    CHECK_THAT (request, ContainsSubstring ("777"));
    CHECK_THAT (request, ! ContainsSubstring ("555") && ! ContainsSubstring ("333"));

    chat.rate (chat.getHistory().entries().back().id, engine::History::Rating::down, "far too thin");
    chat.reject();
    const auto second = ask ("another bass");
    CHECK (second.disliked == juce::StringArray { "a thick bass" });
    CHECK_THAT (sent->requests.back().dump(), ContainsSubstring ("far too thin"));

    CHECK (ask ("a glass bell").liked.isEmpty());
    CHECK_THAT (sent->requests.back().dump(), ! ContainsSubstring ("777")); // nor from the earlier turns

    std::optional<bool> forgotten;
    chat.forgetTaste ([&forgotten] (bool ok) { forgotten = ok; });
    const auto until = std::chrono::steady_clock::now() + 20s;
    while (! forgotten && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    CHECK (forgotten == true);
    const auto after = ask ("a bass again");
    CHECK (after.liked.isEmpty());
    CHECK (after.disliked.isEmpty());
    CHECK (library.list().size() == 3); // the files stay
}

TEST_CASE ("a taste memory reads what it can and ignores the rest", "[storage][taste]")
{
    const TemporaryFolder temp;
    const storage::TasteMemory memory (temp.parent.getChildFile ("Library"), temp.logs);
    CHECK (memory.sounds().empty());
    CHECK_FALSE (temp.parent.exists()); // looking makes nothing

    REQUIRE (temp.logs.createDirectory().wasOk());
    temp.logs.getChildFile ("turns-2026-01-01.jsonl")
        .replaceWithText ("{\"turn_id\":\"a\",\"prompt\":\"one\"}\nbroken\n[]\n{\"turn_id\":7}\n"
                          "{\"turn_id\":\"b\",\"prompt\":\"two\"}\n");
    temp.logs.getChildFile ("taste-2026-01-01.jsonl")
        .replaceWithText (
            "{\"turn_id\":\"a\",\"signal\":\"rejected\",\"liked\":false,\"time\":\"2026-01-01T10:00:00.000Z\"}\n{oops\n"
            "{\"turn_id\":\"b\",\"signal\":\"rejected\",\"liked\":false,\"time\":\"2026-01-01T10:01:00.000Z\"}\n"
            "{\"turn_id\":\"b\",\"signal\":\"reloaded\",\"liked\":true,\"time\":\"2026-01-01T10:02:00.000Z\"}\n"
            "{\"turn_id\":\"gone\",\"signal\":\"rejected\",\"liked\":false,\"time\":\"2026-01-01T10:03:00.000Z\"}\n");
    const auto sounds = memory.sounds();
    REQUIRE (sounds.size() == 1); // b was liked in the end
    CHECK (sounds[0].prompt == "one");
    CHECK_FALSE (sounds[0].liked);
}

TEST_CASE ("turns of one chat share a session, and each has its own id", "[engine][chat][log]")
{
    Fixture f;
    f.turn ("darker");
    f.turn ("again"); // accepts the first; sets the same cutoff, so it changes nothing
    REQUIRE (f.chat->startNewChat());
    f.turn ("fresh");

    CHECK (f.outcomes() == Outcomes { TurnOutcome::accepted, TurnOutcome::unchanged, TurnOutcome::unchanged });
    const auto& r = f.log->records;
    CHECK (r[0].turnId != r[1].turnId);
    CHECK (r[0].sessionId == r[1].sessionId);
    CHECK (r[1].sessionId != r[2].sessionId);
    CHECK (r[0].instanceId == r[2].instanceId);
}

TEST_CASE ("a turn that ended early is logged with what stopped it", "[engine][chat][log]")
{
    SECTION ("the provider cannot be reached")
    {
        Fixture f (std::make_unique<test::FakeHttpClient> (agent::HttpResponse {}));
        f.turn ("darker");
        CHECK (f.outcomes() == Outcomes { TurnOutcome::failed });
        CHECK_THAT (f.log->records[0].turn.note, ContainsSubstring ("Could not reach"));
    }
    SECTION ("the plugin closes while it runs")
    {
        Fixture f (std::make_unique<test::FakeHttpClient> (agent::HttpResponse {}, 30s));
        f.send ("darker");
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        f.chat.reset();
        CHECK (f.outcomes() == Outcomes { TurnOutcome::cancelled });
    }
    SECTION ("the chat is switched off after its change: not a verdict on the sound")
    {
        std::atomic<bool> changed { false };
        Fixture f (
            [&] (const Results& results, int step)
            {
                if (results.empty())
                    return closesTheFilter (results, step);
                changed = true;
                std::this_thread::sleep_for (300ms);
                return Says { "Darker." };
            });
        f.send ("darker");
        while (! changed)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        f.chat->setOn (false);
        while (f.chat->isBusy())
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        CHECK (f.outcomes() == Outcomes { TurnOutcome::cancelled });
    }
}

TEST_CASE ("the log file has one line per turn, from every instance, in order", "[storage][log]")
{
    const TemporaryFolder temp;
    {
        const auto worker = std::make_shared<storage::IoWorker>();
        storage::TurnLog one (temp.logs, worker), other (temp.logs, worker);
        CHECK_FALSE (temp.parent.exists()); // looking makes nothing
        for (int i = 0; i < 20; ++i)
        {
            agent::TurnRecord record;
            record.prompt = "p" + std::to_string (i) + "\nü";
            (i % 2 == 0 ? one : other).append (record);
        }
    } // the worker finishes what it was given

    const auto lines = linesIn (temp.logs);
    REQUIRE (lines.size() == 20);
    for (int i = 0; i < 20; ++i)
        CHECK (Json::parse (lines[i].toStdString())["prompt"] == "p" + std::to_string (i) + "\nü");
}

TEST_CASE ("a log never holds up its caller, and one that cannot be written is let go", "[storage][log]")
{
    const TemporaryFolder temp;
    REQUIRE (temp.parent.replaceWithText ("a file where the folder should be"));
    std::promise<void> diskIsSlow;
    const auto worker = std::make_shared<storage::IoWorker>();
    worker->post ([wait = diskIsSlow.get_future().share()] { wait.wait(); });

    storage::TurnLog (temp.logs, worker).append ({}); // returns while the disk is busy
    diskIsSlow.set_value();
    CHECK (temp.parent.existsAsFile());
}
