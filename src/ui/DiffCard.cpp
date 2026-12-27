#include "synombie/ui/DiffCard.h"

#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"
#include "synombie/schema/ValueText.h"

#include <string>

namespace synombie::ui
{

namespace
{
constexpr int row = 26;
constexpr int gap = 6;
constexpr int padding = 6;

using Json = nlohmann::json;

std::string valueText (const schema::ParamSpec& spec, const Json& value)
{
    if (value.is_string())
        if (const auto option = schema::parseValue (spec, value.get<std::string>()))
            return schema::formatValue (spec, *option);
    if (value.is_boolean())
        return schema::formatValue (spec, value.get<bool>() ? 1.0 : 0.0);
    return value.is_number() ? schema::formatValue (spec, value.get<double>()) : value.dump();
}

std::string amountText (const Json& amount)
{
    return amount.is_number() ? juce::String (amount.get<double>(), 2).toStdString() : "none";
}

/** patch::describeDiff() for people: names in place of ids, and values as the knobs show them. */
std::string lineFor (const patch::Change& change)
{
    const std::string arrow = " \xE2\x86\x92 ";
    using Kind = patch::Change::Kind;
    const auto* spec = change.kind == Kind::param ? schema::find (change.id) : nullptr;
    if (spec != nullptr)
        return schema::fullName (*spec) + ": " + valueText (*spec, change.from) + arrow + valueText (*spec, change.to);
    if (const auto between = change.id.find ("->"); change.kind == Kind::mod && between != std::string::npos)
        return schema::routeName (change.id.substr (0, between), change.id.substr (between + 2)) + ": "
            + amountText (change.from) + arrow + amountText (change.to);
    if (change.kind == Kind::lfo)
        return schema::groupName (change.id) + " shape " + (change.to.is_null() ? "cleared" : "drawn");
    if (change.kind == Kind::wavetable)
        return schema::groupName (change.id) + " wavetable script "
            + (change.to.is_string() && ! change.to.get<std::string>().empty() ? "set" : "cleared");
    return change.id;
}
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
    for (const auto& change : changes)
    {
        const auto line = lineFor (change);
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
