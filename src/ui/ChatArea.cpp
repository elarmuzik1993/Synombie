#include "synombie/ui/ChatArea.h"

#include <utility>

namespace synombie::ui
{

Shows whatToShow (const AreaFacts& facts)
{
    using storage::ChatView;
    if (facts.hasConversation && ! (facts.askedForAppsHere && facts.chosen == ChatView::apps))
        return Shows::chat;
    if (facts.chosen != ChatView::automatic)
        return facts.chosen == ChatView::apps ? Shows::apps : Shows::chat;
    if (facts.key == KeyKnown::unknown)
        return Shows::nothingYet;
    return facts.key == KeyKnown::some ? Shows::chat : Shows::apps;
}

KeyKnown anyKey (const std::vector<engine::ProviderChoice>& choices, const engine::KeyRing& keys)
{
    using Key = engine::KeyRing::Status::Key;
    auto known = KeyKnown::none;
    for (const auto& c : choices)
    {
        if (c.keyVariable.isEmpty())
            continue;
        const auto key = keys.status (c.id.toStdString()).key;
        if (c.keyIsSet || key == Key::saved)
            return KeyKnown::some;
        if (key == Key::unknown)
            known = KeyKnown::unknown;
    }
    return known;
}

ChatArea::ChatArea (engine::SynthProcessor& processor, std::vector<engine::ProviderChoice> providers)
    : synth (processor),
      choices (std::move (providers)),
      chatPanel (processor.getChat()),
      appsView (processor.getMcpHub())
{
    addChildComponent (chatPanel);
    addChildComponent (appsView);
    chatPanel.onUseApps = [this]
    {
        askedForApps = true;
        choose (storage::ChatView::apps);
    };
    appsView.onUseChat = [this] { choose (storage::ChatView::chat); };
    for (const auto& c : choices)
        if (c.keyVariable.isNotEmpty())
            synth.getChat().getKeys().check (c.id.toStdString());
    refresh();
}

void ChatArea::choose (storage::ChatView view)
{
    const auto saved = synth.getUserSettings().setChatView (view);
    refresh();
    if (! saved && onMessage != nullptr)
        onMessage ("This choice could not be saved: it lasts until the host closes.");
}

void ChatArea::refresh()
{
    const auto& chat = synth.getChat();
    const auto shows = ! chat.isOn()
        ? Shows::nothingYet
        : whatToShow ({ ! chat.turns().empty(), askedForApps, synth.getUserSettings().getChatView(),
                        anyKey (choices, chat.getKeys()) });
    const bool appear = shows == Shows::apps && ! appsView.isVisible();
    chatPanel.setVisible (shows == Shows::chat);
    appsView.setVisible (shows == Shows::apps);
    if (appear)
        appsView.reopen();
    else if (shows == Shows::apps)
        appsView.refresh();
}

void ChatArea::resized()
{
    chatPanel.setBounds (getLocalBounds());
    appsView.setBounds (getLocalBounds());
}

} // namespace synombie::ui
