#pragma once

#include "synombie/engine/KeyRing.h"
#include "synombie/engine/Providers.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/AiAppsView.h"
#include "synombie/ui/ChatPanel.h"
#include "synombie/ui/ConnectQuestion.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace synombie::ui
{

enum class Shows
{
    nothingYet, // so that nothing flashes past
    question,
    apps,
    chat
};

/** Whether any provider has an API key, saved or in the environment. */
enum class KeyKnown
{
    unknown,
    none,
    some
};

struct AreaFacts
{
    bool isInTurn = false;         // one runs, or its changes wait to be decided
    bool hasConversation = false;  // or had one, until New chat was pressed in this window
    bool askedForAppsHere = false; // in this window, and the chat has not been chosen since
    storage::ChatView chosen = storage::ChatView::automatic;
    KeyKnown key = KeyKnown::unknown;
    bool asks = false; // the question of the first opening waits for its answer (MCP-05)
};

/** What belongs in the chat's place (CHT-07, MCP-05). */
Shows whatToShow (const AreaFacts& facts);

/** Looks at what is known already; KeyRing::check() finds out more. */
KeyKnown anyKey (const std::vector<engine::ProviderChoice>& choices, const engine::KeyRing& keys);

/** The chat's place in the editor: the built-in chat, or the user's AI apps while there is no API key, with a way from
    each to the other that is remembered (CHT-07). Until it is answered once on this computer, it first asks whether
    to connect the apps it finds, unless the user has begun something here by then (MCP-05). While the chat is switched
   off (CHT-06) that question is all it shows, and once it is answered it looks for nothing. Message thread. */
class ChatArea : public juce::Component
{
public:
    explicit ChatArea (engine::SynthProcessor& processor,
                       std::vector<engine::ProviderChoice> choices = engine::providerChoices());

    /** Shows what belongs here now; the editor's timer calls it, for another window may have changed it. */
    void refresh();

    ChatPanel& getChatPanel() noexcept { return chatPanel; }
    AiAppsView& getAppsView() noexcept { return appsView; }

    ConnectQuestion& getQuestion() noexcept { return question; }

    /** The question of the first opening waits for its answer, which it does with the chat off too. */
    bool isAsking() const { return question.isVisible(); }

    /** The user has begun something elsewhere in the window: the question does not come in this one. */
    void noteBegun() noexcept { hasBegun = true; }

    /** For the status line. */
    std::function<void (const juce::String&)> onMessage;

    void resized() override;

private:
    void choose (storage::ChatView view);
    bool isToAsk (bool hasConversation);
    void connectApps();
    void answered (const juce::String& message);

    engine::SynthProcessor& synth;
    const std::vector<engine::ProviderChoice> choices;
    ChatPanel chatPanel;
    AiAppsView appsView;
    ConnectQuestion question;
    bool askedForApps = false;
    bool startedNewChat = false; // the chat is in use here, though its conversation is gone
    bool hasLooked = false;      // for the apps, to know whether to ask
    bool looksKnown = false;     // the apps were looked for just now: appsView need not do it again
    bool hasBegun = false;       // the user did something here before the question came: not this time

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChatArea)
};

} // namespace synombie::ui
