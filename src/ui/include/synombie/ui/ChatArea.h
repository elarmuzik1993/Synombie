#pragma once

#include "synombie/engine/KeyRing.h"
#include "synombie/engine/Providers.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/AiAppsView.h"
#include "synombie/ui/ChatPanel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace synombie::ui
{

enum class Shows
{
    nothingYet, // so that nothing flashes past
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
};

/** What belongs in the chat's place (CHT-07). */
Shows whatToShow (const AreaFacts& facts);

/** Looks at what is known already; KeyRing::check() finds out more. */
KeyKnown anyKey (const std::vector<engine::ProviderChoice>& choices, const engine::KeyRing& keys);

/** The chat's place in the editor: the built-in chat, or the user's AI apps while there is no API key, with a way from
    each to the other that is remembered (CHT-07). While the chat is switched off (CHT-06) it shows and looks for
    nothing. Message thread. */
class ChatArea : public juce::Component
{
public:
    explicit ChatArea (engine::SynthProcessor& processor,
                       std::vector<engine::ProviderChoice> choices = engine::providerChoices());

    /** Shows what belongs here now; the editor's timer calls it, for another window may have changed it. */
    void refresh();

    ChatPanel& getChatPanel() noexcept { return chatPanel; }
    AiAppsView& getAppsView() noexcept { return appsView; }

    /** For the header's line. */
    std::function<void (const juce::String&)> onMessage;

    void resized() override;

private:
    void choose (storage::ChatView view);

    engine::SynthProcessor& synth;
    const std::vector<engine::ProviderChoice> choices;
    ChatPanel chatPanel;
    AiAppsView appsView;
    bool askedForApps = false;
    bool startedNewChat = false; // the chat is in use here, though its conversation is gone

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChatArea)
};

} // namespace synombie::ui
