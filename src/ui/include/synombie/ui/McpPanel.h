#pragma once

#include "synombie/engine/SynthProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** The M0 MCP spike (RDD MCP-01, MCP-05, MCP-06): start or stop the local endpoint, and copy the
    line that connects Claude Code or Antigravity to it. Off until Start. The Connect panel of M3
    replaces it. The editor's Connect button opens it over the knobs. Children carry component ids (toggle, status,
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

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void toggle();
    void refresh();

    engine::SynthProcessor& processor;
    juce::TextButton toggleButton;
    juce::Label status, claudeCodeLabel { {}, "Claude Code" }, antigravityLabel { {}, "Antigravity" };
    juce::TextEditor claudeCode, antigravity;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpPanel)
};

} // namespace synombie::ui
