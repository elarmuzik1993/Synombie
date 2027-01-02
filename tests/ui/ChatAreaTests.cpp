// The chat's place (CHT-07): the built-in chat, or the user's AI apps while there is no API key. Keys, apps and
// settings are the tests' own.
#include "fakes/FakeKeyStore.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/ChatArea.h"
#include "synombie/ui/SynthEditor.h"
#include "ui/ConnectFixture.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <vector>

using namespace synombie;
using storage::ChatView;
using ui::KeyKnown;
using ui::Shows;

namespace
{
/** Every provider, as on a computer with no key in its environment. */
std::vector<engine::ProviderChoice> choicesWithoutKeys()
{
    auto choices = engine::providerChoices();
    for (auto& c : choices)
        c.keyIsSet = false;
    return choices;
}

void click (juce::Component& parent, const char* id)
{
    auto* button = dynamic_cast<juce::Button*> (test::findIn (parent, id));
    REQUIRE (button != nullptr);
    REQUIRE (button->onClick != nullptr);
    button->onClick();
}

/** An instance with the test's own key store, settings and apps. */
struct Instance : test::FakeApps
{
    bool settles (ui::ChatArea& area, const std::function<bool()>& isSo)
    {
        return test::waitUntil (
            [&]
            {
                area.refresh();
                return isSo();
            });
    }

    std::shared_ptr<test::FakeKeyStore::State> store = std::make_shared<test::FakeKeyStore::State>();
    std::shared_ptr<engine::KeyRing> keys = std::make_shared<engine::KeyRing> (
        std::make_unique<test::FakeKeyStore> (store), [] (const std::string&) { return std::string(); });
    std::shared_ptr<storage::UserSettings> settings = std::make_shared<storage::UserSettings>();
    engine::SynthProcessor synth { settings, nullptr, nullptr, keys, hub };
};
} // namespace

TEST_CASE ("what the chat's place shows (CHT-07)", "[ui][chat][connect]")
{
    struct Case
    {
        const char* what;
        ui::AreaFacts facts; // turn, conversation, apps asked for here, chosen, key
        Shows expected;
    };
    for (const auto& c : std::vector<Case> {
             { "no key and nothing chosen", { false, false, false, ChatView::automatic, KeyKnown::none }, Shows::apps },
             { "a key", { false, false, false, ChatView::automatic, KeyKnown::some }, Shows::chat },
             { "still looking", { false, false, false, ChatView::automatic, KeyKnown::unknown }, Shows::nothingYet },
             { "apps chosen, with a key", { false, false, false, ChatView::apps, KeyKnown::some }, Shows::apps },
             { "chat chosen, without one", { false, false, false, ChatView::chat, KeyKnown::none }, Shows::chat },
             { "chosen while looking", { false, false, false, ChatView::apps, KeyKnown::unknown }, Shows::apps },
             { "a conversation", { false, true, false, ChatView::automatic, KeyKnown::none }, Shows::chat },
             { "a conversation, apps chosen before",
               { false, true, false, ChatView::apps, KeyKnown::none },
               Shows::chat },
             { "a conversation, apps asked for here",
               { false, true, true, ChatView::apps, KeyKnown::some },
               Shows::apps },
             { "a turn to decide, apps asked for here",
               { true, true, true, ChatView::apps, KeyKnown::none },
               Shows::chat },
             { "then the chat in another window", { false, true, true, ChatView::chat, KeyKnown::some }, Shows::chat },
         })
    {
        INFO (c.what);
        CHECK (ui::whatToShow (c.facts) == c.expected);
    }
}

TEST_CASE ("a local model is no key, and looking for one asks the user nothing (CHT-07)", "[ui][chat][connect]")
{
    const auto store = std::make_shared<test::FakeKeyStore::State>();
    engine::KeyRing keys (std::make_unique<test::FakeKeyStore> (store));
    auto choices = choicesWithoutKeys();

    auto local = choices;
    std::erase_if (local, [] (const auto& c) { return c.keyVariable.isNotEmpty(); });
    REQUIRE (local.size() == 1); // Ollama
    CHECK (ui::anyKey (local, keys) == KeyKnown::none);

    CHECK (ui::anyKey (choices, keys) == KeyKnown::unknown);
    const auto last =
        std::find_if (choices.rbegin(), choices.rend(), [] (const auto& c) { return c.keyVariable.isNotEmpty(); });
    REQUIRE (last != choices.rend());
    store->keys[last->id.toStdString()] = "k";
    for (const auto& c : choices)
        if (c.keyVariable.isNotEmpty())
            keys.check (c.id.toStdString());
    CHECK (test::waitUntil ([&] { return ui::anyKey (choices, keys) == KeyKnown::some; }));
    CHECK (store->reads == 0);

    engine::KeyRing none;
    CHECK (ui::anyKey (choices, none) == KeyKnown::none);
    last->keyIsSet = true; // in the environment
    CHECK (ui::anyKey (choices, none) == KeyKnown::some);
}

TEST_CASE ("the chat's place follows a key saved or removed elsewhere (CHT-07)", "[ui][chat][connect]")
{
    Instance i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    const auto shows = [&area] { return std::pair (area.getChatPanel().isVisible(), area.getAppsView().isVisible()); };
    CHECK (i.settles (area, [&] { return shows() == std::pair (false, true); }));
    i.keys->save ("openrouter", "k");
    CHECK (i.settles (area, [&] { return shows() == std::pair (true, false); }));
    i.keys->remove ("openrouter");
    CHECK (i.settles (area, [&] { return shows() == std::pair (false, true); }));
    CHECK (i.store->reads == 0);
}

TEST_CASE ("two links switch between the chat and the apps, and it is remembered (CHT-07)", "[ui][chat][connect]")
{
    Instance i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.settles (area, [&] { return area.getAppsView().isVisible(); }));

    click (area, "useChat");
    CHECK (area.getChatPanel().isVisible());
    CHECK_FALSE (area.getAppsView().isVisible());
    CHECK (i.settings->getChatView() == ChatView::chat);

    engine::SynthProcessor other { i.settings, nullptr, nullptr, i.keys, i.hub };
    ui::SynthEditor window (other);
    CHECK (window.getChatPanel().isVisible());

    REQUIRE (i.settles (area, [&] { return area.getChatPanel().findChildWithID ("useApps")->isVisible(); }));
    click (area, "useApps");
    CHECK (area.getAppsView().isVisible());
    CHECK (i.settings->getChatView() == ChatView::apps);
    window.followChatSwitch(); // its timer's work
    CHECK_FALSE (window.getChatPanel().isVisible());
}

TEST_CASE ("the apps are looked for once each time they appear (CHT-07)", "[ui][chat][connect]")
{
    Instance i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    const auto looks = [&i]
    {
        const auto ran = i.runner->commands();
        return std::count (ran.begin(), ran.end(), engine::lookCommand (engine::AgentApp::codex, "/fake/codex"));
    };
    REQUIRE (i.settles (area, [&] { return area.getAppsView().isVisible() && looks() == 1 && i.isSettled(); }));
    for (int n = 0; n < 20; ++n)
        area.refresh();
    CHECK (i.isSettled());
    CHECK (looks() == 1);

    click (area, "useChat");
    area.refresh();
    CHECK (i.isSettled());
    click (area, "useApps");
    REQUIRE (i.settles (area, [&] { return i.isSettled(); }));
    CHECK (looks() == 2);
    CHECK (i.changes().empty());
}

TEST_CASE ("with the chat switched off nothing is shown in its place or looked for (CHT-06)", "[ui][chat][connect]")
{
    Instance i;
    REQUIRE (i.settings->setChatOn (false));
    i.settings->setChatView (ChatView::apps);
    ui::SynthEditor editor (i.synth);
    editor.followChatSwitch();
    CHECK_FALSE (editor.getChatArea().isVisible());
    CHECK_FALSE (editor.getChatArea().getAppsView().isVisible());
    CHECK (i.isSettled());
    CHECK (i.runner->commands().empty());

    i.synth.getChat().setOn (true);
    editor.followChatSwitch();
    CHECK (editor.getChatArea().getAppsView().isVisible());
    CHECK (test::waitUntil ([&i] { return i.isSettled() && ! i.runner->commands().empty(); }));
}

TEST_CASE ("Save and Library in the apps' view do what the header's do (CHT-07)", "[ui][chat][connect]")
{
    Instance i;
    i.settings->setChatView (ChatView::apps);
    ui::SynthEditor editor (i.synth);
    auto* library = dynamic_cast<juce::Button*> (editor.getContent().findChildWithID ("library"));
    REQUIRE (library != nullptr);
    int opened = 0;
    library->onClick = [&opened] { ++opened; };

    click (editor.getChatArea(), "appsSave");
    CHECK (editor.getSavePanel().isVisible());
    click (editor.getChatArea(), "appsLibrary");
    CHECK (opened == 1);
}

namespace
{
/** Starts a turn that waits for its key, so nothing goes out to any provider. */
void startTurn (Instance& i)
{
    i.store->asksTheUser = true;
    REQUIRE (i.synth.getChat().send ("openrouter", "http://127.0.0.1:9/v1", "test-model", "darker", {}));
    REQUIRE (i.synth.getChat().isBusy());
}

/** Ends it: what is left is a conversation. */
void endTurn (Instance& i)
{
    i.synth.getChat().cancel();
    i.store->asksTheUser = false;
    REQUIRE (test::waitUntil ([&i] { return ! i.synth.getChat().isBusy(); }));
    REQUIRE_FALSE (i.synth.getChat().turns().empty());
}
} // namespace

TEST_CASE ("New chat leaves the chat where it is (CHT-07)", "[ui][chat][connect]")
{
    Instance i;
    startTurn (i);
    endTurn (i);
    i.settings->setChatView (ChatView::apps); // in another window, or before this one was opened
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (area.getChatPanel().isVisible());

    area.getChatPanel().refresh();
    click (area, "newChat");
    REQUIRE (i.synth.getChat().turns().empty());
    area.refresh();
    CHECK (area.getChatPanel().isVisible());

    REQUIRE (i.settles (area, [&] { return area.getChatPanel().findChildWithID ("useApps")->isVisible(); }));
    click (area, "useApps"); // still the way to the apps
    CHECK (area.getAppsView().isVisible());
}

TEST_CASE ("a turn that runs is not hidden by a choice in another window (CHT-07)", "[ui][chat][connect]")
{
    Instance i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.settles (area, [&] { return area.getAppsView().isVisible(); }));
    click (area, "useChat");
    REQUIRE (i.settles (area, [&] { return area.getChatPanel().findChildWithID ("useApps")->isVisible(); }));
    click (area, "useApps"); // this window asked for the apps once
    REQUIRE (area.getAppsView().isVisible());

    startTurn (i);
    area.refresh();
    CHECK (area.getChatPanel().isVisible());
    endTurn (i);
    area.refresh();
    CHECK (area.getAppsView().isVisible()); // as was asked for here

    click (area, "useChat");
    i.settings->setChatView (ChatView::apps); // in another window: the conversation here stays in sight
    area.refresh();
    CHECK (area.getChatPanel().isVisible());
}

TEST_CASE ("the chat in the area offers the providers the area was given (CHT-07)", "[ui][chat][connect]")
{
    Instance i;
    auto local = choicesWithoutKeys();
    std::erase_if (local, [] (const auto& c) { return c.keyVariable.isNotEmpty(); });
    ui::ChatArea area (i.synth, local);
    const auto* provider = dynamic_cast<juce::ComboBox*> (area.getChatPanel().findChildWithID ("provider"));
    REQUIRE (provider != nullptr);
    CHECK (provider->getNumItems() == 1);
}
