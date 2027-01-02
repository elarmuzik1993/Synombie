// The one question of the first opening (MCP-05), on a fake runner: what it offers, what each answer does, and when it
// is not asked.
#include "synombie/ui/ConnectQuestion.h"
#include "synombie/ui/ModulationPanel.h"
#include "synombie/ui/SynthEditor.h"
#include "ui/ChatAreaFixture.h"
#include "ui/Pictures.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace synombie;
using engine::AgentApp;
using storage::ChatView;
using test::choicesWithoutKeys;
using test::click;

namespace
{
/** An instance on a computer where the question has not been answered. */
struct FirstTime : test::Instance
{
    FirstTime()
        : Instance (false)
    {
    }

    bool isAsked (ui::ChatArea& area)
    {
        return settles (area, [&area] { return area.getQuestion().isVisible(); });
    }

    /** Whether the area still does not ask once the apps have been looked for. */
    bool staysQuiet (ui::ChatArea& area)
    {
        if (! settles (area, [this] { return isSettled() && ! runner->commands().empty(); }))
            return false;
        area.refresh();
        return ! area.getQuestion().isVisible();
    }

    bool isSetUp (AgentApp app) const
    {
        return hub->getApps().status (app).state == engine::AgentApps::Status::State::setUp;
    }

    /** What an app that has this endpoint says when it is asked. */
    engine::ICommandRunner::Result listed (AgentApp app) const
    {
        const auto url = engine::endpointUrl (port);
        switch (app)
        {
            case AgentApp::claudeCode:
                return { true, false, 0,
                         "synombie:\n  Scope: User config\n  Status: Failed to connect\n  URL: " + url };
            case AgentApp::antigravity:
                return { true, false, 0, "synombie  http  enabled  " + url };
            case AgentApp::codex:
                break;
        }
        return { true, false, 0, "synombie\n  enabled: true\n  url: " + url + "?token=T&app=codex\n" };
    }
};

juce::String text (juce::Component& parent, const char* id)
{
    auto* found = test::findIn (parent, id);
    REQUIRE (found != nullptr);
    if (const auto* label = dynamic_cast<juce::Label*> (found))
        return label->getText();
    const auto* button = dynamic_cast<juce::Button*> (found);
    REQUIRE (button != nullptr);
    return button->getButtonText();
}

juce::TextEditor& prompt (ui::ChatArea& area)
{
    auto* editor = dynamic_cast<juce::TextEditor*> (test::findIn (area.getChatPanel(), "prompt"));
    REQUIRE (editor != nullptr);
    return *editor;
}

/** The same with the chat hidden, as it is on a new computer (CHT-06). */
struct HiddenChat : FirstTime
{
    HiddenChat() { settings->setChatOn (false); }

    /** Does the work of the editor's timer until the question is there. */
    bool comes (ui::SynthEditor& editor)
    {
        return test::waitUntil (
            [&editor]
            {
                editor.followChatSwitch();
                return editor.getChatArea().isAsking();
            });
    }

    /** Whether the apps have been looked for and the question still is not there. */
    bool staysAway (ui::SynthEditor& editor)
    {
        if (! test::waitUntil ([this] { return isSettled() && ! runner->commands().empty(); }))
            return false;
        editor.followChatSwitch();
        return ! editor.getChatArea().isAsking() && ! editor.getChatArea().isVisible();
    }
};

const juce::String connecting ("Connecting your AI apps. Press Connect to see how they are doing.");
} // namespace

TEST_CASE ("the question's words fit the apps found (MCP-05)", "[ui][connect][question]")
{
    const std::vector<AgentApp> one { AgentApp::codex }, two { AgentApp::claudeCode, AgentApp::codex },
        three { AgentApp::claudeCode, AgentApp::antigravity, AgentApp::codex };
    CHECK (ui::foundWords (one) == "Codex");
    CHECK (ui::foundWords (two) == "Claude Code and Codex");
    CHECK (ui::foundWords (three) == "Claude Code, Antigravity and Codex");
    CHECK (ui::connectWords (one) == "Connect Codex");
    CHECK (ui::connectWords (two) == "Connect both");
    CHECK (ui::connectWords (three) == "Connect all 3");

    const juce::SharedResourcePointer<ui::SharedLook> look;
    ui::ConnectQuestion question;
    question.setSize (ui::ChatPanel::preferredWidth, ui::ChatPanel::preferredHeight);
    for (const auto& apps : { one, { AgentApp::antigravity }, { AgentApp::claudeCode }, two, three })
    {
        question.ask (apps);
        CHECK (text (question, "found").contains (ui::foundWords (apps)));
        test::checkFits (question);
        question.say ("Another DAW already uses SYNOMBIE's address. Close SYNOMBIE there, then connect again.");
        test::checkFits (question);
    }
    question.ask (three);
    CHECK (text (question, "questionStatus").isEmpty()); // of the time before
    CHECK (text (question, "questionWords") == "Add SYNOMBIE to them, so that you can ask them for sounds?");
    question.ask (one);
    CHECK (text (question, "questionWords") == "Add SYNOMBIE to it, so that you can ask it for sounds?");
}

TEST_CASE ("one Connect adds SYNOMBIE to every app found (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.isAsked (area));
    CHECK_FALSE (area.getAppsView().isVisible());
    CHECK_FALSE (area.getChatPanel().isVisible());
    CHECK (text (area, "connectAll") == "Connect all 3");
    CHECK (i.changes().empty());
    CHECK_FALSE (i.hub->getServer().isRunning());
    CHECK_FALSE (i.settings->wasAskedToConnect());

    click (area, "connectAll");
    if (! i.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    CHECK (area.getAppsView().isVisible());
    CHECK_FALSE (area.getQuestion().isVisible());
    CHECK (i.settings->wasAskedToConnect());
    REQUIRE (i.settles (area, [&i] { return i.isSettled(); }));
    std::vector<engine::Command> adds;
    for (const auto& [app, program] :
         { std::pair (AgentApp::claudeCode, "/fake/claude"), std::pair (AgentApp::antigravity, "/fake/agy"),
           std::pair (AgentApp::codex, "/fake/codex") })
    {
        adds.push_back (engine::addCommand (app, program, engine::endpointUrl (i.port), i.hub->getToken()));
        CHECK (i.isSetUp (app));
    }
    CHECK (i.changes() == adds);
    CHECK (i.hub->getServer().isRunning());
}

TEST_CASE ("only apps that are not connected are offered (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    i.runner->answers = { i.listed (AgentApp::claudeCode) }; // it is asked first
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.isAsked (area));
    CHECK_FALSE (text (area, "found").contains ("Claude Code"));
    CHECK (text (area, "connectAll") == "Connect both");
    click (area, "connectAll");
    if (! i.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    REQUIRE (i.settles (area, [&i] { return i.isSettled(); }));
    CHECK (i.changes().size() == 2);
    for (const auto& command : i.changes())
        CHECK (command.front() != "/fake/claude");
}

TEST_CASE ("an app that fails does not stop the others (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.isAsked (area));
    i.runner->answers = { { true, false, 1, "no" } };
    click (area, "connectAll");
    if (! i.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    REQUIRE (i.settles (area, [&i] { return i.isSettled(); }));
    area.refresh();
    CHECK (i.changes().size() == 3);
    CHECK (text (area, "claudeCodeState") == "Could not connect");
    CHECK (text (area, "appsStatus").startsWith ("Claude Code refused the connection."));
    CHECK (i.isSetUp (AgentApp::antigravity));
    CHECK (i.isSetUp (AgentApp::codex));
}

TEST_CASE ("an app that is signed out is connected too (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    i.runner->antigravitySignIn = engine::SignIn::no;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.isAsked (area));
    click (area, "connectAll");
    if (! i.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    REQUIRE (i.settles (area, [&i] { return i.isSettled(); }));
    area.refresh();
    CHECK (i.isSetUp (AgentApp::antigravity));
    CHECK (text (area, "antigravityFirst") == "Sign in");
}

TEST_CASE ("Not now changes nothing and is remembered (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    {
        ui::ChatArea closed (i.synth, choicesWithoutKeys());
        REQUIRE (i.isAsked (closed));
    }
    CHECK_FALSE (i.settings->wasAskedToConnect()); // closing is no answer
    {
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        REQUIRE (i.isAsked (area));
        const auto before = i.runner->commands().size();
        click (area, "notNow");
        CHECK (area.getAppsView().isVisible());
        CHECK (text (area, "codexState") == "Ready. Press Connect");
        CHECK (i.settings->wasAskedToConnect());
        area.refresh();
        CHECK (i.isSettled());
        CHECK (i.runner->commands().size() == before); // the apps were looked for just now
    }
    ui::ChatArea later (i.synth, choicesWithoutKeys());
    CHECK (i.staysQuiet (later));
    CHECK (later.getAppsView().isVisible());
    CHECK (i.changes().empty());
    CHECK_FALSE (i.hub->getServer().isRunning());
}

TEST_CASE ("when the question is not asked (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    SECTION ("no app is found")
    {
        i.runner->hasClaude = i.runner->hasAntigravity = i.runner->hasCodex = false;
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        REQUIRE (i.settles (area, [&i, &area] { return area.getAppsView().isVisible() && i.isSettled(); }));
        area.refresh();
        CHECK_FALSE (area.getQuestion().isVisible());
    }
    SECTION ("all are set up")
    {
        i.runner->answers = { i.listed (AgentApp::claudeCode), i.listed (AgentApp::antigravity),
                              i.listed (AgentApp::codex) };
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        CHECK (i.staysQuiet (area));
        CHECK (i.isSetUp (AgentApp::codex));
    }
    SECTION ("the chat is hidden and the question has been answered")
    {
        REQUIRE (i.settings->setChatOn (false));
        REQUIRE (i.settings->setAskedToConnect (true));
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        area.refresh();
        CHECK (i.isSettled());
        CHECK (i.runner->commands().empty()); // a hidden chat looks for nothing (CHT-06)
        CHECK_FALSE (area.isAsking());
        REQUIRE (i.settings->setAskedToConnect (false));
    }
    SECTION ("there is a conversation")
    {
        i.store->asksTheUser = true; // the turn waits for its key: nothing goes out to any provider
        REQUIRE (i.synth.getChat().send ("openrouter", "http://127.0.0.1:9/v1", "test-model", "darker", {}));
        i.synth.getChat().cancel();
        i.store->asksTheUser = false;
        REQUIRE (test::waitUntil ([&i] { return ! i.synth.getChat().isBusy(); }));
        REQUIRE_FALSE (i.synth.getChat().turns().empty());
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        CHECK (i.isSettled());
        CHECK (i.runner->commands().empty()); // nothing to look for
        CHECK_FALSE (area.getQuestion().isVisible());
        CHECK (area.getChatPanel().isVisible());
    }
    SECTION ("the endpoint is on another port")
    {
        juce::StreamingSocket otherDaw;
        REQUIRE (otherDaw.createListener (i.port, "127.0.0.1"));
        i.hub->switchOn (true);
        REQUIRE (i.hub->getServer().isRunning());
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        CHECK (i.staysQuiet (area));
    }
    CHECK_FALSE (i.settings->wasAskedToConnect());
    CHECK (i.changes().empty());
}

TEST_CASE ("with the address taken the question stays and says why (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.isAsked (area));
    {
        juce::StreamingSocket otherDaw;
        REQUIRE (otherDaw.createListener (i.port, "127.0.0.1"));
        click (area, "connectAll");
        area.refresh();
        CHECK (area.getQuestion().isVisible());
        CHECK (text (area, "questionStatus")
               == "Another DAW already uses SYNOMBIE's address. Close SYNOMBIE there, then connect again.");
        CHECK (i.isSettled());
        CHECK (i.changes().empty());
        CHECK_FALSE (i.hub->getServer().isRunning());
        CHECK_FALSE (i.settings->wasAskedToConnect());
    }
    click (area, "connectAll"); // the other DAW is closed
    if (! i.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    CHECK (i.settings->wasAskedToConnect());
}

TEST_CASE ("the question does not interrupt (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    i.runner->hangs = true;
    const auto lookEnds = [&i] (ui::ChatArea& area)
    {
        i.runner->hangs = false;
        return i.staysQuiet (area);
    };
    SECTION ("a message that is being typed")
    {
        i.store->keys["openrouter"] = "k";
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        REQUIRE (i.settles (area, [&area] { return area.getChatPanel().isVisible(); }));
        CHECK_FALSE (area.getChatPanel().isInUse());
        prompt (area).setText ("a dark", false);
        CHECK (area.getChatPanel().isInUse());
        CHECK (lookEnds (area));
        CHECK (area.getChatPanel().isVisible());
        prompt (area).clear(); // nor later in this window
        area.refresh();
        CHECK_FALSE (area.getQuestion().isVisible());
    }
    SECTION ("a button pressed in a row")
    {
        i.runner->hasClaude = false; // its row offers its page while the others are looked for
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        area.getAppsView().getRows().onOpen = [] (const juce::URL&) {};
        REQUIRE (i.settles (
            area,
            [&area] { return area.getAppsView().isVisible() && text (area, "claudeCodeFirst") == "Get Claude Code"; }));
        click (area, "claudeCodeFirst");
        CHECK (lookEnds (area));
        CHECK (area.getAppsView().isVisible());
    }
    SECTION ("the way to the chat")
    {
        ui::ChatArea area (i.synth, choicesWithoutKeys());
        REQUIRE (i.settles (area, [&area] { return area.getAppsView().isVisible(); }));
        click (area, "useChat");
        CHECK (lookEnds (area));
        CHECK (area.getChatPanel().isVisible());
    }
    CHECK_FALSE (i.settings->wasAskedToConnect());
}

TEST_CASE ("a second window does not make the question blink (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.isAsked (area));

    i.runner->hangs = true;
    engine::SynthProcessor other { i.settings, nullptr, nullptr, i.keys, i.hub };
    ui::ChatArea second (other, choicesWithoutKeys()); // looks for the apps too
    REQUIRE_FALSE (i.isSettled());
    area.refresh();
    CHECK (area.getQuestion().isVisible());

    SECTION ("an answer in one window counts in both")
    {
        i.runner->hangs = false;
        REQUIRE (i.isAsked (second));
        click (second, "notNow");
        area.refresh();
        CHECK_FALSE (area.getQuestion().isVisible());
        CHECK (area.getAppsView().isVisible());
    }
    SECTION ("Connect is not lost while the other window looks")
    {
        click (area, "connectAll");
        i.runner->hangs = false;
        if (! i.hub->hasUsualPort())
            SKIP ("the port was taken meanwhile");
        REQUIRE (i.settles (area, [&i] { return i.isSettled(); }));
        CHECK (i.changes().size() == 3);
        for (const auto app : engine::agentApps)
            CHECK (i.isSetUp (app));
    }
}

TEST_CASE ("apps that were connected meanwhile are left alone by the question (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    REQUIRE (i.isAsked (area));
    REQUIRE (i.hub->connectApp (AgentApp::claudeCode).isEmpty()); // from the Connect panel
    REQUIRE (test::waitUntil ([&i] { return i.isSettled(); }));
    REQUIRE (i.changes().size() == 1);

    SECTION ("one of them")
    {
        area.refresh();
        CHECK (area.getQuestion().isVisible());
        click (area, "connectAll");
        REQUIRE (i.settles (area, [&i] { return i.isSettled(); }));
        CHECK (i.changes().size() == 3);
    }
    SECTION ("all of them: nothing is left to ask")
    {
        i.hub->connectApp (AgentApp::antigravity);
        i.hub->connectApp (AgentApp::codex);
        REQUIRE (test::waitUntil ([&i] { return i.isSettled(); }));
        area.refresh();
        CHECK_FALSE (area.getQuestion().isVisible());
        CHECK (area.getAppsView().isVisible());
        CHECK_FALSE (i.settings->wasAskedToConnect());
    }
}

TEST_CASE ("with a key the chat follows the answer (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    i.store->keys["openrouter"] = "k";
    ui::ChatArea area (i.synth, choicesWithoutKeys());
    juce::StringArray said;
    area.onMessage = [&said] (const juce::String& words) { said.add (words); };
    REQUIRE (i.isAsked (area));
    SECTION ("Connect")
    {
        REQUIRE (i.settles (area, [&i] { return ui::anyKey (choicesWithoutKeys(), *i.keys) == ui::KeyKnown::some; }));
        click (area, "connectAll");
        if (! i.hub->hasUsualPort())
            SKIP ("the port was taken meanwhile");
        CHECK (said == juce::StringArray (connecting));
    }
    SECTION ("Not now")
    {
        click (area, "notNow");
        CHECK (said.isEmpty());
    }
    CHECK (i.settles (area, [&area] { return area.getChatPanel().isVisible(); }));
    CHECK (i.store->reads == 0);
}

TEST_CASE ("an answer that cannot be saved still holds, and says so (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    const auto blocked = juce::File::createTempFile ("synombie-settings");
    REQUIRE (blocked.replaceWithText ("a file where the folder should be"));
    const auto settings = std::make_shared<storage::UserSettings> (blocked.getChildFile ("settings.json"));
    settings->setChatOn (true);
    engine::SynthProcessor synth { settings, nullptr, nullptr, i.keys, i.hub };
    ui::ChatArea area (synth, choicesWithoutKeys());
    juce::String said;
    area.onMessage = [&said] (const juce::String& words) { said = words; };
    REQUIRE (i.isAsked (area));
    click (area, "notNow");
    CHECK (said == "This choice could not be saved: it lasts until the host closes.");
    area.refresh();
    CHECK_FALSE (area.getQuestion().isVisible());
    blocked.deleteFile();
}

TEST_CASE ("closing the window while the apps are connected is safe (MCP-05)", "[ui][connect][question]")
{
    FirstTime i;
    auto editor = std::make_unique<ui::SynthEditor> (i.synth);
    REQUIRE (test::waitUntil (
        [&editor]
        {
            editor->followChatSwitch(); // its timer's work
            return editor->getChatArea().getQuestion().isVisible();
        }));
    i.runner->hangs = true;
    click (editor->getChatArea(), "connectAll");
    if (! i.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    REQUIRE (test::waitUntil ([&i] { return i.changes().size() == 1; }));
    editor.reset();
    i.runner->hangs = false;
    REQUIRE (test::waitUntil ([&i] { return i.isSettled(); }));
    CHECK (i.changes().size() == 3);
}

TEST_CASE ("with the chat hidden the question comes up over the cards (MCP-05)", "[ui][connect][question]")
{
    HiddenChat i;
    i.runner->hangs = true; // or the apps may be found before the window is open
    ui::SynthEditor editor (i.synth);
    auto& content = editor.getContent();
    auto& area = editor.getChatArea();
    const auto& knobs = editor.getKnobPage();
    CHECK_FALSE (area.isVisible());
    i.runner->hangs = false;
    REQUIRE (i.comes (editor));

    CHECK (area.isVisible());
    CHECK (area.getWidth() == 360);
    CHECK (area.getHeight() == ui::ConnectQuestion::preferredHeight);
    CHECK (area.getRight() == knobs.getRight());
    CHECK (area.getY() == knobs.getY());
    CHECK (content.getLocalBounds().contains (area.getBounds()));
    CHECK (content.getIndexOfChildComponent (&area) > content.getIndexOfChildComponent (&knobs));
    CHECK (knobs.getWidth() == 1236);
    CHECK (area.getQuestion().getBounds() == area.getLocalBounds());
    CHECK_FALSE (area.getChatPanel().isVisible());
    CHECK_FALSE (area.getAppsView().isVisible());
    CHECK_FALSE (i.synth.getChat().isOn());
    test::checkFits (area.getQuestion());
    area.getQuestion().say ("Another DAW already uses SYNOMBIE's address. Close SYNOMBIE there, then connect again.");
    test::checkFits (area.getQuestion());
}

TEST_CASE ("its answer takes it away from the cards (MCP-05)", "[ui][connect][question]")
{
    HiddenChat i;
    ui::SynthEditor editor (i.synth);
    auto& content = editor.getContent();
    REQUIRE (i.comes (editor));
    SECTION ("Connect")
    {
        click (content, "connectAll");
        if (! i.hub->hasUsualPort())
            SKIP ("the port was taken meanwhile");
        CHECK (text (content, "status") == connecting);
        editor.followChatSwitch();
        CHECK (text (content, "status") == connecting); // the going of the question says nothing
        REQUIRE (test::waitUntil ([&i] { return i.isSettled(); }));
        CHECK (i.changes().size() == 3);
    }
    SECTION ("Not now")
    {
        click (content, "notNow");
        CHECK (text (content, "status") == "Press Connect when you want to add your AI apps.");
        CHECK (i.changes().empty());
    }
    editor.followChatSwitch();
    CHECK_FALSE (editor.getChatArea().isVisible());
    CHECK (editor.getKnobPage().getWidth() == 1236);
    CHECK_FALSE (i.synth.getChat().isOn());
    CHECK (i.settings->wasAskedToConnect());

    // What was found then is old by the time the chat is switched on (CHT-07).
    const auto looked = i.runner->commands().size();
    i.synth.getChat().setOn (true);
    editor.followChatSwitch();
    REQUIRE (test::waitUntil ([&i, looked] { return i.runner->commands().size() > looked; }));
    REQUIRE (test::waitUntil ([&i] { return i.isSettled(); }));
}

TEST_CASE ("with the chat hidden the question waits while the user is busy (MCP-05)", "[ui][connect][question]")
{
    HiddenChat i;
    i.runner->hangs = true;
    {
        ui::SynthEditor editor (i.synth);
        auto& content = editor.getContent();
        SECTION ("in the Save box")
        {
            click (content, "saveSound");
        }
        SECTION ("in the Connect panel")
        {
            click (content, "connect");
        }
        SECTION ("drawing an LFO")
        {
            click (content, "edit.lfo1");
        }
        i.runner->hangs = false;
        CHECK (i.staysAway (editor));
        editor.getSavePanel().setVisible (false);
        editor.getMcpPanel().setVisible (false);
        editor.getLfoDrawingPanel().setVisible (false);
        CHECK (i.staysAway (editor)); // nor later in this window
    }
    CHECK_FALSE (i.settings->wasAskedToConnect());
    ui::SynthEditor next (i.synth);
    CHECK (i.comes (next));
}

TEST_CASE ("the question does not come up under a mouse that is turning a knob (MCP-05)", "[ui][connect][question]")
{
    HiddenChat i;
    ui::SynthEditor editor (i.synth);
    const juce::ScopedValueSetter<juce::ModifierKeys> held (
        juce::ModifierKeys::currentModifiers, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
    CHECK (i.staysAway (editor));
    juce::ModifierKeys::currentModifiers = {};
    CHECK (i.comes (editor)); // once it is let go
}

TEST_CASE ("the question does not come up over a value that is being typed (MCP-05)", "[ui][connect][question]")
{
    HiddenChat i;
    ui::SynthEditor editor (i.synth);
    auto* cutoff = editor.getKnobPage().findControl ("filter.cutoff_hz");
    REQUIRE (cutoff != nullptr);
    juce::Label* value = nullptr;
    for (auto* child : cutoff->getChildren())
        if (auto* label = dynamic_cast<juce::Label*> (child))
            value = label;
    REQUIRE (value != nullptr);
    value->showEditor();
    REQUIRE (value->isBeingEdited());
    CHECK (i.staysAway (editor));
    CHECK (value->isBeingEdited());
    value->hideEditor (true);
    CHECK (i.comes (editor)); // once it is typed
}

TEST_CASE ("switching the chat on moves the question into its column (MCP-05)", "[ui][connect][question]")
{
    HiddenChat i;
    ui::SynthEditor editor (i.synth);
    REQUIRE (i.comes (editor));
    auto& area = editor.getChatArea();
    i.synth.getChat().setOn (true);
    editor.followChatSwitch();
    CHECK (area.isAsking());
    CHECK (area.getX() >= editor.getKnobPage().getRight());
    CHECK (area.getHeight() >= ui::ChatPanel::preferredHeight);

    i.synth.getChat().setOn (false); // and back
    editor.followChatSwitch();
    CHECK (area.isAsking());
    CHECK (area.getHeight() == ui::ConnectQuestion::preferredHeight);
    CHECK (editor.getKnobPage().getWidth() == 1236);
}

TEST_CASE ("pictures of the first question", "[.pictures]")
{
    HiddenChat i;
    ui::SynthEditor editor (i.synth);
    REQUIRE (i.comes (editor));
    test::writePictures (editor, "question");
}
