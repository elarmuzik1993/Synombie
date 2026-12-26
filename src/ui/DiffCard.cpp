#include "synombie/ui/DiffCard.h"

#include <string>

namespace synombie::ui
{

namespace
{
constexpr int row = 26;
constexpr int gap = 6;
constexpr int padding = 6;
} // namespace

DiffCard::DiffCard()
{
    title.setFont (juce::FontOptions (14.0f, juce::Font::bold));

    list.setMultiLine (true, true);
    list.setReadOnly (true);
    list.setCaretVisible (false);
    list.setTitle ("What the last message changed");

    accept.setTooltip ("Keep these changes. Sending another message keeps them too.");
    reject.setTooltip ("Put the sound back as it was before the message");
    accept.onClick = [this]
    {
        if (onAccept)
            onAccept();
    };
    reject.onClick = [this]
    {
        if (onReject)
            onReject();
    };

    list.setComponentID ("changes");
    accept.setComponentID ("accept");
    reject.setComponentID ("reject");
    for (auto* child : std::initializer_list<juce::Component*> { &title, &list, &accept, &reject })
        addAndMakeVisible (child);
}

void DiffCard::show (std::span<const patch::Change> changes)
{
    juce::StringArray lines;
    for (std::size_t i = 0; i < changes.size(); ++i)
    {
        const auto line = patch::describeDiff (changes.subspan (i, 1));
        lines.add (juce::String::fromUTF8 (line.data(), static_cast<int> (line.size())));
    }
    list.setText (lines.joinIntoString ("\n"), false);
    title.setText (juce::String (lines.size()) + (lines.size() == 1 ? " change" : " changes"),
                   juce::dontSendNotification);
}

void DiffCard::paint (juce::Graphics& g)
{
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
}

void DiffCard::resized()
{
    auto area = getLocalBounds().reduced (padding);
    title.setBounds (area.removeFromTop (20));

    auto buttons = area.removeFromBottom (row);
    accept.setBounds (buttons.removeFromLeft ((buttons.getWidth() - gap) / 2));
    buttons.removeFromLeft (gap);
    reject.setBounds (buttons);

    area.removeFromBottom (gap);
    list.setBounds (area);
}

} // namespace synombie::ui
