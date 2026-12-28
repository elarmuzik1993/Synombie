#pragma once

#include "synombie/engine/SynthProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <string>

namespace synombie::ui
{

/** The user's switch for the local MCP endpoint (RDD MCP-05, MCP-06), the line that connects Claude Code or
    Antigravity to it, and a new token, which cuts off every agent set up before (NFR-07) and so is asked for twice.
    The editor's Connect button opens it over the knobs. Children carry component ids (toggle, newToken, status,
    claudeCode, antigravity) for tests and accessibility. Message thread. */
class McpPanel : public juce::Component
{
public:
    explicit McpPanel (engine::SynthProcessor& processor);

    static constexpr int preferredWidth = 640;
    static constexpr int preferredHeight = 114; // padding, 3 rows, the status line, gaps

    /** The setup lines for the running server; empty when it is stopped. */
    static juce::String claudeCodeLine (int port, const juce::String& token);
    static juce::String antigravityLine (int port, const juce::String& token);

    /** Shows the endpoint as it is now; the editor calls it while the panel is open. */
    void refresh();

    /** Forgets a half-asked question: called when the panel opens. */
    void reopen();

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void toggle();
    void newToken();
    void show();

    engine::SynthProcessor& processor;
    juce::TextButton toggleButton, newTokenButton;

    /** What the panel shows, so that a refresh leaves a selected line alone. */
    struct Shown
    {
        int port = -1; // nothing yet
        std::string token;
        juce::String problem;
        bool asksAgain = false;
        bool operator== (const Shown&) const = default;
    } shown;
    bool asksAgain = false; // New token was pressed once
    juce::Label status, claudeCodeLabel { {}, "Claude Code" }, antigravityLabel { {}, "Antigravity" };
    juce::TextEditor claudeCode, antigravity;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpPanel)
};

} // namespace synombie::ui
