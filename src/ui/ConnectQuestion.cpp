#include "synombie/ui/ConnectQuestion.h"

#include "synombie/ui/AgentRows.h"

#include <cstddef>
#include <utility>

namespace synombie::ui
{

namespace
{
constexpr int padding = 6;
constexpr int gap = 6;
constexpr int titleHeight = 20;
constexpr int textHeight = 50; // three lines
constexpr int row = 26;
} // namespace

std::vector<engine::AgentApp> appsToOffer (const engine::McpHub& hub)
{
    using State = engine::AgentApps::Status::State;
    std::vector<engine::AgentApp> apps;
    if (hub.getAddressProblem().isNotEmpty())
        return apps;
    for (const auto app : engine::agentApps)
    {
        const auto state = hub.getApps().status (app).state;
        if (state == State::looking || state == State::working)
            return {};
        if (state == State::found)
            apps.push_back (app);
    }
    return apps;
}

juce::String foundWords (const std::vector<engine::AgentApp>& apps)
{
    juce::String words;
    for (std::size_t i = 0; i < apps.size(); ++i)
        words += (i == 0 ? "" : i + 1 == apps.size() ? " and " : ", ") + nameFor (apps[i]);
    return words;
}

juce::String connectWords (const std::vector<engine::AgentApp>& apps)
{
    if (apps.size() == 1)
        return "Connect " + nameFor (apps.front());
    return apps.size() == 2 ? juce::String ("Connect both")
                            : "Connect all " + juce::String (static_cast<int> (apps.size()));
}

ConnectQuestion::ConnectQuestion()
{
    struct Named
    {
        juce::Component& component;
        const char* id;
    };
    for (auto [component, id] : { Named { title, "questionTitle" }, Named { found, "found" },
                                  Named { words, "questionWords" }, Named { connectButton, "connectAll" },
                                  Named { notNowButton, "notNow" }, Named { status, "questionStatus" } })
    {
        component.setComponentID (id);
        addAndMakeVisible (component);
    }
    title.setText ("Make sounds with your AI app", juce::dontSendNotification);
    title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    for (auto* label : { &found, &words, &status })
    {
        label->setFont (juce::FontOptions (13.0f));
        label->setJustificationType (juce::Justification::topLeft);
        label->setMinimumHorizontalScale (1.0f);
    }
    connectButton.onClick = [this]
    {
        if (onConnect != nullptr)
            onConnect();
    };
    notNowButton.setTooltip ("Changes nothing. You can connect each app later.");
    notNowButton.onClick = [this]
    {
        if (onNotNow != nullptr)
            onNotNow();
    };
}

void ConnectQuestion::ask (std::vector<engine::AgentApp> apps)
{
    offered = std::move (apps);
    found.setText ("Found on this computer:\n" + foundWords (offered), juce::dontSendNotification);
    words.setText (offered.size() == 1 ? "Add SYNOMBIE to it, so that you can ask it for sounds?"
                                       : "Add SYNOMBIE to them, so that you can ask them for sounds?",
                   juce::dontSendNotification);
    connectButton.setButtonText (connectWords (offered));
    status.setText ({}, juce::dontSendNotification);
}

void ConnectQuestion::say (const juce::String& why)
{
    status.setText (why, juce::dontSendNotification);
}

void ConnectQuestion::paint (juce::Graphics& g)
{
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId).withMultipliedAlpha (0.5f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
}

void ConnectQuestion::resized()
{
    auto area = getLocalBounds().reduced (padding);
    title.setBounds (area.removeFromTop (titleHeight));
    for (auto* label : { &found, &words })
    {
        area.removeFromTop (gap);
        label->setBounds (area.removeFromTop (textHeight));
    }
    area.removeFromTop (gap);
    auto both = area.removeFromTop (row);
    connectButton.setBounds (both.removeFromLeft ((both.getWidth() - gap) / 2));
    both.removeFromLeft (gap);
    notNowButton.setBounds (both);
    area.removeFromTop (gap);
    status.setBounds (area.removeFromTop (textHeight));
}

} // namespace synombie::ui
