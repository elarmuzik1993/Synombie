// The Connect panel (MCP-05): Claude Code and Antigravity are connected with a button that asks first. Each test has
// a fake runner and ports of its own, so none touches the user's apps, clipboard or a SYNOMBIE that is open.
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
                    if (const auto now = hub->getApps().status (app).state;
                        now == State::looking || now == State::working)
                        return false;
                return true;
            });
    }

    juce::TextButton& button (const char* id)
    {
        auto* found = dynamic_cast<juce::TextButton*> (panel.findChildWithID (id));
        REQUIRE (found != nullptr);
        return *found;
    }

    juce::String text (const char* id)
    {
        auto* found = dynamic_cast<juce::Label*> (panel.findChildWithID (id));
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
    CHECK (p.text ("claudeCodeState") == "Found on this computer");
    CHECK (p.text ("antigravityState") == "Found on this computer");
    CHECK (p.button ("antigravityConnect").isVisible());
    CHECK_FALSE (p.button ("antigravityTest").isVisible());
    CHECK_FALSE (p.isOn());
    CHECK (p.changes().empty());

    p.runner->hasAntigravity = false;
    p.open();
    CHECK (p.text ("antigravityState") == "Not found on this computer");
    CHECK_FALSE (p.button ("antigravityConnect").isVisible());
}

TEST_CASE ("an app is connected by a second press, not the first (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    auto& connect = p.button ("antigravityConnect");
    connect.onClick();
    CHECK (p.text ("antigravityState") == "Add SYNOMBIE to Antigravity?");
    CHECK (connect.getButtonText() == "Yes, add it");
    CHECK_FALSE (p.isOn());

    p.open(); // forgets the question
    CHECK (connect.getButtonText() == "Connect");
    connect.onClick();
    p.button ("claudeCodeConnect").onClick(); // one question at a time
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
    CHECK (p.text ("antigravityState") == "Added. Open a new chat in Antigravity.");
    CHECK (p.text ("status").startsWith ("Try asking: \"Make a dark reese bass in SYNOMBIE.\""));
    CHECK (connect.getButtonText() == "Connect again");
    CHECK (p.button ("antigravityTest").isVisible());

    p.hub->clientConnected ("antigravity-client");
    p.panel.refresh();
    CHECK (p.text ("antigravityState") == "Connected");

    p.button ("toggle").onClick();
    CHECK_FALSE (p.isOn());
    CHECK (p.text ("antigravityState") == "Set up, but SYNOMBIE is turned off");
    CHECK_FALSE (p.button ("antigravityTest").isVisible());
}

TEST_CASE ("while an app is being set up the panel says so, and then why it failed (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.runner->hangs = true;
    p.runner->answers = { { true, false, 1, "no" } };
    p.button ("claudeCodeConnect").onClick();
    p.button ("claudeCodeConnect").onClick();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    CHECK (p.text ("claudeCodeState") == "Connecting...");
    CHECK_FALSE (p.button ("claudeCodeConnect").isVisible());
    p.runner->hangs = false;
    p.settle();
    CHECK (p.text ("claudeCodeState") == "Found on this computer");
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

    p.button ("antigravityConnect").onClick();
    p.button ("antigravityConnect").onClick();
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
    p.button ("claudeCodeConnect").onClick();
    p.button ("claudeCodeConnect").onClick();
    p.settle();
    CHECK (p.text ("status").startsWith ("Claude Code refused"));
    CHECK_FALSE (allText (p.editor).contains (token));
}

TEST_CASE ("Test says whether the connection works (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    p.synth.renameInstance ("Bass");
    p.button ("antigravityConnect").onClick();
    p.button ("antigravityConnect").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    p.button ("antigravityTest").onClick();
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
    CHECK (p.text ("claudeCodeState") == "Found on this computer");
    CHECK (p.button ("claudeCodeConnect").isVisible());
}

TEST_CASE ("after a new token an app that still lists SYNOMBIE can be connected again (NFR-07)", "[ui][mcp][connect]")
{
    Panel p;
    p.button ("antigravityConnect").onClick();
    p.button ("antigravityConnect").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    p.button ("newToken").onClick();
    p.button ("newToken").onClick();
    const engine::ICommandRunner::Result listed { true, false, 0,
                                                  "synombie  http  enabled  " + engine::endpointUrl (p.port) };
    p.runner->answers = { { true, false, 1, {} }, listed }; // it has the address, and the old token
    p.open();
    CHECK (p.text ("antigravityState") == "Found on this computer");
    CHECK (p.button ("antigravityConnect").isVisible());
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
    auto& connect = p.button ("antigravityConnect");
    REQUIRE (connect.isVisible());
    CHECK (connect.getButtonText() == "Connect again");
    const auto before = p.runner->commands().size();
    connect.onClick();
    CHECK (p.text ("antigravityState") == "Connect Antigravity again?");
    CHECK (connect.getButtonText() == "Yes, connect");
    CHECK (p.runner->commands().size() == before);
    connect.onClick();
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
    connect ("claudeCodeConnect");
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    connect ("antigravityConnect");
    CHECK (p.text ("status").startsWith ("Antigravity refused"));
    connect ("antigravityConnect"); // well, this time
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

TEST_CASE ("the Connect panel speaks plainly and fits at every size (MCP-05)", "[ui][mcp][connect]")
{
    Panel p;
    const auto scale = GENERATE (0.6, 1.0, 1.5);
    const auto& content = p.editor.getContent();
    p.editor.setSize (juce::roundToInt (content.getWidth() * scale), juce::roundToInt (content.getHeight() * scale));
    p.button ("toggle").onClick();
    p.settle();
    p.button ("antigravityConnect").onClick();

    CHECK (content.getLocalBounds().contains (p.panel.getBounds()));
    std::vector<juce::Component*> shown;
    for (auto* child : p.panel.getChildren())
        if (child->isVisible())
        {
            INFO (child->getComponentID().toStdString());
            CHECK_FALSE (child->getBounds().isEmpty());
            CHECK (p.panel.getLocalBounds().contains (child->getBounds()));
            for (auto* other : shown)
                CHECK_FALSE (child->getBounds().intersects (other->getBounds()));
            shown.push_back (child);
        }
    for (auto* child : shown)
        if (auto* label = dynamic_cast<juce::Label*> (child))
            CHECK_FALSE (label->getText().contains ("MCP"));
}
