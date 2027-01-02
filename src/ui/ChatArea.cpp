#include "synombie/ui/ChatArea.h"

#include <algorithm>
#include <utility>

namespace synombie::ui
{

namespace
{
constexpr auto notSaved = "This choice could not be saved: it lasts until the host closes.";

/** Or about to be: nothing is left to ask about it. */
bool isConnected (const engine::McpHub& hub, engine::AgentApp app)
{
    using State = engine::AgentApps::Status::State;
    const auto state = hub.getApps().status (app).state;
    return state == State::setUp || state == State::connected || state == State::working;
}
} // namespace

Shows whatToShow (const AreaFacts& facts)
{
    using storage::ChatView;
    if (facts.isInTurn)
        return Shows::chat; // what decides it must stay in sight
    if (facts.hasConversation && ! (facts.askedForAppsHere && facts.chosen == ChatView::apps))
        return Shows::chat;
    if (facts.asks)
        return Shows::question;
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
      chatPanel (processor.getChat(), choices),
      appsView (processor.getMcpHub())
{
    addChildComponent (chatPanel);
    addChildComponent (appsView);
    addChildComponent (question);
    chatPanel.onUseApps = [this]
    {
        askedForApps = true;
        startedNewChat = false;
        choose (storage::ChatView::apps);
    };
    chatPanel.onNewChat = [this] { startedNewChat = true; };
    appsView.onPress = [this] { hasBegun = true; };
    question.onConnect = [this] { connectApps(); };
    question.onNotNow = [this]
    { answered (synth.getChat().isOn() ? "" : "Press Connect when you want to add your AI apps."); };
    appsView.onUseChat = [this] { choose (storage::ChatView::chat); };
    for (const auto& c : choices)
        if (c.keyVariable.isNotEmpty())
            synth.getChat().getKeys().check (c.id.toStdString());
    refresh();
}

void ChatArea::choose (storage::ChatView view)
{
    hasBegun = true;
    const auto saved = synth.getUserSettings().setChatView (view);
    refresh();
    if (! saved && onMessage != nullptr)
        onMessage (notSaved);
}

bool ChatArea::isToAsk (bool hasConversation)
{
    if (synth.getUserSettings().wasAskedToConnect() || hasConversation)
        return false;
    auto& hub = synth.getMcpHub();
    if (! hasLooked)
    {
        hasLooked = looksKnown = true;
        hub.lookForApps();
    }
    if (question.isVisible()) // it stays, whatever another window looks for, while it has something to ask
        return std::any_of (question.getApps().begin(), question.getApps().end(),
                            [&hub] (auto app) { return ! isConnected (hub, app); });
    hasBegun = hasBegun || chatPanel.isInUse();
    if (hasBegun || juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown()
        || juce::Component::getNumCurrentlyModalComponents() > 0) // a menu is open, or a value is being typed
        return false;
    auto apps = appsToOffer (hub);
    if (apps.empty())
        return false;
    question.ask (std::move (apps));
    return true;
}

void ChatArea::connectApps()
{
    auto& hub = synth.getMcpHub();
    for (const auto app : question.getApps())
        if (! isConnected (hub, app))
            if (const auto why = hub.connectApp (app); why.isNotEmpty())
            {
                question.say (why);
                return;
            }
    answered ("Connecting your AI apps. Press Connect to see how they are doing.");
}

void ChatArea::answered (const juce::String& message)
{
    const auto saved = synth.getUserSettings().setAskedToConnect (true);
    refresh();
    const auto words = ! saved ? juce::String (notSaved) : appsView.isVisible() ? juce::String() : message;
    if (words.isNotEmpty() && onMessage != nullptr)
        onMessage (words);
}

void ChatArea::refresh()
{
    const auto& chat = synth.getChat();
    const auto chosen = synth.getUserSettings().getChatView();
    if (chosen == storage::ChatView::chat)
        askedForApps = false;
    const bool hasConversation = startedNewChat || ! chat.turns().empty();
    const auto asks = isToAsk (hasConversation);
    const auto shows = chat.isOn() ? whatToShow ({ chat.isBusy() || chat.isUndecided(), hasConversation, askedForApps,
                                                   chosen, anyKey (choices, chat.getKeys()), asks })
        : asks                     ? Shows::question
                                   : Shows::nothingYet;
    looksKnown = looksKnown || question.isVisible(); // it came after a look
    question.setVisible (shows == Shows::question);
    const bool appear = shows == Shows::apps && ! appsView.isVisible();
    chatPanel.setVisible (shows == Shows::chat);
    appsView.setVisible (shows == Shows::apps);
    if (appear && ! looksKnown)
        appsView.reopen();
    else if (shows == Shows::apps)
        appsView.refresh();
    if (shows == Shows::apps || shows == Shows::chat || (! chat.isOn() && ! asks))
        looksKnown = false; // old by the time the apps appear
}

void ChatArea::resized()
{
    chatPanel.setBounds (getLocalBounds());
    appsView.setBounds (getLocalBounds());
    question.setBounds (getLocalBounds());
}

} // namespace synombie::ui
