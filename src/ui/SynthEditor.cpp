#include "synombie/ui/SynthEditor.h"

#include "synombie/ui/Palette.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace synombie::ui
{

namespace
{
constexpr int mainWidth = 868; // the knobs and the routes, with the chat beside them
constexpr int margin = 16;
constexpr int top = 12, bottom = 4; // the sides have `margin`
constexpr int headerHeight = 48;
constexpr int footerHeight = 24;
constexpr int logoHeight = 14;
constexpr int cornerWidth = 16; // beside the margin: room for the resize corner, in the smallest window too
constexpr int gap = 8;
constexpr int switchWidth = 70;
constexpr int buttonWidth = 80;
constexpr int titleWidth = 130;
constexpr int refreshHz = 10;
constexpr int smallestRoutes = 188; // the mod routes under the knobs: four in sight
constexpr int hostBars = 80;        // of a DAW's plugin window and the screen's own

const char* const hintWithChat = "Play MIDI notes. Turn the knobs, or describe a sound to the AI.";
const char* const hintWithoutChat =
    "Play MIDI notes. Turn the knobs, or press Connect or Chat to have an AI make the sound.";
const char* const noName = "name this sound";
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
    title.setColour (juce::Label::textColourId, palette::text);
    hint.setComponentID ("status");
    hint.setFont (juce::FontOptions (13.0f));
    hint.setJustificationType (juce::Justification::centredLeft);
    logo.setComponentID ("logo");
    logo.setTitle ("Monolit Beatz");
    logo.setImage (Look::logo(), juce::RectanglePlacement::stretchToFit);
    logo.setInterceptsMouseClicks (false, false);

    soundName.setComponentID ("soundName");
    soundName.setFont (juce::FontOptions (16.0f));
    soundName.setMinimumHorizontalScale (1.0f);
    soundName.setTitle ("Name of the sound");
    soundName.setTooltip ("The sound's name: Save starts with it. Click to change it.");
    soundName.setEditable (true);
    soundName.onEditorShow = [this]
    {
        if (auto* editor = soundName.getCurrentTextEditor(); editor != nullptr && synth.getSoundName().empty())
            editor->clear();
    };
    soundName.onTextChange = [this]
    {
        synth.renameSound (soundName.getText());
        showName();
    };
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
    connectButton.setTooltip ("Let your AI apps turn the knobs of every open SYNOMBIE. Lit while it is on.");
    connectButton.onClick = [this] { showConnect (! mcpPanel.isVisible()); };

    saveButton.setComponentID ("saveSound");
    saveButton.setTooltip ("Save the sound you hear now to your library.");
    saveButton.onClick = [this] { showSave (! savePanel.isVisible()); };
    savePanel.onClose = [this] { showSave (false); };

    addAndMakeVisible (content);
    content.addAndMakeVisible (title);
    content.addAndMakeVisible (soundName);
    content.addAndMakeVisible (chatSwitch);
    content.addAndMakeVisible (hint);
    content.addAndMakeVisible (logo);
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
        chatArea.noteBegun();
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
    chatArea.setVisible (chat.isOn() || chatArea.isAsking());
    chatIsOn = chat.isOn();
    chatSwitch.setToggleState (chat.isOn(), juce::dontSendNotification);
    tell (chat.isOn() ? hintWithChat : hintWithoutChat);

    // The page decides the height: a new schema row that wraps to a new row grows the editor.
    const auto body =
        juce::jmax (knobs.getHeightForWidth (mainWidth) + gap + smallestRoutes, ChatPanel::preferredHeight);
    content.setSize (mainWidth + gap + ChatPanel::preferredWidth + 2 * margin,
                     top + headerHeight + body + footerHeight + bottom);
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
    showName(); // the AI, a preset or the project may have changed it
    connectButton.setToggleState (synth.getMcpHub().getServer().isRunning(), juce::dontSendNotification);
    if (mcpPanel.isVisible())
        mcpPanel.refresh(); // another window may have made a new token
}

void SynthEditor::showName()
{
    if (soundName.isBeingEdited())
        return;
    const auto name = juce::String (juce::CharPointer_UTF8 (synth.getSoundName().c_str()));
    soundName.setText (name.isEmpty() ? juce::String (noName) : name, juce::dontSendNotification);
    soundName.setAlpha (name.isEmpty() ? 0.5f : 1.0f);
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
        chatArea.noteBegun();
        mcpPanel.reopen();
    }
    mcpPanel.setVisible (open);
}

void SynthEditor::showSave (bool open)
{
    if (open)
    {
        showConnect (false);
        chatArea.noteBegun();
    }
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
    const auto shows = on || chatArea.isAsking();
    if (on == chatIsOn && shows == chatArea.isVisible())
        return;

    if (on != chatIsOn)
    {
        chatIsOn = on;
        chatSwitch.setToggleState (on, juce::dontSendNotification);
        tell (on ? hintWithChat : hintWithoutChat);
    }
    chatArea.setVisible (shows);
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
    auto area = content.getLocalBounds().reduced (margin, 0).withTrimmedTop (top).withTrimmedBottom (bottom);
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
    soundName.setBounds (names);

    auto footer = area.removeFromBottom (footerHeight);
    const auto& picture = logo.getImage();
    const auto logoWidth =
        juce::roundToInt (logoHeight * static_cast<double> (picture.getWidth()) / picture.getHeight());
    footer.removeFromRight (cornerWidth);
    logo.setBounds (footer.removeFromRight (logoWidth).withSizeKeepingCentre (logoWidth, logoHeight));
    footer.removeFromRight (margin);
    hint.setBounds (footer.withSizeKeepingCentre (footer.getWidth(), 20));

    mcpPanel.setBounds (connectButton.getRight() - McpPanel::preferredWidth, connectButton.getBottom() + 4,
                        McpPanel::preferredWidth, McpPanel::preferredHeight);
    savePanel.setBounds (saveButton.getRight() - SavePanel::preferredWidth, saveButton.getBottom() + 4,
                         SavePanel::preferredWidth, SavePanel::preferredHeight);

    auto column = area.removeFromRight (ChatPanel::preferredWidth);
    if (chatIsOn)
        area.removeFromRight (gap);
    else
    {
        area = area.getUnion (column);
        column.setHeight (ConnectQuestion::preferredHeight); // over the cards
    }
    chatArea.setBounds (column);
    const auto all = area;
    knobs.setBounds (area.removeFromTop (knobs.getHeightForWidth (area.getWidth())));
    modulation.setBounds (area.withTrimmedTop (gap));
    drawing.setBounds (all.withTrimmedTop (knobs.getGroupBounds ("lfo1").getBottom() + gap));
}

} // namespace synombie::ui
