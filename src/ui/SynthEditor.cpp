#include "synombie/ui/SynthEditor.h"

namespace synombie::ui
{

namespace
{
constexpr int mainWidth = 948; // the knobs and the strips below them
constexpr int margin = 16;
constexpr int headerHeight = 56;
constexpr int gap = 8;
constexpr int switchWidth = 70;
constexpr int buttonWidth = 80;
constexpr int refreshHz = 10;

const char* const hintWithChat = "Play MIDI notes. Turn the knobs, or describe a sound in the chat below.";
const char* const hintWithoutChat = "Play MIDI notes. Turn the knobs.";
} // namespace

SynthEditor::SynthEditor (engine::SynthProcessor& p)
    : AudioProcessorEditor (p),
      chat (p.getChat()),
      historyButton (p.getChat()),
      libraryButton (p.getChat()),
      knobs (p.getState()),
      modulation (p.getPatchBinding()),
      chatPanel (p.getChat()),
      mcpPanel (p)
{
    title.setJustificationType (juce::Justification::centredLeft);
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    hint.setJustificationType (juce::Justification::centredLeft);

    chatSwitch.setComponentID ("chatSwitch");
    chatSwitch.setTooltip (
        "Off hides the chat and contacts no AI provider, in every open SYNOMBIE. MCP has its own switch.");
    chatSwitch.onClick = [this]
    {
        const auto saved = chat.setOn (chatSwitch.getToggleState());
        followChatSwitch();
        if (! saved)
            hint.setText ("This choice could not be saved: it lasts until the host closes.",
                          juce::dontSendNotification);
    };

    addAndMakeVisible (title);
    addAndMakeVisible (chatSwitch);
    addAndMakeVisible (hint);
    historyButton.setComponentID ("history");
    libraryButton.setComponentID ("library");
    historyButton.onMessage = libraryButton.onMessage = [this] (const juce::String& message)
    { hint.setText (message, juce::dontSendNotification); };
    addAndMakeVisible (historyButton);
    addAndMakeVisible (libraryButton);
    addAndMakeVisible (knobs);
    addAndMakeVisible (modulation);
    addChildComponent (chatPanel);
    addAndMakeVisible (mcpPanel);

    chatPanel.setVisible (chat.isOn());
    chatSwitch.setToggleState (chat.isOn(), juce::dontSendNotification);
    hint.setText (chat.isOn() ? hintWithChat : hintWithoutChat, juce::dontSendNotification);
    setSize (mainWidth + gap + ModulationPanel::preferredWidth + 2 * margin, heightNow());
    startTimerHz (refreshHz);
}

SynthEditor::~SynthEditor()
{
    stopTimer();
}

int SynthEditor::heightNow()
{
    // The page decides the height: a new schema row that wraps to a new row grows the editor.
    return headerHeight + knobs.getHeightForWidth (mainWidth) + gap
        + (chatPanel.isVisible() ? ChatPanel::preferredHeight + gap : 0) + McpPanel::preferredHeight + 2 * margin;
}

void SynthEditor::followChatSwitch()
{
    const auto on = chat.isOn();
    if (on == chatPanel.isVisible())
        return;

    chatPanel.setVisible (on);
    chatSwitch.setToggleState (on, juce::dontSendNotification);
    hint.setText (on ? hintWithChat : hintWithoutChat, juce::dontSendNotification);
    setSize (getWidth(), heightNow());
}

void SynthEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void SynthEditor::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto header = area.removeFromTop (headerHeight);
    chatSwitch.setBounds (header.removeFromRight (switchWidth).removeFromTop (30));
    header.removeFromRight (gap);
    libraryButton.setBounds (header.removeFromRight (buttonWidth).removeFromTop (26));
    header.removeFromRight (gap);
    historyButton.setBounds (header.removeFromRight (buttonWidth).removeFromTop (26));
    title.setBounds (header.removeFromTop (30));
    hint.setBounds (header.removeFromTop (20));
    modulation.setBounds (area.removeFromRight (ModulationPanel::preferredWidth));
    area.removeFromRight (gap);
    mcpPanel.setBounds (area.removeFromBottom (McpPanel::preferredHeight));
    area.removeFromBottom (gap);
    if (chatPanel.isVisible())
    {
        chatPanel.setBounds (area.removeFromBottom (ChatPanel::preferredHeight));
        area.removeFromBottom (gap);
    }
    knobs.setBounds (area);
}

} // namespace synombie::ui
