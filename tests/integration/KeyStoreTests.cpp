// Where a turn's API key comes from and where it must never end up (NFR-06): the user's saved key, then the
// environment variable. Always with a fake store; only the hidden test at the end opens the real keychain.
#include "fakes/FakeHttpClient.h"
#include "fakes/FakeKeyStore.h"
#include "fakes/ScriptedModel.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/KeyRing.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/providers/Preset.h"
#include "synombie/storage/SystemKeyStore.h"
#include "synombie/storage/TurnLog.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>

using namespace synombie;
using namespace std::chrono_literals;
using Catch::Matchers::ContainsSubstring;
using Json = nlohmann::json;

namespace
{
const std::string savedKey = "made-up-saved-key";    // made up: allow-secret
const std::string variableKey = "made-up-other-key"; // made up: allow-secret

constexpr auto openRouter = "https://openrouter.ai/api/v1";

/** A key ring on a fake store, with OPENROUTER_API_KEY set to another key. */
struct Keys
{
    std::shared_ptr<test::FakeKeyStore::State> state = std::make_shared<test::FakeKeyStore::State>();
    std::shared_ptr<engine::KeyRing> ring = std::make_shared<engine::KeyRing> (
        std::make_unique<test::FakeKeyStore> (state),
        [] (const std::string& variable) { return variable == "OPENROUTER_API_KEY" ? variableKey : std::string(); });

    ~Keys() { state->asksTheUser = false; } // else a failed check would hang the ring's thread
};

agent::Connection unlocked (engine::KeyRing& ring, std::string_view presetId)
{
    agent::Connection connection { providers::findPreset (presetId), openRouter, "a model" };
    REQUIRE (connection.preset != nullptr);
    const std::atomic<bool> cancelled { false };
    ring.unlock (connection, cancelled);
    return connection;
}

void pumpUntil (const std::function<bool()>& done)
{
    const auto until = std::chrono::steady_clock::now() + 20s;
    while (! done() && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    REQUIRE (done());
}

struct TemporaryFolder
{
    juce::File folder = juce::File::createTempFile ("synombie-keys");
    ~TemporaryFolder() { folder.deleteRecursively(); }
};
} // namespace

TEST_CASE ("the saved key wins over the environment variable, which is the second choice (NFR-06)", "[engine][keys]")
{
    Keys keys;
    SECTION ("saved")
    {
        keys.state->keys["openrouter"] = savedKey;
        const auto c = unlocked (*keys.ring, "openrouter");
        CHECK (c.apiKey == savedKey);
        CHECK (c.keyWasSaved);
    }
    SECTION ("none saved")
    {
        const auto c = unlocked (*keys.ring, "openrouter");
        CHECK (c.apiKey == variableKey);
        CHECK_FALSE (c.keyWasSaved);
        CHECK (c.keyProblem.empty());
    }
    SECTION ("another provider's")
    {
        keys.state->keys["openrouter"] = savedKey;
        CHECK (unlocked (*keys.ring, "claude").apiKey.empty());
    }
    SECTION ("refused: said, and the other key is not used in its place")
    {
        keys.state->keys["openrouter"] = savedKey;
        keys.state->problem = "macOS said no.";
        const auto c = unlocked (*keys.ring, "openrouter");
        CHECK (c.apiKey.empty());
        CHECK (c.keyProblem == "macOS said no.");
    }
    SECTION ("no store on this computer: the environment variable, and without one what is missing")
    {
        keys.state->problem = "Install a keyring.";
        keys.state->unavailable = true;
        const auto c = unlocked (*keys.ring, "openrouter");
        CHECK (c.apiKey == variableKey);
        CHECK (c.keyProblem.empty());
        CHECK (unlocked (*keys.ring, "claude").keyProblem == "Install a keyring.");
        CHECK (keys.ring->status ("claude").key == engine::KeyRing::Status::Key::none);
    }
    SECTION ("a provider without keys never opens the store")
    {
        CHECK (unlocked (*keys.ring, "ollama").apiKey.empty());
        CHECK (keys.state->reads == 0);
    }
}

TEST_CASE ("without a store there is only the environment variable", "[engine][keys]")
{
    engine::KeyRing ring (nullptr, [] (const std::string&) { return variableKey; });
    CHECK (unlocked (ring, "openrouter").apiKey == variableKey);
}

TEST_CASE ("a key is saved, replaced and removed, and every holder of the ring sees it", "[engine][keys]")
{
    using Status = engine::KeyRing::Status;
    Keys keys;
    const auto settled = [&]
    {
        pumpUntil ([&] { return keys.ring->status ("openrouter").doing == Status::Doing::nothing; });
        return keys.ring->status ("openrouter");
    };
    CHECK (keys.ring->status ("openrouter").key == Status::Key::unknown);
    keys.ring->check ("openrouter");
    pumpUntil ([&] { return keys.ring->status ("openrouter").key == Status::Key::none; });

    keys.ring->save ("openrouter", "  " + savedKey + " \n"); // as it may be pasted
    CHECK (settled() == Status { Status::Key::saved, Status::Doing::nothing, {} });
    CHECK (unlocked (*keys.ring, "openrouter").apiKey == savedKey);
    CHECK (keys.ring->status ("claude").key == Status::Key::unknown);

    for (const auto* wrong : { "", "   ", "two words", "a\r\nHost: elsewhere", "k\xc3\xa9y" })
    {
        keys.ring->save ("openrouter", wrong);
        CHECK_FALSE (settled().problem.empty());
        CHECK (settled().key == Status::Key::saved);
        CHECK (keys.state->keys["openrouter"] == savedKey);
    }

    keys.state->problem = "Not yours.";
    keys.ring->save ("openrouter", variableKey);
    CHECK (settled() == Status { Status::Key::saved, Status::Doing::nothing, "Not yours." });
    keys.ring->remove ("openrouter");
    CHECK (settled() == Status { Status::Key::saved, Status::Doing::nothing, "Not yours." });

    keys.state->problem.clear();
    keys.ring->remove ("openrouter");
    CHECK (settled() == Status { Status::Key::none, Status::Doing::nothing, {} });
    CHECK (unlocked (*keys.ring, "openrouter").apiKey == variableKey);

    keys.state->keys["openrouter"] = savedKey; // by another program: the next turn finds it
    CHECK (unlocked (*keys.ring, "openrouter").keyWasSaved);
    CHECK (keys.ring->status ("openrouter").key == Status::Key::saved);

    engine::KeyRing without;
    CHECK_FALSE (without.canSave());
    without.save ("openrouter", savedKey);
    CHECK (without.status ("openrouter").key == Status::Key::none);
}

TEST_CASE ("a turn sends the saved key, and a refusal is the turn's one sentence", "[engine][chat][keys]")
{
    Keys keys;
    const TemporaryFolder temp; // never written: nothing is saved
    keys.state->keys["openrouter"] = savedKey;
    engine::SynthProcessor processor;
    auto client = std::make_unique<test::FakeHttpClient> (
        agent::HttpResponse { 200, R"({"choices": [{"message": {"role": "assistant", "content": "Hello."}}]})" });
    const auto& http = *client;
    engine::ChatWorker chat (processor.getPatchBinding(), std::move (client), storage::PresetLibrary (temp.folder),
                             std::make_shared<storage::UserSettings>(), nullptr, std::make_shared<storage::IoWorker>(),
                             nullptr, keys.ring);
    std::optional<engine::ChatWorker::Reply> reply;
    const auto turn = [&]
    {
        REQUIRE (chat.send ("openrouter", openRouter, "a model", "hi",
                            [&] (const engine::ChatWorker::Reply& r) { reply = r; }));
        pumpUntil ([&] { return reply.has_value(); });
    };

    SECTION ("sent")
    {
        turn();
        CHECK (reply->ok);
        const auto requests = http.requests();
        REQUIRE (requests.size() == 1);
        bool found = false;
        for (const auto& [name, value] : requests[0].headers)
            found = found || (name == "Authorization" && value == "Bearer " + savedKey);
        CHECK (found);
    }
    SECTION ("refused")
    {
        keys.state->problem = "macOS said no.";
        turn();
        CHECK_FALSE (reply->ok);
        CHECK (reply->note == "macOS said no.");
        CHECK (http.requests().empty());
    }
}

TEST_CASE ("cancel and closing do not wait for the system's question about a key", "[engine][chat][keys]")
{
    Keys keys;
    const TemporaryFolder temp; // never written: nothing is saved
    keys.state->keys["openrouter"] = savedKey;
    keys.state->asksTheUser = true;
    engine::SynthProcessor processor;
    auto client = std::make_unique<test::FakeHttpClient>();
    const auto& http = *client;
    auto chat = std::make_unique<engine::ChatWorker> (
        processor.getPatchBinding(), std::move (client), storage::PresetLibrary (temp.folder),
        std::make_shared<storage::UserSettings>(), nullptr, std::make_shared<storage::IoWorker>(), nullptr, keys.ring);
    std::optional<engine::ChatWorker::Reply> reply;
    const auto send = [&]
    {
        reply.reset();
        REQUIRE (chat->send ("openrouter", openRouter, "a model", "hi",
                             [&] (const engine::ChatWorker::Reply& r) { reply = r; }));
    };
    send();
    pumpUntil ([&] { return keys.state->reads == 1; }); // the question is open

    SECTION ("cancel")
    {
        chat->cancel();
        pumpUntil ([&] { return reply.has_value(); });
        CHECK_FALSE (reply->ok);
        CHECK_THAT (reply->note.toStdString(), ContainsSubstring ("ancelled")); // not "set a key"
        CHECK (http.requests().empty());

        send(); // waits behind the open question, and is cancelled too
        chat->cancel();
        pumpUntil ([&] { return reply.has_value(); });
        chat.reset();
        keys.state->asksTheUser = false;
        keys.ring.reset();              // finishes its jobs
        CHECK (keys.state->reads == 1); // the user is not asked again for a turn that is gone
    }
    SECTION ("closing")
    {
        const auto started = std::chrono::steady_clock::now();
        chat.reset();
        CHECK (std::chrono::steady_clock::now() - started < 2s);
        CHECK (keys.state->asksTheUser);
    }
}

TEST_CASE ("no project, preset or log holds the key after a turn (NFR-06)", "[engine][chat][keys][storage][log]")
{
    const TemporaryFolder temp;
    Keys keys;
    keys.state->keys["openrouter"] = savedKey;
    engine::SynthProcessor processor;
    const auto worker = std::make_shared<storage::IoWorker>();
    const auto log = std::make_shared<storage::TurnLog> (temp.folder.getChildFile ("Logs"), worker);
    const storage::PresetLibrary library (temp.folder.getChildFile ("Library"));

    std::optional<engine::ChatWorker::Reply> reply;
    std::optional<engine::SavedResult> saved;
    const auto turn = [&] (engine::ChatWorker& chat)
    {
        reply.reset();
        REQUIRE (chat.send ("openrouter", openRouter, "a model", "darker",
                            [&] (const engine::ChatWorker::Reply& r) { reply = r; }));
        pumpUntil ([&] { return reply.has_value(); });
    };
    {
        const auto closesTheFilter = [] (const std::vector<test::ScriptedModel::Result>& results, int)
        {
            if (! results.empty())
                return test::ScriptedModel::Says { "Darker." };
            return test::ScriptedModel::Says {
                "", { { "set_params", { { "changes", { { { "id", "filter.cutoff_hz" }, { "value", 900 } } } } } } }
            };
        };
        engine::ChatWorker chat (processor.getPatchBinding(), std::make_unique<test::ScriptedModel> (closesTheFilter),
                                 library, std::make_shared<storage::UserSettings>(), log, worker, nullptr, keys.ring);
        turn (chat);
        REQUIRE (reply->ok);
        chat.accept();
        REQUIRE (
            chat.saveResult (chat.getHistory().entries().at (0).id, [&] (const engine::SavedResult& s) { saved = s; }));
        pumpUntil ([&] { return saved.has_value(); });
        REQUIRE (saved->error.empty());
    }
    {
        // A provider that quotes the key back.
        engine::ChatWorker chat (processor.getPatchBinding(),
                                 std::make_unique<test::FakeHttpClient> (agent::HttpResponse {
                                     401, R"({"error":{"message":"Bad key )" + savedKey + R"("}})" }),
                                 library, std::make_shared<storage::UserSettings>(), log, worker, nullptr, keys.ring);
        turn (chat);
        CHECK (reply->note.contains ("refused the API key you saved"));
        CHECK (reply->note.contains ("Bad key ***"));
        CHECK_FALSE (reply->note.contains (juce::String (savedKey)));
    }
    std::promise<void> written; // everything given to the worker before this is on the disk
    worker->post ([&written] { written.set_value(); });
    written.get_future().wait();

    juce::MemoryBlock project;
    processor.getStateInformation (project);
    const auto holdsKey = [] (const juce::MemoryBlock& bytes)
    {
        return std::string_view (static_cast<const char*> (bytes.getData()), bytes.getSize()).find (savedKey)
            != std::string_view::npos;
    };
    CHECK (project.getSize() > 0);
    CHECK_FALSE (holdsKey (project));

    int logs = 0, presets = 0;
    for (const auto& file : temp.folder.findChildFiles (juce::File::findFiles, true))
    {
        juce::MemoryBlock bytes;
        REQUIRE (file.loadFileAsData (bytes));
        INFO (file.getFullPathName());
        CHECK_FALSE (holdsKey (bytes));
        logs += file.hasFileExtension ("jsonl") ? 1 : 0;
        presets += file.getFileName() == "info.json" ? 1 : 0;
    }
    CHECK (logs > 0); // there was something to search
    CHECK (presets == 1);
}

#if JUCE_LINUX
TEST_CASE ("without libsecret the plugin works, and says what to install", "[engine][keys]")
{
    const auto store = storage::systemKeyStore ("SYNOMBIE test", "no-such-library.so.0");
    CHECK_FALSE (store->has ("a test"));
    CHECK (store->read ("a test").unavailable);
    CHECK_THAT (store->read ("a test").problem, ContainsSubstring ("install libsecret"));
    CHECK_THAT (store->save ("a test", savedKey), ContainsSubstring ("install libsecret"));
    CHECK_THAT (store->remove ("a test"), ContainsSubstring ("install libsecret"));
}

// Hidden: CI runs it with no session bus, where a desktop would have a keyring.
TEST_CASE ("keychain: with libsecret but no keyring, a key is refused with a reason", "[.nokeyring]")
{
    const auto store = storage::systemKeyStore ("SYNOMBIE test");
    CHECK_FALSE (store->has ("a test"));
    CHECK (store->read ("a test").unavailable);
    CHECK_THAT (store->read ("a test").problem, ContainsSubstring ("No keyring answers"));
    CHECK_THAT (store->save ("a test", savedKey), ContainsSubstring ("did not save"));
}
#endif

// Hidden: it writes to the real keychain of whoever runs it, under a name of its own, and cleans up.
//   synombie_engine_tests "[.keychain]"
TEST_CASE ("keychain: a made-up key is saved, read, replaced and removed", "[.keychain]")
{
    const auto store = storage::systemKeyStore ("SYNOMBIE test");
    REQUIRE (store->remove ("a test").empty()); // also when there is none
    CHECK_FALSE (store->has ("a test"));
    CHECK (store->read ("a test").key.empty());
    CHECK (store->read ("a test").problem.empty());

    CHECK (store->save ("a test", savedKey).empty());
    CHECK (store->has ("a test"));
    CHECK_FALSE (store->has ("another test"));
    CHECK (store->read ("a test").key == savedKey);
    CHECK (store->save ("a test", variableKey).empty());
    CHECK (store->read ("a test").key == variableKey);

    CHECK (store->remove ("a test").empty());
    CHECK_FALSE (store->has ("a test"));
}
