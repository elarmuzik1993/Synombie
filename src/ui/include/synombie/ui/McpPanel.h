#pragma once

#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/AgentRow.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <optional>
#include <string>

namespace synombie::ui
{

/** Connects the user's AI apps, Claude Code, Antigravity and Codex (RDD MCP-05): each has a row that says how it stands
    and offers the next step (AgentRow.h): get it, sign in, or have the app's own command add SYNOMBIE, once the user
    has said yes. The switch for the local endpoint (MCP-06) is here too, a line to copy for when the button does not
    do, and a new token, which cuts off every app connected before (NFR-07) and so is asked for twice. The token is
    never shown: it goes to the clipboard only. One line says what the apps call this instance (HST-04), and a click on
    the name edits it.

    The editor's Connect button opens it over the knobs. Children carry component ids (toggle, newToken, status,
    instanceLabel, instanceName and, with claudeCode, antigravity or codex in front, State, First, Second and Copy) for
    tests and accessibility. Message thread. */
class McpPanel : public juce::Component
{
public:
    explicit McpPanel (engine::SynthProcessor& processor);

    static constexpr int preferredWidth = 640;
    static constexpr int preferredHeight = 272; // padding, 3 rows, 3 apps, two lines of status, gaps

    /** Shows everything as it is now; the editor calls it while the panel is open. */
    void refresh();

    /** Forgets a half-asked question and looks for the apps: called when the panel opens. */
    void reopen();

    /** Takes the line to copy; the clipboard, unless a test sets another. */
    std::function<void (const juce::String&)> onCopy;

    /** Opens the page to get an app from; in the user's browser, unless a test sets another. */
    std::function<void (const juce::URL&)> onOpen;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct Row
    {
        juce::Label name, state;
        juce::TextButton first, second, copy;
        AgentRow shown;
        bool gotPage = false; // its page was opened from here
    };
    Row& rowOf (engine::AgentApp app) { return rows[static_cast<std::size_t> (app)]; }

    void toggle();
    void newToken();
    void press (engine::AgentApp app, RowAction action);
    void connect (engine::AgentApp app);
    void copy (engine::AgentApp app);
    void test();
    /** Forgets what was asked or said before, for a press that begins something else. */
    void startAfresh();
    void showRow (engine::AgentApp app);
    juce::String statusText() const;

    engine::SynthProcessor& processor;
    juce::TextButton toggleButton, newTokenButton;
    std::array<Row, engine::agentApps.size()> rows; // by AgentApp
    juce::Label status, instanceLabel, instanceName;

    std::optional<engine::AgentApp> asked; // Connect was pressed once
    std::optional<engine::AgentApp> last;  // the one that was last connected or signed in
    bool asksForToken = false;             // New token was pressed once
    juce::String note;                     // what the last press came to
    bool showsTest = false;
    bool waitsForSignIn = false; // Sign in was pressed while the other app signs in

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpPanel)
};

} // namespace synombie::ui
