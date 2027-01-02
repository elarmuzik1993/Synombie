// The Connect panel (MCP-05): Claude Code, Antigravity and Codex each have a line that says how they stand, and a
// button for the next step. Each test has a fake runner and ports of its own, so none touches the user's apps,
// clipboard or a SYNOMBIE that is open.
#include "fakes/FakeCommandRunner.h"
#include "synombie/engine/McpHub.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/McpPanel.h"
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace synombie;
using engine::AgentApp;
using State = engine::AgentApps::Status::State;

namespace
{
/** A port that is free now: these tests run side by side, and a DAW may hold the plugin's own. */
int freePort()
{
    juce::StreamingSocket socket;
    return socket.createListener (0, "127.0.0.1") ? socket.getBoundPort() : 47850;
}

/** The one with this id in it, however deep. */
juce::Component* findIn (juce::Component& parent, const char* id)
{
    if (auto* found = parent.findChildWithID (id))
        return found;
    for (auto* child : parent.getChildren())
        if (auto* found = findIn (*child, id))
            return found;
    return nullptr;
}

/** The panel in an editor, on a hub with a fake runner. */
struct Panel
{
    Panel()
    {
        panel.onCopy = [this] (const juce::String& text) { copied = text; };
        open();
    }

    void open()
    {
        panel.setVisible (true);
        panel.reopen();
        settle();
    }

    /** Waits for the worker, with the message loop running. */
    void until (const std::function<bool()>& isSo)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds (5);
        while (! isSo() && std::chrono::steady_clock::now() < end)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
        panel.refresh();
    }

    void settle()
    {
        until (
            [this]
            {
                for (const auto app : engine::agentApps)
                    if (const auto now = hub->getApps().status (app);
                        now.state == State::looking || now.state == State::working || now.signingIn)
                        return false;
                return true;
            });
    }

    juce::TextButton& button (const char* id)
    {
        auto* found = dynamic_cast<juce::TextButton*> (findIn (panel, id));
        REQUIRE (found != nullptr);
        return *found;
    }

    juce::String text (const char* id)
    {
        auto* found = dynamic_cast<juce::Label*> (findIn (panel, id));
        REQUIRE (found != nullptr);
        return found->getText();
    }

    bool isOn() const { return hub->getServer().isRunning(); }

    /** The commands that change an app's settings; the others only ask. */
    std::vector<engine::Command> changes() const
    {
        std::vector<engine::Command> found;
        for (const auto& command : runner->commands())
            if (command[2] == "add" || command[2] == "remove")
                found.push_back (command);
        return found;
    }

    const int port = freePort();
    std::shared_ptr<test::FakeCommandRunner::State> runner = std::make_shared<test::FakeCommandRunner::State>();
    std::shared_ptr<engine::McpHub> hub = std::make_shared<engine::McpHub> (
        std::make_shared<storage::UserSettings>(), std::make_shared<storage::McpToken>(),
        std::make_shared<engine::AgentApps> (std::make_unique<test::FakeCommandRunner> (runner)), port);
    engine::SynthProcessor synth { std::make_shared<storage::UserSettings>(), nullptr, nullptr,
                                   std::make_shared<engine::KeyRing>(), hub };
    ui::SynthEditor editor { synth };
    ui::McpPanel& panel = editor.getMcpPanel();
    juce::String copied;
};

/** Everything a person or a screen reader can find in it. */
juce::String allText (juce::Component& c)
{
    auto text = c.getTitle() + "\n" + c.getDescription() + "\n" + c.getHelpText() + "\n" + c.getName() + "\n";
    if (auto* client = dynamic_cast<juce::SettableTooltipClient*> (&c))
        text << client->getTooltip() << "\n";
    if (auto* label = dynamic_cast<juce::Label*> (&c))
        text << label->getText() << "\n";
    if (auto* button = dynamic_cast<juce::Button*> (&c))
        text << button->getButtonText() << "\n";
    if (auto* editor = dynamic_cast<juce::TextEditor*> (&c))
        text << editor->getText() << "\n";
    for (auto* child : c.getChildren())
        text << allText (*child);
    return text;
}
} // namespace

TEST_CASE ("opening the Connect panel looks for the apps and changes nothing (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    CHECK (p.text ("claudeCodeState") == "Ready. Press Connect");
    CHECK (p.text ("antigravityState") == "Ready. Press Connect");
    CHECK (p.button ("antigravityFirst").isVisible());
    CHECK_FALSE (p.button ("antigravitySecond").isVisible());
    CHECK_FALSE (p.isOn());
    CHECK (p.changes().empty());

    p.runner->hasAntigravity = false;
    p.open();
    CHECK (p.text ("antigravityState") == "Not installed");
    CHECK (p.button ("antigravityFirst").getButtonText() == "Get Antigravity");
}

TEST_CASE ("an app is connected by a second press, not the first (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    auto& connect = p.button ("antigravityFirst");
    connect.onClick();
    CHECK (p.text ("antigravityState") == "Add SYNOMBIE to Antigravity?");
    CHECK (connect.getButtonText() == "Yes, add it");
    CHECK_FALSE (p.isOn());

    p.open(); // forgets the question
    CHECK (connect.getButtonText() == "Connect");
    connect.onClick();
    p.button ("claudeCodeFirst").onClick(); // one question at a time
    CHECK (connect.getButtonText() == "Connect");
    CHECK (p.changes().empty());

    connect.onClick();
    connect.onClick();
    p.settle();
    REQUIRE (p.isOn());
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    CHECK (p.changes()
           == std::vector<engine::Command> { engine::addCommand (AgentApp::antigravity, "/fake/agy",
                                                                 engine::endpointUrl (p.port), p.hub->getToken()) });
    CHECK (p.text ("antigravityState") == "Almost done. Open a new chat in Antigravity and ask for a sound");
    CHECK (p.text ("status").startsWith ("Try asking: \"Make a dark reese bass in SYNOMBIE.\""));
    CHECK (connect.getButtonText() == "Test");
    CHECK (p.button ("antigravitySecond").getButtonText() == "Connect again");

    p.hub->clientConnected ("antigravity-client");
    p.panel.refresh();
    CHECK (p.text ("antigravityState") == "Connected");

    p.button ("toggle").onClick();
    CHECK_FALSE (p.isOn());
    CHECK (p.text ("antigravityState") == "SYNOMBIE is turned off");
    CHECK_FALSE (p.button ("antigravitySecond").isVisible());
}

TEST_CASE ("Codex is connected like the others, its token in the address (MCP-05, NFR-07)", "[ui][mcp][connect]")
{
    Panel p;
    CHECK (p.text ("codexState") == "Ready. Press Connect");
    p.button ("codexFirst").onClick();
    CHECK (p.text ("codexState") == "Add SYNOMBIE to Codex?");
    CHECK (p.changes().empty());
    p.button ("codexFirst").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    const auto url = engine::endpointUrl (p.port);
    const auto token = p.hub->getToken();
    CHECK (p.changes()
           == std::vector<engine::Command> { engine::addCommand (AgentApp::codex, "/fake/codex", url, token) });
    CHECK (p.text ("codexState") == "Almost done. Open a new chat in Codex and ask for a sound");

    p.hub->clientConnected ("codex");
    p.panel.refresh();
    CHECK (p.text ("codexState") == "Connected");
    p.button ("codexCopy").onClick();
    CHECK (p.copied.contains (juce::String (token)));
    CHECK_FALSE (allText (p.panel).contains (juce::String (token)));

    // After a new token Codex still lists the address, with the old one in it
    p.hub->renewToken();
    p.runner->answers = { {},
                          {},
                          { true, false, 0, "synombie\n  enabled: true\n  url: " + url + "?token=old&app=codex\n" } };
    p.open();
    CHECK (p.text ("codexState") == "Connection expired. Connect again");
}

TEST_CASE ("after a restart Codex with an old token is not shown as set up (MCP-05, NFR-07)", "[ui][mcp][connect]")
{
    Panel p; // its hub has made no new token: that was before the restart
    p.button ("toggle").onClick();
    p.settle();
    const auto lists = [&p] (const std::string& token)
    {
        const auto address = engine::endpointUrl (p.hub->getServer().getPort()) + "?token=" + token + "&app=codex";
        p.runner->answers = { {}, {}, { true, false, 0, "synombie\n  enabled: true\n  url: " + address + "\n" } };
        p.open();
        return p.text ("codexState");
    };
    CHECK (lists ("old") == "Ready. Press Connect");
    CHECK (lists (p.hub->getToken()) == "Almost done. Open a new chat in Codex and ask for a sound");
}

TEST_CASE ("while an app is being set up the panel says so, and then why it failed (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.runner->hangs = true;
    p.runner->answers = { { true, false, 1, "no" } };
    p.button ("claudeCodeFirst").onClick();
    p.button ("claudeCodeFirst").onClick();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    CHECK (p.text ("claudeCodeState") == "Connecting...");
    CHECK_FALSE (p.button ("claudeCodeFirst").isVisible());
    p.runner->hangs = false;
    p.settle();
    CHECK (p.text ("claudeCodeState") == "Could not connect");
    CHECK (p.text ("status").startsWith ("Claude Code refused the connection."));
}

TEST_CASE ("when another DAW has the address, nothing is changed (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    juce::StreamingSocket otherDaw;
    REQUIRE (otherDaw.createListener (p.port, "127.0.0.1"));
    const juce::String why ("Another DAW already uses SYNOMBIE's address. Close SYNOMBIE there, then connect again.");
    const bool wasOn = GENERATE (false, true);
    if (wasOn)
        p.button ("toggle").onClick();
    REQUIRE (p.isOn() == wasOn);
    p.settle();

    p.button ("antigravityFirst").onClick();
    p.button ("antigravityFirst").onClick();
    CHECK (p.text ("status") == why);
    CHECK (p.isOn() == wasOn);
    p.settle();
    for (const auto& command : p.runner->commands())
        CHECK (command[2] != "add");
    if (wasOn)
    {
        p.button ("antigravityCopy").onClick();
        CHECK (p.copied.isEmpty()); // that address goes away with this DAW
        CHECK (p.text ("status") == why);
    }
}

TEST_CASE ("the line to copy goes to the clipboard, and its token nowhere else (MCP-05, NFR-07)", "[ui][mcp][connect]")
{
    Panel p;
    p.button ("antigravityCopy").onClick();
    CHECK (p.copied.isEmpty());
    CHECK (p.text ("status") == "Turn SYNOMBIE's connection on first.");
    CHECK_FALSE (p.isOn());

    p.button ("toggle").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    const juce::String token (p.hub->getToken());
    REQUIRE (token.isNotEmpty());
    CHECK_FALSE (allText (p.panel).contains (token));
    p.button ("antigravityCopy").onClick();
    CHECK (p.copied.contains (token));
    CHECK (p.copied.startsWith ("/fake/agy mcp add"));
    CHECK (p.text ("status") == "Copied. It holds a private code: paste it into a terminal only.");
    p.button ("claudeCodeCopy").onClick();
    CHECK (p.copied.startsWith ("/fake/claude mcp remove"));
    CHECK_FALSE (allText (p.panel).contains (token));

    p.runner->answers = { { true, false, 1, token.toStdString() } }; // an app that says it back
    p.button ("claudeCodeFirst").onClick();
    p.button ("claudeCodeFirst").onClick();
    p.settle();
    CHECK (p.text ("status").startsWith ("Claude Code refused"));
    CHECK_FALSE (allText (p.editor).contains (token));
}

TEST_CASE ("Test says whether the connection works (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.synth.renameInstance ("Bass");
    p.button ("antigravityFirst").onClick();
    p.button ("antigravityFirst").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    p.button ("antigravityFirst").onClick();
    CHECK (p.text ("status") == "Testing...");
    p.until ([&p] { return p.hub->getApps().testResult() != "Testing..."; });
    CHECK (p.text ("status") == "Works: Bass");
}

TEST_CASE ("a new token is asked for twice, and the apps are to be connected again (NFR-07)", "[ui][mcp][connect]")
{
    Panel p;
    CHECK_FALSE (p.button ("newToken").isVisible()); // nothing to cut off
    p.button ("toggle").onClick();
    p.settle();
    REQUIRE (p.isOn());
    p.hub->clientConnected ("claude-code");
    const auto first = p.hub->getToken();

    p.button ("newToken").onClick();
    CHECK (p.hub->getToken() == first); // only asked so far
    p.open();
    p.button ("newToken").onClick(); // and forgotten when the panel is opened again
    CHECK (p.hub->getToken() == first);
    p.button ("newToken").onClick();
    CHECK (p.hub->getToken() != first);
    CHECK (p.text ("claudeCodeState") == "Connection expired. Connect again");
    CHECK (p.button ("claudeCodeFirst").isVisible());
}

TEST_CASE ("after a new token an app that still lists SYNOMBIE can be connected again (NFR-07)", "[ui][mcp][connect]")
{
    Panel p;
    p.button ("antigravityFirst").onClick();
    p.button ("antigravityFirst").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    p.button ("newToken").onClick();
    p.button ("newToken").onClick();
    const engine::ICommandRunner::Result listed { true, false, 0,
                                                  "synombie  http  enabled  " + engine::endpointUrl (p.port) };
    p.runner->answers = { { true, false, 1, {} }, listed }; // it has the address, and the old token
    p.open();
    CHECK (p.text ("antigravityState") == "Connection expired. Connect again");
    CHECK (p.button ("antigravityFirst").isVisible());
}

TEST_CASE ("an app that is set up can be connected again, when asked twice (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.button ("toggle").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    p.hub->clientConnected ("antigravity-client");
    p.panel.refresh();
    auto& again = p.button ("antigravitySecond");
    REQUIRE (again.isVisible());
    CHECK (again.getButtonText() == "Connect again");
    const auto before = p.runner->commands().size();
    again.onClick();
    CHECK (p.text ("antigravityState") == "Connect Antigravity again?");
    CHECK (p.button ("antigravityFirst").getButtonText() == "Yes, connect");
    CHECK_FALSE (again.isVisible()); // one answer to one question
    CHECK (p.runner->commands().size() == before);
    p.button ("antigravityFirst").onClick();
    p.settle();
    CHECK (p.runner->commands().size() == before + 1);
}

TEST_CASE ("the status is about the app that was pressed last (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    const auto connect = [&p] (const char* id)
    {
        p.button (id).onClick();
        p.button (id).onClick();
        p.settle();
    };
    p.runner->answers = { { true, false, 1, "no" }, { true, false, 1, "no" } };
    connect ("claudeCodeFirst");
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    connect ("antigravityFirst");
    CHECK (p.text ("status").startsWith ("Antigravity refused"));
    connect ("antigravityFirst"); // well, this time
    CHECK (p.text ("status").startsWith ("Try asking"));
}

TEST_CASE ("with an app set up and SYNOMBIE off, the status names the button that helps (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.hub->clientConnected ("claude-code");
    p.panel.refresh();
    REQUIRE_FALSE (p.isOn());
    CHECK (p.text ("status") == "Off. Press Turn on to let your AI apps reach SYNOMBIE.");
}

TEST_CASE ("who is not signed in can sign in from the panel (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.runner->claudeSignIn = engine::SignIn::no;
    p.open();
    auto& first = p.button ("claudeCodeFirst");
    auto& second = p.button ("claudeCodeSecond");
    CHECK (p.text ("claudeCodeState") == "Sign-in needed");
    CHECK (first.getButtonText() == "Sign in");
    CHECK (first.getTitle() == "Sign in: Claude Code");
    CHECK (second.getButtonText() == "Connect anyway");

    p.runner->signInHangs = true;
    first.onClick();
    CHECK (p.text ("claudeCodeState") == "Finish signing in in your browser");
    CHECK (first.getButtonText() == "Cancel");
    CHECK_FALSE (second.isVisible());
    first.onClick();
    p.settle();
    CHECK (p.text ("claudeCodeState") == "Sign-in needed");

    p.runner->signInHangs = false;
    p.runner->signInEndsAs = engine::SignIn::no;
    first.onClick();
    p.settle();
    CHECK (p.text ("status") == "Sign-in did not finish. Try again, or sign in inside Claude Code.");

    p.runner->signInEndsAs = engine::SignIn::yes;
    first.onClick();
    p.settle();
    CHECK (p.text ("claudeCodeState") == "Ready. Press Connect");
    CHECK (first.getButtonText() == "Connect");
    CHECK (p.changes().empty());
    CHECK_FALSE (allText (p.editor).contains (test::FakeCommandRunner::email));
}

TEST_CASE ("a second sign-in waits for the first, and the panel says so (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.runner->claudeSignIn = p.runner->antigravitySignIn = engine::SignIn::no;
    p.runner->signInHangs = true;
    p.open();
    p.button ("claudeCodeFirst").onClick();
    p.button ("antigravityFirst").onClick();
    CHECK (p.text ("status") == "Finish signing in to Claude Code first, or cancel it.");
    CHECK (p.text ("antigravityState") == "Sign-in needed");

    p.runner->signInHangs = false;
    p.settle(); // Claude Code is signed in: nothing is left to wait for
    CHECK (p.text ("status") == "Off. It turns on when you connect an app.");
}

TEST_CASE ("why an app is red is told in every window (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.button ("toggle").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    p.runner->answers = { { false, false, -1, {} } };
    p.button ("claudeCodeFirst").onClick();
    p.button ("claudeCodeFirst").onClick();
    p.settle();
    REQUIRE (p.text ("claudeCodeState") == "Could not connect");

    ui::McpPanel another (p.synth); // as in a window that is opened later
    another.refresh();
    const auto* status = dynamic_cast<juce::Label*> (another.findChildWithID ("status"));
    REQUIRE (status != nullptr);
    CHECK (status->getText().startsWith ("SYNOMBIE could not start Claude Code's setup."));
}

TEST_CASE ("with its address taken, SYNOMBIE says so when turned on (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    juce::StreamingSocket otherDaw;
    REQUIRE (otherDaw.createListener (p.port, "127.0.0.1"));
    p.button ("toggle").onClick();
    p.settle();
    REQUIRE (p.isOn());
    CHECK (p.text ("status")
           == "Another DAW already uses SYNOMBIE's address. Close SYNOMBIE there, then connect again.");
}

TEST_CASE ("with no app connected the status claims no connection (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    CHECK (p.text ("status") == "Off. It turns on when you connect an app.");
    p.button ("toggle").onClick();
    p.settle();
    CHECK (p.text ("status") == "On. The button beside your app is the next step.");
    p.hub->clientConnected ("claude-code");
    p.panel.refresh();
    CHECK (p.text ("status") == "On. Your AI apps can reach every open SYNOMBIE.");
}

TEST_CASE ("who seems not signed in can connect all the same (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.runner->antigravitySignIn = engine::SignIn::no;
    p.open();
    p.button ("antigravitySecond").onClick();
    CHECK (p.text ("antigravityState") == "Add SYNOMBIE to Antigravity?");
    CHECK (p.changes().empty());
    p.button ("antigravityFirst").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    CHECK (p.changes().size() == 1);
    CHECK (p.text ("antigravityState") == "Sign-in needed");
    CHECK (p.button ("antigravitySecond").getButtonText() == "Connect again");
    CHECK (p.text ("status")
           == "SYNOMBIE is added to Antigravity. Sign in, or if Antigravity already works, ask it for a sound.");
}

TEST_CASE ("an app that is not there can be got, and is then looked for again (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    std::vector<juce::String> opened;
    p.panel.onOpen = [&opened] (const juce::URL& page) { opened.push_back (page.toString (true)); };
    p.runner->hasClaude = false;
    p.open();
    auto& first = p.button ("claudeCodeFirst");
    CHECK (first.getButtonText() == "Get Claude Code");
    first.onClick();
    CHECK (opened == std::vector<juce::String> { juce::String (std::string (engine::pageOf (AgentApp::claudeCode))) });
    CHECK (first.getButtonText() == "Check again");
    first.onClick();
    p.settle();
    CHECK (first.getButtonText() == "Check again"); // not there yet
    p.runner->hasClaude = true;
    first.onClick();
    p.settle();
    CHECK (p.text ("claudeCodeState") == "Ready. Press Connect");
    CHECK (opened.size() == 1);
}

TEST_CASE ("SYNOMBIE can be turned on from the row of an app that needs it (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.hub->clientConnected ("claude-code");
    p.panel.refresh();
    CHECK (p.text ("claudeCodeState") == "SYNOMBIE is turned off");
    p.button ("claudeCodeFirst").onClick();
    CHECK (p.isOn());
    CHECK (p.text ("claudeCodeState") == "Connected");
}

namespace
{
/** What the apps' rows can show, and how a test gets them there. */
enum class Shown
{
    ready,
    asked,
    gone,
    signedOut,
    unknown,
    signingIn,
    failed,
    almost,
    connected,
    expired,
    off
};

/** False when the test has to be skipped: the port was taken meanwhile. */
bool bringTo (Panel& p, Shown shows)
{
    using engine::SignIn;
    if (shows == Shown::gone)
        p.runner->hasClaude = p.runner->hasAntigravity = p.runner->hasCodex = false;
    if (shows == Shown::signedOut || shows == Shown::signingIn)
        p.runner->claudeSignIn = p.runner->antigravitySignIn = p.runner->codexSignIn = SignIn::no;
    if (shows == Shown::unknown)
        p.runner->claudeSignIn = p.runner->antigravitySignIn = p.runner->codexSignIn = SignIn::unknown;
    p.button ("toggle").onClick();
    p.settle();
    if (shows == Shown::asked)
        p.button ("antigravityFirst").onClick();
    if (shows == Shown::signingIn)
    {
        p.runner->signInHangs = true;
        p.button ("claudeCodeFirst").onClick();
    }
    if (shows == Shown::failed || shows == Shown::almost)
    {
        if (! p.hub->hasUsualPort())
            return false;
        if (shows == Shown::failed)
            p.runner->answers = { { false, false, -1, {} } };
        p.button ("claudeCodeFirst").onClick();
        p.button ("claudeCodeFirst").onClick();
        p.settle();
    }
    if (shows == Shown::connected || shows == Shown::expired || shows == Shown::off)
        for (const auto* name : { "claude-code", "antigravity", "codex" })
            p.hub->clientConnected (name);
    if (shows == Shown::expired)
        p.hub->renewToken();
    if (shows == Shown::off)
        p.hub->switchOn (false);
    p.panel.refresh();
    return true;
}

Shown anyShown()
{
    return GENERATE (Shown::ready, Shown::asked, Shown::gone, Shown::signedOut, Shown::unknown, Shown::signingIn,
                     Shown::failed, Shown::almost, Shown::connected, Shown::expired, Shown::off);
}

/** What a person sees in it: the rows' parts, not the rows as one. */
std::vector<juce::Component*> partsOf (juce::Component& parent)
{
    std::vector<juce::Component*> parts;
    for (auto* child : parent.getChildren())
        if (auto* rows = dynamic_cast<ui::AgentRows*> (child))
            for (auto* part : partsOf (*rows))
                parts.push_back (part);
        else if (child->isVisible())
            parts.push_back (child);
    return parts;
}

void checkFits (juce::Component& parent)
{
    std::vector<juce::Rectangle<int>> taken;
    for (auto* part : partsOf (parent))
    {
        INFO (part->getComponentID().toStdString());
        const auto bounds = parent.getLocalArea (part, part->getLocalBounds());
        CHECK_FALSE (bounds.isEmpty());
        CHECK (parent.getLocalBounds().contains (bounds));
        for (const auto& other : taken)
            CHECK_FALSE (bounds.intersects (other));
        taken.push_back (bounds);

        if (const auto* label = dynamic_cast<juce::Label*> (part))
        {
            INFO (label->getText());
            CHECK_FALSE (label->getText().contains ("MCP"));
            const auto room = label->getBorderSize().subtractedFrom (label->getLocalBounds());
            juce::AttributedString text;
            text.append (label->getText(), label->getFont());
            juce::TextLayout laidOut;
            laidOut.createLayout (text, static_cast<float> (room.getWidth()));
            CHECK (laidOut.getHeight() <= static_cast<float> (room.getHeight()));
        }
    }
}
} // namespace

TEST_CASE ("the Connect panel speaks plainly and fits at every size (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    const auto scale = GENERATE (0.6, 1.0, 1.5);
    const auto& content = p.editor.getContent();
    p.editor.setSize (juce::roundToInt (content.getWidth() * scale), juce::roundToInt (content.getHeight() * scale));
    const auto shows = anyShown();
    INFO ("state " << static_cast<int> (shows));
    if (! bringTo (p, shows))
        SKIP ("the port was taken meanwhile");
    CHECK (content.getLocalBounds().contains (p.panel.getBounds()));
    checkFits (p.panel);
}

TEST_CASE ("the apps' rows fit the chat's column (CHT-07)", "[ui][connect]")
{
    Panel p;
    const auto shows = anyShown();
    INFO ("state " << static_cast<int> (shows));
    if (! bringTo (p, shows))
        SKIP ("the port was taken meanwhile");

    using Layout = ui::AgentRows::Layout;
    ui::AgentRows rows (*p.hub, Layout::narrow);
    rows.setSize (ui::ModulationPanel::preferredWidth - 12, ui::AgentRows::heightFor (Layout::narrow));
    rows.refresh();
    if (shows == Shown::asked)
        dynamic_cast<juce::TextButton&> (*rows.findChildWithID ("antigravityFirst")).onClick();
    checkFits (rows);
}

TEST_CASE ("what the rows say of a failure holds wherever they are (CHT-07)", "[ui][connect]")
{
    Panel p;
    if (! bringTo (p, Shown::failed))
        SKIP ("the port was taken meanwhile");
    ui::AgentRows rows (*p.hub, ui::AgentRows::Layout::narrow);
    CHECK (rows.message()
           == "SYNOMBIE could not start Claude Code's setup. Copy its line from the Connect panel into a terminal "
              "instead.");
}
