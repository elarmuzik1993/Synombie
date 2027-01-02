#include "synombie/ui/SynthEditor.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace synombie::ui
{

namespace
{
constexpr int mainWidth = 868; // the knobs: the LFOs and the drive fill it
constexpr int margin = 16;
constexpr int headerHeight = 56;
constexpr int gap = 8;
constexpr int switchWidth = 70;
constexpr int buttonWidth = 80;
constexpr int titleWidth = 130;
constexpr int refreshHz = 10;
constexpr int smallestRoutes = 212; // the mod routes above the chat
constexpr int hostBars = 80;        // of a DAW's plugin window and the screen's own

const char* const hintWithChat = "Play MIDI notes. Turn the knobs, or describe a sound to the AI.";
const char* const hintWithoutChat = "Play MIDI notes. Turn the knobs.";
const char* const noName = "name it";
} // namespace

SynthEditor::SynthEditor (engine::SynthProcessor& p)
    : AudioProcessorEditor (p),
      synth (p),
      chat (p.getChat()),
      historyButton (p.getChat()),
      libraryButton (p.getChat()),
      knobs (p.getState(), p.getPatchBinding()),
      modulation (p.getPatchBinding()),
      chatArea (p),
      drawing (p.getPatchBinding()),
      mcpPanel (p),
      savePanel (p.getChat(), p.getPatchBinding())
{
    title.setJustificationType (juce::Justification::centredLeft);
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    hint.setJustificationType (juce::Justification::centredLeft);

    instanceName.setComponentID ("instanceName");
    instanceName.setFont (juce::FontOptions (16.0f));
    instanceName.setMinimumHorizontalScale (1.0f);
    instanceName.setTooltip (
        "What this SYNOMBIE is called, for AI agents too: the track's or the patch's name until you "
        "type one. Click to change it; empty gives the choice back.");
    instanceName.setEditable (true);
    instanceName.onEditorShow = [this]
    {
        if (auto* editor = instanceName.getCurrentTextEditor(); editor != nullptr && editor->getText() == noName)
            editor->clear();
        placeNames(); // the whole width to type in
    };
    instanceName.onEditorHide = [this] { placeNames(); };
    instanceName.onTextChange = [this]
    {
        synth.renameInstance (instanceName.getText());
        showName();
    };
    soundName.setComponentID ("soundName");
    soundName.setFont (instanceName.getFont());
    soundName.setMinimumHorizontalScale (1.0f);
    soundName.setAlpha (0.7f);
    showName();

    chatSwitch.setComponentID ("chatSwitch");
    chatSwitch.setTooltip (
        "Off hides the chat and contacts no AI provider, in every open SYNOMBIE. MCP has its own switch.");
    chatSwitch.onClick = [this]
    {
        const auto saved = chat.setOn (chatSwitch.getToggleState());
        followChatSwitch();
        if (! saved)
            tell ("This choice could not be saved: it lasts until the host closes.");
    };

    connectButton.setComponentID ("connect");
    connectButton.setTooltip (
        "Let Claude Code or Antigravity turn the knobs of every open SYNOMBIE. Lit while it is on.");
    connectButton.setColour (juce::TextButton::buttonOnColourId, juce::Colours::steelblue);
    connectButton.onClick = [this] { showConnect (! mcpPanel.isVisible()); };

    saveButton.setComponentID ("saveSound");
    saveButton.setTooltip ("Save the sound you hear now to your library.");
    saveButton.onClick = [this] { showSave (! savePanel.isVisible()); };
    savePanel.onClose = [this] { showSave (false); };

    addAndMakeVisible (content);
    content.addAndMakeVisible (title);
    content.addAndMakeVisible (instanceName);
    content.addChildComponent (soundName);
    content.addAndMakeVisible (chatSwitch);
    content.addAndMakeVisible (hint);
    content.addAndMakeVisible (connectButton);
    historyButton.setComponentID ("history");
    libraryButton.setComponentID ("library");
    historyButton.onMessage = libraryButton.onMessage =
        savePanel.onMessage = [this] (const juce::String& message) { tell (message); };
    content.addAndMakeVisible (historyButton);
    content.addAndMakeVisible (saveButton);
    content.addAndMakeVisible (libraryButton);
    content.addAndMakeVisible (knobs);
    content.addAndMakeVisible (modulation);
    content.addChildComponent (chatArea);
    content.addChildComponent (drawing);
    content.addChildComponent (mcpPanel); // these two last: over the others
    content.addChildComponent (savePanel);
    content.addMouseListener (this, true);

    knobs.onEditShape = [this] (const juce::String& lfo)
    {
        drawing.open (lfo);
        drawing.setVisible (true);
    };
    knobs.onLfoShown = [this] (const juce::String& lfo)
    {
        if (drawing.isVisible() && lfo != juce::String (drawing.getLfo()))
            drawing.open (lfo);
    };
    drawing.onClose = [this] { drawing.setVisible (false); };

    chatArea.onMessage = [this] (const juce::String& message) { tell (message); };
    chatArea.getAppsView().onSave = [this] { showSave (true); };
    chatArea.getAppsView().onLibrary = [this] { libraryButton.onClick(); };
    chatArea.setVisible (chat.isOn());
    chatSwitch.setToggleState (chat.isOn(), juce::dontSendNotification);
    tell (chat.isOn() ? hintWithChat : hintWithoutChat);

    // The page decides the height: a new schema row that wraps to a new row grows the editor.
    const auto body =
        juce::jmax (knobs.getHeightForWidth (mainWidth), smallestRoutes + gap + ChatPanel::preferredHeight);
    content.setSize (mainWidth + gap + ModulationPanel::preferredWidth + 2 * margin, headerHeight + body + 2 * margin);
    layOut();

    const auto designed = content.getLocalBounds();
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    const auto* display = displays.getDisplayForPoint (juce::Desktop::getMousePosition().toFloat());
    const auto scale = openingScale (synth.getUserSettings().getWindowScale(), designed,
                                     display != nullptr ? display->userBounds.toNearestInt() : juce::Rectangle<int>());
    const auto sized = [&designed] (double by)
    {
        return juce::Point<int> (juce::roundToInt (designed.getWidth() * by),
                                 juce::roundToInt (designed.getHeight() * by));
    };
    setResizable (true, true);
    setResizeLimits (sized (smallestScale).x, sized (smallestScale).y, sized (largestScale).x, sized (largestScale).y);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (designed.getWidth()) / designed.getHeight());
    setSize (sized (scale).x, sized (scale).y);
    rememberedScale = getScale();
    synth.windowUsed();
    startTimerHz (refreshHz);
}

SynthEditor::~SynthEditor()
{
    stopTimer();
}

double SynthEditor::openingScale (double wanted, juce::Rectangle<int> designed, juce::Rectangle<int> screen)
{
    auto scale = std::isfinite (wanted) ? wanted : 1.0;
    if (! screen.isEmpty())
        scale = std::min ({ scale, static_cast<double> (screen.getWidth()) / designed.getWidth(),
                            static_cast<double> (screen.getHeight() - hostBars) / designed.getHeight() });
    return juce::jlimit (smallestScale, largestScale, scale);
}

void SynthEditor::rememberSize()
{
    // The size it opened at is not one the user chose: a small screen must not shrink it on a large one.
    if (std::abs (getScale() - rememberedScale) < 0.001
        || juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown())
        return;
    rememberedScale = getScale();
    synth.getUserSettings().setWindowScale (rememberedScale);
}

void SynthEditor::timerCallback()
{
    followChatSwitch();
    rememberSize();
    showName(); // the track, the patch or another instance may have changed it
    connectButton.setToggleState (synth.getMcpHub().getServer().isRunning(), juce::dontSendNotification);
    if (mcpPanel.isVisible())
        mcpPanel.refresh(); // another window may have made a new token
}

void SynthEditor::showName()
{
    if (instanceName.isBeingEdited())
        return;
    const auto name = juce::String (juce::CharPointer_UTF8 (synth.getInstanceName().c_str()));
    const auto isTitle = name == title.getText(); // no need to say it twice
    const auto shown = isTitle ? juce::String (noName) : name;
    const auto sound = juce::String (juce::CharPointer_UTF8 (synth.getSoundName().c_str()));
    const auto beside = sound.isEmpty() ? sound : juce::String (juce::CharPointer_UTF8 ("\xc2\xb7 ")) + sound;
    instanceName.setText (shown, juce::dontSendNotification);
    instanceName.setAlpha (isTitle ? 0.5f : 1.0f);
    soundName.setText (beside, juce::dontSendNotification);
    soundName.setTooltip (sound.isEmpty() ? sound : "The sound's name: " + sound);
    if (const auto both = shown + "\n" + beside; both != placedNames) // a name just typed is in its label already
    {
        placedNames = both;
        placeNames();
    }
}

void SynthEditor::placeNames()
{
    auto area = nameArea;
    const auto hasBoth = soundName.getText().isNotEmpty() && ! instanceName.isBeingEdited();
    soundName.setVisible (hasBoth);
    if (hasBoth)
    {
        const auto needed = juce::GlyphArrangement::getStringWidthInt (instanceName.getFont(), instanceName.getText())
            + instanceName.getBorderSize().getLeftAndRight() + 2;
        instanceName.setBounds (area.removeFromLeft (juce::jmin (needed, nameArea.getWidth() / 2)));
        soundName.setBounds (area);
    }
    else
        instanceName.setBounds (area);
}

void SynthEditor::tell (const juce::String& message)
{
    hint.setText (message, juce::dontSendNotification);
    hint.setTooltip (message); // the line cuts off a long one
}

void SynthEditor::showConnect (bool open)
{
    if (open)
    {
        showSave (false);
        mcpPanel.reopen();
    }
    mcpPanel.setVisible (open);
}

void SynthEditor::showSave (bool open)
{
    if (open)
        showConnect (false);
    savePanel.setVisible (open);
    if (open)
        savePanel.open();
}

void SynthEditor::mouseDown (const juce::MouseEvent& event)
{
    synth.windowUsed();
    const auto* at = event.eventComponent;
    const auto isOutside = [at] (const juce::Component& panel, const juce::Component& button)
    { return panel.isVisible() && at != &panel && ! panel.isParentOf (at) && at != &button; };
    if (isOutside (mcpPanel, connectButton))
        showConnect (false);
    if (isOutside (savePanel, saveButton))
        showSave (false);
}

void SynthEditor::followChatSwitch()
{
    chatArea.refresh(); // another window may have changed what belongs there too
    const auto on = chat.isOn();
    if (on == chatArea.isVisible())
        return;

    chatArea.setVisible (on);
    chatSwitch.setToggleState (on, juce::dontSendNotification);
    tell (on ? hintWithChat : hintWithoutChat);
    layOut();
}

void SynthEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void SynthEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale (static_cast<float> (getScale())));
}

void SynthEditor::layOut()
{
    auto area = content.getLocalBounds().reduced (margin);
    auto header = area.removeFromTop (headerHeight);
    chatSwitch.setBounds (header.removeFromRight (switchWidth).removeFromTop (30));
    for (auto* button :
         std::initializer_list<juce::Component*> { &libraryButton, &saveButton, &historyButton, &connectButton })
    {
        header.removeFromRight (gap);
        button->setBounds (header.removeFromRight (buttonWidth).removeFromTop (26));
    }
    auto names = header.removeFromTop (30);
    title.setBounds (names.removeFromLeft (titleWidth));
    nameArea = names;
    placeNames();
    hint.setBounds (header.removeFromTop (20));
    mcpPanel.setBounds (connectButton.getRight() - McpPanel::preferredWidth, connectButton.getBottom() + 4,
                        McpPanel::preferredWidth, McpPanel::preferredHeight);
    savePanel.setBounds (saveButton.getRight() - SavePanel::preferredWidth, saveButton.getBottom() + 4,
                         SavePanel::preferredWidth, SavePanel::preferredHeight);

    auto column = area.removeFromRight (ModulationPanel::preferredWidth);
    area.removeFromRight (gap);
    if (chatArea.isVisible())
    {
        chatArea.setBounds (column.removeFromBottom (ChatPanel::preferredHeight));
        column.removeFromBottom (gap);
    }
    modulation.setBounds (column);
    knobs.setBounds (area);
    drawing.setBounds (area.withHeight (knobs.getGroupBounds ("lfo1").getY() - gap));
}

} // namespace synombie::ui
