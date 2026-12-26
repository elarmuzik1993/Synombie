#include "synombie/ui/McpPanel.h"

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
    showReadOnly (claudeCode);
    showReadOnly (antigravity);

    struct Named
    {
        juce::Component& component;
        const char* id;
    };
    for (auto [component, id] : { Named { toggleButton, "toggle" }, Named { status, "status" },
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
    if (processor.getMcpServer().isRunning())
    {
        processor.stopMcp();
        refresh();
        return;
    }

    const auto started = processor.startMcp();
    refresh();
    if (! started)
        status.setText ("No free port from " + juce::String (net::McpServer::firstPort) + " to "
                            + juce::String (net::McpServer::lastPort) + ".",
                        juce::dontSendNotification);
}

void McpPanel::refresh()
{
    const auto& server = processor.getMcpServer();
    const auto running = server.isRunning();

    toggleButton.setButtonText (running ? "Stop MCP" : "Start MCP");
    status.setText (running ? "Serving " + endpoint (server.getPort()) + ". Paste a line below into a terminal."
                            : "Off. Start it to let Claude Code or Antigravity turn the knobs.",
                    juce::dontSendNotification);

    claudeCode.setText (running ? claudeCodeLine (server.getPort(), processor.getMcpToken()) : juce::String(), false);
    antigravity.setText (running ? antigravityLine (server.getPort(), processor.getMcpToken()) : juce::String(), false);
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
    toggleButton.setBounds (area.removeFromTop (row).removeFromRight (100)); // the title is left of it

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
