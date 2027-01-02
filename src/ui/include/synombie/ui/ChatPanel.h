#pragma once

#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/Providers.h"
#include "synombie/ui/DiffCard.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace synombie::ui
{

/** The chat (RDD CHT-01): pick a provider, describe a sound, read the reply, and accept, reject
    or undo what it changed. The conversation lives in engine::ChatWorker and a timer shows it as it is, so
    closing the editor during a turn, or before deciding, loses nothing. The provider, its address, the
    model and the key fold into one button, which starts open when a key is missing. A saved key is never shown.
   Children carry component ids (connection, provider, baseUrl, model, key, newKey, saveKey, keepKey, replaceKey,
   removeKey, keyHint, useApps, newChat, transcript, diff, status, undo, like, dislike, note, darker, wider,
   moreMovement, punchier, prompt, send, cancel) for tests and accessibility. Message thread. */
class ChatPanel
    : public juce::Component
    , private juce::Timer
{
public:
    explicit ChatPanel (engine::ChatWorker& worker,
                        std::vector<engine::ProviderChoice> providers = engine::providerChoices());
    ~ChatPanel() override;

    static constexpr int preferredWidth = 360;  // the chat's column
    static constexpr int preferredHeight = 412; // the least it needs

    /** The user would rather have the AI apps here (CHT-07). */
    std::function<void()> onUseApps;

    /** New chat was pressed: the conversation is gone. */
    std::function<void()> onNewChat;

    /** Shows the chat as it is now; a timer calls it, so a caller seldom has to. */
    void refresh();

    /** Whether the user is doing something here that should not be taken away: text or a key is typed, a turn runs, or
        the keyboard is here. */
    bool isInUse() const;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    /** What refresh() last showed. */
    struct Shown
    {
        int revision = -1;
        bool busy = false;
        bool undecided = false;
        bool canUndo = false;
        std::uint64_t rateable = 0; // the result that Like and Dislike are about; 0 for none
        engine::History::Rating rating = engine::History::Rating::none;
        bool operator== (const Shown&) const = default;
    };

    void timerCallback() override { refresh(); }
    void choose (int index);
    void showConnection (bool open);
    /** The preset chosen, or null. */
    const engine::ProviderChoice* chosen() const;
    /** Shows what is known of the chosen provider's key: a field for one, or that it is saved. */
    void refreshKey();
    void saveKey();
    void askToRemoveKey();
    /** Writes an example into the message, after what is typed there. Sends nothing (UX-02). */
    void suggest (const juce::String& words);
    void send();
    void cancel();
    void rate (engine::History::Rating rating);
    void askForNote();
    juce::String transcriptText() const;

    engine::ChatWorker& chat;
    const std::vector<engine::ProviderChoice> choices;
    Shown shown;
    std::vector<patch::Change> shownChanges; // on the diff card

    juce::TextButton connection; // names the provider and model; opens the four below
    juce::ComboBox provider;
    juce::TextEditor baseUrl, model, newKey, prompt, transcript;
    juce::Label key, keyHint, status;
    juce::TextButton saveKeyButton { "Save" }, keepKeyButton { "Keep" }, replaceKeyButton { "Replace" },
        removeKeyButton { "Remove" };
    juce::TextButton useAppsButton { "Use an AI app instead" };
    engine::KeyRing::Status shownKey;
    bool replacingKey = false;    // the field is open for a new one, though one is saved
    bool opensForMissing = false; // the panel is new and does not know yet whether a key is missing
    std::unique_ptr<juce::AlertWindow> removeWindow;
    juce::TextButton newChatButton { "New chat" }, sendButton { "Send" }, cancelButton { "Cancel" },
        undoButton { "Undo" }, likeButton { "Like" }, dislikeButton { "Dislike" }, noteButton { "Note..." };
    std::array<juce::TextButton, 4> chips; // examples of what to ask for; hidden while the provider is open
    std::unique_ptr<juce::AlertWindow> noteWindow;
    DiffCard diff;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChatPanel)
};

} // namespace synombie::ui
