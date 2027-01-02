#include "synombie/ui/AiAppsView.h"

#include <initializer_list>

namespace synombie::ui
{

namespace
{
constexpr int padding = 6;
constexpr int gap = 6;
constexpr int titleHeight = 20;
constexpr int statusHeight = 50;  // three lines
constexpr int exampleHeight = 50; // three too
constexpr int row = 26;
constexpr int copyWidth = 60;

const char* const firstSound = "Make a dark reese bass in SYNOMBIE";
} // namespace

AiAppsView::AiAppsView (engine::McpHub& hub)
    : onCopy ([] (const juce::String& text) { juce::SystemClipboard::copyTextToClipboard (text); }),
      rows (hub, AgentRows::Layout::narrow)
{
    struct Named
    {
        juce::Component& component;
        const char* id;
    };
    for (auto [component, id] :
         { Named { title, "appsTitle" }, Named { rows, "apps" }, Named { status, "appsStatus" },
           Named { example, "example" }, Named { copyButton, "copyExample" }, Named { saveButton, "appsSave" },
           Named { libraryButton, "appsLibrary" }, Named { chatButton, "useChat" } })
    {
        component.setComponentID (id);
        addAndMakeVisible (component);
    }
    title.setText ("Make sounds with your AI app", juce::dontSendNotification);
    title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    example.setText ("Open your AI app and describe your sound there.\nExample: \"" + juce::String (firstSound) + "\"",
                     juce::dontSendNotification);
    for (auto* label : { &status, &example })
    {
        label->setFont (juce::FontOptions (13.0f));
        label->setJustificationType (juce::Justification::topLeft);
        label->setMinimumHorizontalScale (1.0f);
    }
    copyButton.setTooltip ("Copies the example, to paste into your AI app.");
    saveButton.setTooltip ("Save the sound you hear now to your library.");
    chatButton.setTooltip ("Describe sounds here, with an API key or a model on your own computer.");

    const auto call = [] (const std::function<void()>& what)
    {
        if (what != nullptr)
            what();
    };
    copyButton.onClick = [this] { onCopy (firstSound); };
    saveButton.onClick = [this, call] { call (onSave); };
    libraryButton.onClick = [this, call] { call (onLibrary); };
    chatButton.onClick = [this, call] { call (onUseChat); };
    rows.onPress = [this, call]
    {
        refresh();
        call (onPress);
    };
    refresh();
}

void AiAppsView::refresh()
{
    rows.refresh();
    status.setText (rows.message(), juce::dontSendNotification);
}

void AiAppsView::reopen()
{
    rows.reopen();
    refresh();
}

void AiAppsView::paint (juce::Graphics& g)
{
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId).withMultipliedAlpha (0.5f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
}

void AiAppsView::resized()
{
    auto area = getLocalBounds().reduced (padding);
    title.setBounds (area.removeFromTop (titleHeight));
    area.removeFromTop (gap);
    rows.setBounds (area.removeFromTop (AgentRows::heightFor (AgentRows::Layout::narrow)));
    area.removeFromTop (gap);
    status.setBounds (area.removeFromTop (statusHeight));
    area.removeFromTop (gap);

    chatButton.setBounds (area.removeFromBottom (row));
    area.removeFromBottom (gap);
    auto both = area.removeFromBottom (row);
    saveButton.setBounds (both.removeFromLeft ((both.getWidth() - gap) / 2));
    both.removeFromLeft (gap);
    libraryButton.setBounds (both);

    auto line = area.removeFromTop (exampleHeight);
    copyButton.setBounds (line.removeFromRight (copyWidth).withSizeKeepingCentre (copyWidth, row));
    line.removeFromRight (gap);
    example.setBounds (line);
}

} // namespace synombie::ui
