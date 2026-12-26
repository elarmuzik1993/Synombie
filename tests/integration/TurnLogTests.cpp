// The turn log (EVL-01): what a chat hands to it and when, and the file it makes. Always in a
// temporary folder, never the user's.
#include "fakes/FakeHttpClient.h"
#include "fakes/ScriptedModel.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/storage/TurnLog.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <future>
#include <memory>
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
    std::vector<agent::TurnRecord> records;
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
