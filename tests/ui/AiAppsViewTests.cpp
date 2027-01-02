// The AI apps in the chat's place (CHT-07), on a fake runner: the next step for each app, and a first sound to ask for.
#include "synombie/ui/AiAppsView.h"
#include "synombie/ui/ChatPanel.h"
#include "synombie/ui/ModulationPanel.h"
#include "ui/ConnectFixture.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace synombie;

namespace
{
struct View
{
    View()
    {
        view.setSize (ui::ModulationPanel::preferredWidth, ui::ChatPanel::preferredHeight);
        view.onCopy = [this] (const juce::String& text) { copied = text; };
        open();
    }

    void open()
    {
        view.reopen();
        settle();
    }

    void settle()
    {
        REQUIRE (test::waitUntil ([this] { return apps.isSettled(); }));
        view.refresh();
    }

    void click (const char* id)
    {
        auto* button = dynamic_cast<juce::Button*> (test::findIn (view, id));
        REQUIRE (button != nullptr);
        button->onClick();
    }

    juce::String text (const char* id)
    {
        auto* label = dynamic_cast<juce::Label*> (test::findIn (view, id));
        REQUIRE (label != nullptr);
        return label->getText();
    }

    test::FakeApps apps;
    ui::AiAppsView view { *apps.hub };
    juce::String copied;
};
} // namespace

TEST_CASE ("the AI apps' view offers the next step and a first sound (CHT-07)", "[ui][connect]")
{
    View v;
    CHECK (v.text ("claudeCodeState") == "Ready. Press Connect");
    CHECK (v.text ("appsStatus") == "Off. It turns on when you connect an app.");
    CHECK (v.text ("example")
           == "Open your AI app and describe your sound there.\n"
              "Example: \"Make a dark reese bass in SYNOMBIE\"");
    CHECK (v.apps.changes().empty());
    v.click ("claudeCodeFirst");
    CHECK (v.text ("claudeCodeState") == "Add SYNOMBIE to Claude Code?");
    CHECK (v.apps.changes().empty());
    v.click ("claudeCodeFirst");
    v.settle();
    if (! v.apps.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    CHECK (v.apps.changes().size() == 1);
    CHECK (v.text ("appsStatus") == "If the app does not know SYNOMBIE, restart it."); // what to ask is below it

    v.click ("copyExample");
    CHECK (v.copied == "Make a dark reese bass in SYNOMBIE");

    int saves = 0, libraries = 0, chats = 0;
    v.view.onSave = [&saves] { ++saves; };
    v.view.onLibrary = [&libraries] { ++libraries; };
    v.view.onUseChat = [&chats] { ++chats; };
    v.click ("appsSave");
    v.click ("appsLibrary");
    v.click ("useChat");
    CHECK (saves == 1);
    CHECK (libraries == 1);
    CHECK (chats == 1);
}

TEST_CASE ("a Connect that was pressed once can be taken back (MCP-05)", "[ui][connect]")
{
    View v;
    v.click ("codexFirst");
    REQUIRE (v.text ("codexState") == "Add SYNOMBIE to Codex?");
    auto* cancel = dynamic_cast<juce::Button*> (test::findIn (v.view, "codexSecond"));
    REQUIRE (cancel != nullptr);
    CHECK (cancel->isVisible());
    CHECK (cancel->getButtonText() == "Cancel");
    test::checkFits (v.view);

    v.click ("codexSecond");
    CHECK (v.text ("codexState") == "Ready. Press Connect");
    CHECK_FALSE (cancel->isVisible());
    v.click ("codexFirst"); // asks again
    CHECK (v.text ("codexState") == "Add SYNOMBIE to Codex?");
    v.settle();
    CHECK (v.apps.changes().empty());
}

TEST_CASE ("the way to the chat says what the chat needs (CHT-07)", "[ui][connect]")
{
    View v;
    auto* link = dynamic_cast<juce::Button*> (test::findIn (v.view, "useChat"));
    REQUIRE (link != nullptr);
    CHECK (link->getButtonText() == "Use the built-in chat (API key or local model)");
}

TEST_CASE ("the AI apps' view fits the chat's place, whatever it has to say (CHT-07)", "[ui][connect]")
{
    View v;
    using Result = engine::ICommandRunner::Result;
    const auto fails = GENERATE (Result { false, false, -1, {} }, // not started
                                 Result { true, true, -1, {} },   // no answer
                                 Result { true, false, 1, {} },   // refused
                                 Result { true, false, 0, {} });  // it went well
    const auto signedIn = GENERATE (engine::SignIn::yes, engine::SignIn::no);
    v.apps.runner->antigravitySignIn = signedIn;
    v.open();
    test::checkFits (v.view);

    v.apps.runner->answers = { fails };
    const auto* button = signedIn == engine::SignIn::no ? "antigravitySecond" : "antigravityFirst";
    v.click (button); // the second is "Connect anyway"
    v.click ("antigravityFirst");
    v.settle();
    test::checkFits (v.view);

    v.view.getRows().say ("Another DAW already uses SYNOMBIE's address. Close SYNOMBIE there, then connect again.");
    v.view.refresh();
    test::checkFits (v.view);
}
