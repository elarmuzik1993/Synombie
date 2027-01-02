// The chat's on/off switch (RDD CHT-06): remembered, shared by every instance, and safe in the middle
// of a turn. Settings files are temporary ones, never the user's.
#include "fakes/FakeHttpClient.h"
#include "fakes/ScriptedModel.h"
#include "support/ChatOn.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/storage/UserSettings.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <memory>

using namespace synombie;
using namespace std::chrono_literals;
using Results = std::vector<test::ScriptedModel::Result>;
using Says = test::ScriptedModel::Says;

namespace
{
struct TemporaryFile
{
    juce::File folder = juce::File::createTempFile ("synombie-settings");
    juce::File file = folder.getChildFile ("SYNOMBIE").getChildFile ("settings.json");
    ~TemporaryFile() { folder.deleteRecursively(); }
};

Says closesTheFilter()
{
    return { "", { { "set_params", { { "changes", { { { "id", "filter.cutoff_hz" }, { "value", 900 } } } } } } } };
}

/** Changes the sound with its first request; the second hangs until it is cancelled. */
struct HangsSecond final : agent::IHttpClient
{
    agent::HttpResponse post (const agent::HttpRequest& request) override
    {
        return sent++ == 0 ? model.post (request) : slow.post (request);
    }
    void cancel() override { slow.cancel(); }
    test::ScriptedModel model { [] (const Results&, int) { return closesTheFilter(); } };
    test::FakeHttpClient slow { {}, 30s };
    std::atomic<int> sent { 0 };
};

struct Instance
{
    Instance (std::unique_ptr<agent::IHttpClient> client, std::shared_ptr<storage::UserSettings> settings)
        : chat (processor.getPatchBinding(), std::move (client),
                storage::PresetLibrary (storage::PresetLibrary::defaultFolder()), std::move (settings))
    {
    }

    bool send() { return chat.send ("ollama", "http://localhost:11434/v1", "test-model", "darker", {}); }
    std::string patch() { return processor.getPatchBinding().toPresetJson(); }

    engine::SynthProcessor processor;
    engine::ChatWorker chat;
};

template<typename Condition>
bool waitUntil (Condition condition)
{
    const auto until = std::chrono::steady_clock::now() + 10s;
    while (! condition() && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    return condition();
}
} // namespace

TEST_CASE ("the chat is hidden until the user asks for it (CHT-06)", "[storage][chat]")
{
    const TemporaryFile temp;
    {
        storage::UserSettings settings (temp.file);
        CHECK_FALSE (settings.isChatOn());
        CHECK_FALSE (temp.file.exists()); // looking makes nothing
        CHECK (settings.setChatOn (true));
    }
    CHECK (storage::UserSettings (temp.file).isChatOn());

    REQUIRE (temp.file.replaceWithText (R"({"chat": true, "later": 3})"));
    CHECK (storage::UserSettings (temp.file).isChatOn());
    CHECK (storage::UserSettings (temp.file).setChatOn (false));
    CHECK_FALSE (storage::UserSettings (temp.file).isChatOn());
    CHECK (temp.file.loadFileAsString().contains ("later")); // a newer version's setting stays

    for (const auto* without : { "", "not json", "[1]", R"({"chat": "yes"})", R"({"windowScale": 1.25})" })
    {
        REQUIRE (temp.file.replaceWithText (without));
        CHECK_FALSE (storage::UserSettings (temp.file).isChatOn());
    }
}

TEST_CASE ("the window's size is remembered beside the chat's switch", "[storage][ui]")
{
    const TemporaryFile temp;
    {
        storage::UserSettings settings (temp.file);
        CHECK (settings.getWindowScale() == Catch::Approx (1.0));
        CHECK (settings.setChatOn (true));
        CHECK (settings.setWindowScale (1.25));
    }
    CHECK (storage::UserSettings (temp.file).getWindowScale() == Catch::Approx (1.25));
    CHECK (storage::UserSettings (temp.file).isChatOn());
    REQUIRE (temp.file.replaceWithText (R"({"windowScale": "large"})"));
    CHECK (storage::UserSettings (temp.file).getWindowScale() == Catch::Approx (1.0));
}

TEST_CASE ("the choice between the chat and the AI apps is remembered (CHT-07)", "[storage][chat]")
{
    using storage::ChatView;
    const TemporaryFile temp;
    const auto reopened = [&temp] { return storage::UserSettings (temp.file).getChatView(); };
    storage::UserSettings settings (temp.file);
    CHECK (settings.getChatView() == ChatView::automatic);
    REQUIRE (settings.setChatOn (true));

    CHECK (settings.setChatView (ChatView::apps));
    CHECK (settings.getChatView() == ChatView::apps);
    CHECK (reopened() == ChatView::apps);
    CHECK (settings.setChatView (ChatView::chat));
    CHECK (reopened() == ChatView::chat);
    CHECK (storage::UserSettings (temp.file).isChatOn()); // the rest of the file stays

    for (const auto* other : { R"({"chatView": 7})", R"({"chatView": "x"})" })
    {
        REQUIRE (temp.file.replaceWithText (other));
        CHECK (reopened() == ChatView::automatic);
    }
}

TEST_CASE ("that the user answered the first question is remembered (MCP-05)", "[storage][question]")
{
    const TemporaryFile temp;
    const auto reopened = [&temp] { return storage::UserSettings (temp.file).wasAskedToConnect(); };
    storage::UserSettings settings (temp.file);
    CHECK_FALSE (settings.wasAskedToConnect());
    REQUIRE (settings.setChatOn (true));

    CHECK (settings.setAskedToConnect (true));
    CHECK (settings.wasAskedToConnect());
    CHECK (reopened());
    CHECK (storage::UserSettings (temp.file).isChatOn()); // the rest of the file stays

    for (const auto* other : { R"({"askedToConnect": false})", R"({"askedToConnect": "yes"})", "{}" })
    {
        REQUIRE (temp.file.replaceWithText (other));
        CHECK_FALSE (reopened());
    }
}

TEST_CASE ("every instance in the process shares one settings object", "[storage][chat]")
{
    const auto a = storage::UserSettings::shared(), b = storage::UserSettings::shared(); // reads only
    CHECK (a == b);
}

TEST_CASE ("a choice that cannot be written still holds, and says so", "[storage][chat]")
{
    const TemporaryFile temp;
    REQUIRE (temp.folder.replaceWithText ("a file where the folder should be"));
    storage::UserSettings settings (temp.file);
    CHECK_FALSE (settings.setChatOn (true));
    CHECK (settings.isChatOn());
}

TEST_CASE ("a chat that is off sends nothing", "[engine][chat]")
{
    auto client = std::make_unique<test::FakeHttpClient>();
    const auto* http = client.get();
    Instance a (std::move (client), test::settingsWithChat());

    a.chat.setOn (false);
    CHECK_FALSE (a.chat.isOn());
    CHECK_FALSE (a.send());
    CHECK (a.chat.turns().empty());
    CHECK (http->requests().empty()); // NFR-08
}

TEST_CASE ("switching off in the middle of a turn puts the patch back, in every instance", "[engine][chat]")
{
    const auto settings = test::settingsWithChat();
    auto client = std::make_unique<HangsSecond>();
    const auto* http = client.get();
    Instance a (std::move (client), settings);
    Instance b (std::make_unique<test::FakeHttpClient>(), settings);
    const auto before = a.patch();

    REQUIRE (a.send());
    REQUIRE (waitUntil ([&] { return http->sent == 2; }));
    CHECK (a.patch() != before);

    SECTION ("from its own editor")
    {
        a.chat.setOn (false);
    }
    SECTION ("from another instance's")
    {
        b.chat.setOn (false);
    }
    SECTION ("and on again before the turn has ended")
    {
        a.chat.setOn (false);
        a.chat.setOn (true);
    }
    REQUIRE (waitUntil ([&] { return ! a.chat.isBusy(); }));

    CHECK (a.patch() == before);
    CHECK_FALSE (a.chat.isUndecided());
    CHECK_FALSE (a.processor.getPatchBinding().patch().newestStep().has_value());
    REQUIRE (a.chat.turns().size() == 1); // the conversation is still there
    CHECK (a.chat.turns()[0].reply.note == "Cancelled.");
    CHECK (a.chat.turns()[0].state == engine::ChatWorker::Turn::State::rejected);
}

TEST_CASE ("switching off keeps changes that were waiting, as a new chat does", "[engine][chat]")
{
    const auto settings = test::settingsWithChat();
    Instance a (
        std::make_unique<test::ScriptedModel> ([] (const Results& results, int)
                                               { return results.empty() ? closesTheFilter() : Says { "Done." }; }),
        settings);
    REQUIRE (a.send());
    REQUIRE (waitUntil ([&] { return a.chat.isUndecided(); }));
    const auto heard = a.patch();

    settings->setChatOn (false); // as another instance would
    REQUIRE (waitUntil ([&] { return ! a.chat.isUndecided(); }));
    CHECK (a.patch() == heard);
    CHECK (a.processor.getPatchBinding().patch().newestStep().has_value());
}
