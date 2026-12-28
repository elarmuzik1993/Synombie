#include "synombie/ui/McpPanel.h"

#include <utility>

namespace synombie::ui
{

namespace
{
constexpr int row = 24;
constexpr int gap = 4;
constexpr int padding = 6;
constexpr int labelWidth = 90;

juce::String endpoint (int port)
{
    return "http://127.0.0.1:" + juce::String (port) + "/mcp";
}

void showReadOnly (juce::TextEditor& line)
{
    line.setReadOnly (true);
    line.setCaretVisible (false);
    line.setSelectAllWhenFocused (true); // one click, then copy
}
} // namespace

juce::String McpPanel::claudeCodeLine (int port, const juce::String& token)
{
    return "claude mcp add --transport http synombie " + endpoint (port) + " --header \"Authorization: Bearer " + token
        + "\"";
}

juce::String McpPanel::antigravityLine (int port, const juce::String& token)
{
    return "agy mcp add --header \"Authorization: Bearer " + token + "\" synombie " + endpoint (port);
}

McpPanel::McpPanel (engine::SynthProcessor& p)
    : processor (p)
{
    toggleButton.onClick = [this] { toggle(); };
    newTokenButton.onClick = [this] { newToken(); };
    showReadOnly (claudeCode);
    showReadOnly (antigravity);

    struct Named
    {
        juce::Component& component;
        const char* id;
    };
    for (auto [component, id] :
         { Named { toggleButton, "toggle" }, Named { newTokenButton, "newToken" }, Named { status, "status" },
           Named { claudeCode, "claudeCode" }, Named { antigravity, "antigravity" } })
    {
        component.setComponentID (id);
        addAndMakeVisible (component);
    }
    addAndMakeVisible (claudeCodeLabel);
    addAndMakeVisible (antigravityLabel);

    refresh();
}

void McpPanel::toggle()
{
    asksAgain = false;
    processor.getMcpHub().switchOn (! processor.getMcpHub().getServer().isRunning());
    refresh();
}

void McpPanel::newToken()
{
    if (asksAgain)
        processor.getMcpHub().renewToken();
    asksAgain = ! asksAgain;
    refresh();
}

void McpPanel::reopen()
{
    asksAgain = false;
    refresh();
}

void McpPanel::refresh()
{
    Shown now { processor.getMcpHub().getServer().getPort(), processor.getMcpHub().getToken(),
                processor.getMcpHub().getProblem(), asksAgain };
    if (now == shown)
        return;
    shown = std::move (now);
    show();
}

void McpPanel::show()
{
    const auto running = shown.port != 0;
    toggleButton.setButtonText (running ? "Stop MCP" : "Start MCP");
    newTokenButton.setButtonText (shown.asksAgain ? "Yes, new token" : "New token");
    newTokenButton.setVisible (running);
    status.setText (shown.problem.isNotEmpty() ? shown.problem
                        : ! running ? juce::String ("Off. Start it to let Claude Code or Antigravity turn the knobs.")
                        : shown.asksAgain
                        ? juce::String ("Every agent set up so far is cut off until you paste its new line. Go on?")
                        : "Serving " + endpoint (shown.port) + ". Paste a line below into a terminal, once.",
                    juce::dontSendNotification);

    claudeCode.setText (running ? claudeCodeLine (shown.port, shown.token) : juce::String(), false);
    antigravity.setText (running ? antigravityLine (shown.port, shown.token) : juce::String(), false);
    claudeCode.setEnabled (running);
    antigravity.setEnabled (running);
}

void McpPanel::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId)); // it lies over the knobs
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText ("Connect an AI agent (MCP)", getLocalBounds().reduced (padding).removeFromTop (row),
                juce::Justification::centredLeft);
}

void McpPanel::resized()
{
    auto area = getLocalBounds().reduced (padding);
    auto top = area.removeFromTop (row); // the title is left of the buttons
    toggleButton.setBounds (top.removeFromRight (100));
    top.removeFromRight (gap);
    newTokenButton.setBounds (top.removeFromRight (120));

    area.removeFromTop (gap);
    status.setBounds (area.removeFromTop (18));

    area.removeFromTop (gap);
    auto first = area.removeFromTop (row);
    claudeCodeLabel.setBounds (first.removeFromLeft (labelWidth));
    claudeCode.setBounds (first);

    area.removeFromTop (gap);
    auto second = area.removeFromTop (row);
    antigravityLabel.setBounds (second.removeFromLeft (labelWidth));
    antigravity.setBounds (second);
}

} // namespace synombie::ui
