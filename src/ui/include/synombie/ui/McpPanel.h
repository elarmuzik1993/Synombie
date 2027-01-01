#pragma once

#include "synombie/engine/SynthProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <optional>
#include <string>

namespace synombie::ui
{

/** Connects the user's AI apps, Claude Code and Antigravity (RDD MCP-05): each has a row with its state, and a button
    that has the app's own command add SYNOMBIE, once the user has said yes. The switch for the local endpoint
    (MCP-06) is here too, a line to copy for when the button does not do, and a new token, which cuts off every app
    connected before (NFR-07) and so is asked for twice. The token is never shown: it goes to the clipboard only.

    The editor's Connect button opens it over the knobs. Children carry component ids (toggle, newToken, status and,
    with claudeCode or antigravity in front, State, Connect, Test and Copy) for tests and accessibility. Message
    thread. */
class McpPanel : public juce::Component
{
public:
    explicit McpPanel (engine::SynthProcessor& processor);

    static constexpr int preferredWidth = 640;
    static constexpr int preferredHeight = 168; // padding, 4 rows, two lines of status, gaps

    /** Shows everything as it is now; the editor calls it while the panel is open. */
    void refresh();

    /** Forgets a half-asked question and looks for the apps: called when the panel opens. */
    void reopen();

    /** Takes the line to copy; the clipboard, unless a test sets another. */
    std::function<void (const juce::String&)> onCopy;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct Row
    {
        juce::Label name, state;
        juce::TextButton connect, test { "Test" }, copy;
    };
    Row& rowOf (engine::AgentApp app) { return rows[static_cast<std::size_t> (app)]; }

    void toggle();
    void newToken();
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
    juce::Label status;

    std::optional<engine::AgentApp> asked; // Connect was pressed once
    std::optional<engine::AgentApp> last;  // the one it was confirmed for
    bool asksForToken = false;             // New token was pressed once
    juce::String note;                     // what the last press came to
    bool showsTest = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpPanel)
};

} // namespace synombie::ui
