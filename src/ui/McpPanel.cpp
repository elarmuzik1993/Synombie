#include "synombie/ui/McpPanel.h"

namespace synombie::ui
{

namespace
{
constexpr int row = 24;
constexpr int gap = 4;
constexpr int padding = 6;
constexpr int buttonWidth = 110;
constexpr int copyWidth = 160;
constexpr int calledWidth = 180;
} // namespace

McpPanel::McpPanel (engine::SynthProcessor& p)
    : onCopy ([] (const juce::String& line) { juce::SystemClipboard::copyTextToClipboard (line); }),
      onOpen ([] (const juce::URL& page) { page.launchInDefaultBrowser(); }),
      processor (p),
      rows (p.getMcpHub(), AgentRows::Layout::wide)
{
    const auto add = [this] (juce::Component& component, const juce::String& id)
    {
        component.setComponentID (id);
        addAndMakeVisible (component);
    };
    add (toggleButton, "toggle");
    add (newTokenButton, "newToken");
    add (rows, "apps");
    add (status, "status");
    status.setJustificationType (juce::Justification::topLeft);
    status.setMinimumHorizontalScale (1.0f);
    toggleButton.onClick = [this] { toggle(); };
    newTokenButton.onClick = [this] { newToken(); };
    newTokenButton.setTooltip ("Makes a new private code (the MCP token). Every app connected so far has to be "
                               "connected again.");
    rows.onOpen = [this] (const juce::URL& page) { onOpen (page); };
    rows.onPress = [this]
    {
        asksForToken = false;
        refresh();
    };

    add (instanceLabel, "instanceLabel");
    add (instanceName, "instanceName");
    instanceLabel.setText ("AI apps call this window:", juce::dontSendNotification);
    instanceName.setMinimumHorizontalScale (1.0f);
    instanceName.setColour (juce::Label::outlineColourId, findColour (juce::TextEditor::outlineColourId));
    instanceName.setTitle ("What AI apps call this window");
    instanceName.setTooltip ("Tells your SYNOMBIEs apart when several are open. Click to change it; empty gives it the "
                             "track's or the sound's name again.");
    instanceName.setEditable (true);
    instanceName.onTextChange = [this]
    {
        processor.renameInstance (instanceName.getText());
        refresh();
    };

    for (const auto app : engine::agentApps)
    {
        auto& copyButton = copyButtons[static_cast<std::size_t> (app)];
        add (copyButton, idOf (app) + "Copy");
        copyButton.setButtonText ("Copy " + nameFor (app) + " line");
        copyButton.setTooltip ("For when Connect does not work: a line to paste into a terminal, once.");
        copyButton.onClick = [this, app] { copy (app); };
    }
    refresh();
}

void McpPanel::startAfresh()
{
    asksForToken = false;
    rows.startAfresh();
}

void McpPanel::toggle()
{
    startAfresh();
    auto& hub = processor.getMcpHub();
    hub.switchOn (! hub.getServer().isRunning());
    hub.lookForApps();
    refresh();
}

void McpPanel::newToken()
{
    const bool sure = asksForToken;
    startAfresh();
    asksForToken = ! sure;
    if (sure)
    {
        processor.getMcpHub().renewToken();
        if (processor.getMcpHub().getProblem().isEmpty())
            rows.say ("The old code no longer works. Connect your apps again.");
    }
    refresh();
}

void McpPanel::copy (engine::AgentApp app)
{
    startAfresh();
    juce::String why;
    if (const auto line = processor.getMcpHub().lineFor (app, why); line.isNotEmpty())
    {
        onCopy (line);
        why = "Copied. It holds a private code: paste it into a terminal only.";
    }
    rows.say (why);
    refresh();
}

void McpPanel::reopen()
{
    asksForToken = false;
    rows.reopen();
    refresh();
}

void McpPanel::refresh()
{
    const bool isOn = processor.getMcpHub().getServer().isRunning();
    toggleButton.setButtonText (isOn ? "Turn off" : "Turn on");
    newTokenButton.setButtonText (asksForToken ? "Yes, new token" : "New token");
    newTokenButton.setVisible (isOn);
    rows.refresh();
    status.setText (asksForToken
                        ? juce::String ("Every app connected so far is cut off until you connect it again. Go on?")
                        : rows.message(),
                    juce::dontSendNotification);
    if (! instanceName.isBeingEdited())
        instanceName.setText (juce::String::fromUTF8 (processor.getInstanceName().c_str()), juce::dontSendNotification);
}

void McpPanel::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId)); // it lies over the knobs
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText ("Connect your AI app", getLocalBounds().reduced (padding).removeFromTop (row),
                juce::Justification::centredLeft);
}

void McpPanel::resized()
{
    auto area = getLocalBounds().reduced (padding);
    toggleButton.setBounds (area.removeFromTop (row).removeFromRight (buttonWidth)); // the title is left of it
    area.removeFromTop (gap);
    rows.setBounds (area.removeFromTop (AgentRows::heightFor (AgentRows::Layout::wide)));

    area.removeFromTop (gap);
    auto called = area.removeFromTop (row);
    instanceLabel.setBounds (called.removeFromLeft (calledWidth));
    instanceName.setBounds (called);

    auto bottom = area.removeFromBottom (row);
    for (auto& copyButton : copyButtons)
    {
        copyButton.setBounds (bottom.removeFromLeft (copyWidth));
        bottom.removeFromLeft (gap);
    }
    newTokenButton.setBounds (bottom.removeFromRight (buttonWidth));
    area.removeFromTop (gap);
    area.removeFromBottom (gap);
    status.setBounds (area);
}

} // namespace synombie::ui
