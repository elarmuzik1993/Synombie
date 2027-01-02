#pragma once

#include "synombie/engine/McpHub.h"
#include "synombie/ui/AgentRow.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <optional>

namespace synombie::ui
{

/** The user's AI apps, a row each: how it stands, and a button for the next step (AgentRow.h): get it, sign in, or have
    the app's own command add SYNOMBIE, once the user has said yes (MCP-05). The Connect panel and the view without a key
    (CHT-07) both have them.

    Children carry component ids (claudeCode, antigravity or codex, with Name, State, First and Second behind) for tests
    and accessibility. Message thread. */
class AgentRows : public juce::Component
{
public:
    enum class Layout
    {
        wide,  // a line for each app, in the Connect panel
        narrow // the name over its line, in the chat's column
    };
    AgentRows (engine::McpHub& hub, Layout layout);

    static int heightFor (Layout layout);

    /** Shows everything as it is now; whoever has the rows calls it while they are seen. */
    void refresh();

    /** Forgets what was asked and looks for the apps: called when the rows appear. */
    void reopen();

    /** Forgets what was asked or said before, for a press that begins something else. */
    void startAfresh();

    /** What message() tells until the next press. */
    void say (const juce::String& words);

    /** How the connection stands, or what the last press came to, in a sentence or two for below the rows. */
    juce::String message() const;

    /** Called once a button of a row has done its work. */
    std::function<void()> onPress;

    /** Opens the page to get an app from; in the user's browser, unless a test sets another. */
    std::function<void (const juce::URL&)> onOpen;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct Row
    {
        juce::Label name, state;
        juce::TextButton first, second;
        AgentRow shown;
        bool gotPage = false; // its page was opened from here
    };
    Row& rowOf (engine::AgentApp app) { return rows[static_cast<std::size_t> (app)]; }

    void press (engine::AgentApp app, RowAction action);
    void connect (engine::AgentApp app);
    void signIn (engine::AgentApp app);
    void showRow (engine::AgentApp app);

    engine::McpHub& hub;
    const Layout layout;
    std::array<Row, engine::agentApps.size()> rows; // by AgentApp

    std::optional<engine::AgentApp> asked; // Connect was pressed once
    std::optional<engine::AgentApp> last;  // the one that was last connected or signed in
    juce::String note;                     // what the last press came to
    bool showsTest = false;
    bool waitsForSignIn = false; // Sign in was pressed while the other app signs in

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AgentRows)
};

/** The id that a row's children begin with. */
juce::String idOf (engine::AgentApp app);

/** The app's name as JUCE has it. */
juce::String nameFor (engine::AgentApp app);

} // namespace synombie::ui
