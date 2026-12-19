#include "synombie/ui/ProviderPanel.h"

namespace synombie::ui
{

namespace
{
constexpr int header = 22;
constexpr int row = 26;
constexpr int gap = 6;
constexpr int padding = 6;
} // namespace

ProviderPanel::ProviderPanel (engine::ProviderCall& providerCall)
    : call (providerCall)
{
    int itemId = 1;
    for (const auto& c : choices)
        provider.addItem (c.name, itemId++);
    provider.onChange = [this] { choose (provider.getSelectedItemIndex()); };

    prompt.setTextToShowWhenEmpty ("Describe a sound, or just say hello", juce::Colours::grey);
    prompt.onReturnKey = [this] { send(); };
    sendButton.onClick = [this] { send(); };

    reply.setMultiLine (true, true);
    reply.setReadOnly (true);
    reply.setScrollbarsShown (true);
    reply.setCaretVisible (false);

    struct Named
    {
        juce::Component& component;
        const char* id;
    };
    for (auto [component, id] : { Named { provider, "provider" }, Named { baseUrl, "baseUrl" },
                                  Named { model, "model" }, Named { key, "key" }, Named { prompt, "prompt" },
                                  Named { sendButton, "send" }, Named { status, "status" }, Named { reply, "reply" } })
    {
        component.setComponentID (id);
        addAndMakeVisible (component);
    }

    provider.setSelectedItemIndex (0, juce::dontSendNotification);
    choose (0);

    if (call.isBusy()) // the editor was closed and reopened while a call ran
        status.setText ("A call from before is still running.", juce::dontSendNotification);
}

void ProviderPanel::choose (int index)
{
    if (index < 0 || index >= static_cast<int> (choices.size()))
        return;

    const auto& c = choices[static_cast<size_t> (index)];
    baseUrl.setText (c.baseUrl, false);
    model.setText (c.model, false);

    if (c.keyVariable.isEmpty())
        key.setText ("No key needed", juce::dontSendNotification);
    else if (c.keyIsSet)
        key.setText ("Key from " + c.keyVariable, juce::dontSendNotification);
    else
        key.setText ("Set " + c.keyVariable + " and restart", juce::dontSendNotification);
}

void ProviderPanel::send()
{
    const auto index = provider.getSelectedItemIndex();
    if (index < 0 || index >= static_cast<int> (choices.size()))
        return;

    const auto& c = choices[static_cast<size_t> (index)];
    juce::WeakReference<ProviderPanel> self (this); // the editor may close before the reply

    const auto started =
        call.send (c.id, baseUrl.getText(), model.getText(), prompt.getText(),
                   [self, name = c.name] (bool ok, const juce::String& text)
                   {
                       if (self == nullptr)
                           return;
                       self->sendButton.setEnabled (true);
                       self->status.setText (ok ? "Reply from " + name : "Failed", juce::dontSendNotification);
                       self->reply.setText (text, false);
                   });

    if (! started)
    {
        status.setText ("Wait for the last call to finish.", juce::dontSendNotification);
        return;
    }

    sendButton.setEnabled (false);
    status.setText ("Asking " + c.name + "...", juce::dontSendNotification);
    reply.clear();
}

void ProviderPanel::paint (juce::Graphics& g)
{
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId).withMultipliedAlpha (0.5f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText ("provider test (M0)", getLocalBounds().removeFromTop (header).reduced (padding, 0),
                juce::Justification::centredLeft);
}

void ProviderPanel::resized()
{
    auto area = getLocalBounds().reduced (padding);
    area.removeFromTop (header - padding);

    auto first = area.removeFromTop (row);
    provider.setBounds (first.removeFromLeft (170));
    first.removeFromLeft (gap);
    baseUrl.setBounds (first.removeFromLeft (290));
    first.removeFromLeft (gap);
    model.setBounds (first.removeFromLeft (200));
    first.removeFromLeft (gap);
    key.setBounds (first);

    area.removeFromTop (gap);
    auto second = area.removeFromTop (row);
    sendButton.setBounds (second.removeFromRight (80));
    second.removeFromRight (gap);
    prompt.setBounds (second);

    area.removeFromTop (gap);
    status.setBounds (area.removeFromTop (18));
    reply.setBounds (area);
}

} // namespace synombie::ui
