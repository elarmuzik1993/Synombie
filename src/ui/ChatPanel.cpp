#include "synombie/ui/ChatPanel.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <tuple>
#include <utility>

namespace synombie::ui
{

namespace
{
constexpr int row = 26;
constexpr int gap = 6;
constexpr int padding = 6;
constexpr int titleWidth = 46;
constexpr int buttonWidth = 80;
constexpr int ratingWidth = 58;
constexpr int keyButtonWidth = 66;
constexpr int hintHeight = 34; // two lines
constexpr int statusHeight = 18;
constexpr int diffHeight = 150;
constexpr int smallRow = 22;
constexpr int refreshHz = 15;

struct Chip
{
    const char* id;
    const char* words;
    int width;
};
constexpr std::array chipTable { Chip { "darker", "Darker", 68 }, Chip { "wider", "Wider", 62 },
                                 Chip { "moreMovement", "More movement", 116 }, Chip { "punchier", "Punchier", 80 } };

using Turn = engine::ChatWorker::Turn;
} // namespace

ChatPanel::ChatPanel (engine::ChatWorker& worker, std::vector<engine::ProviderChoice> providers)
    : chat (worker),
      choices (std::move (providers))
{
    int itemId = 1;
    for (const auto& c : choices)
        provider.addItem (c.name, itemId++);
    provider.onChange = [this] { choose (provider.getSelectedItemIndex()); };
    provider.setTitle ("Provider");
    baseUrl.setTitle ("Base URL");
    model.setTitle ("Model");
    connection.setTooltip ("Which AI answers: the provider, its address and the model");
    connection.setColour (juce::TextButton::buttonOnColourId, juce::Colours::steelblue);
    connection.onClick = [this] { showConnection (! connection.getToggleState()); };
    model.onTextChange = [this] { showConnection (connection.getToggleState()); };
    status.setFont (juce::FontOptions (13.0f));

    newKey.setTitle ("API key");
    newKey.setPasswordCharacter (0x2022);
    newKey.onReturnKey = [this] { saveKey(); };
    keyHint.setFont (juce::FontOptions (13.0f));
    keyHint.setJustificationType (juce::Justification::topLeft);
    keyHint.setMinimumHorizontalScale (1.0f);
    saveKeyButton.onClick = [this] { saveKey(); };
    replaceKeyButton.setTooltip ("Paste another key. The saved one stays until you press Save.");
    replaceKeyButton.onClick = [this]
    {
        replacingKey = true;
        refreshKey();
    };
    keepKeyButton.setTooltip ("Keep the key that is saved");
    keepKeyButton.onClick = [this]
    {
        replacingKey = false;
        newKey.clear();
        refreshKey();
    };
    removeKeyButton.onClick = [this] { askToRemoveKey(); };
    useAppsButton.setTooltip ("Shows your AI apps here in place of the chat. The conversation is kept.");
    useAppsButton.onClick = [this]
    {
        if (onUseApps != nullptr)
            onUseApps();
    };

    prompt.setTitle ("Message");
    prompt.setTextToShowWhenEmpty ("Describe a sound or a change", juce::Colours::grey);
    prompt.onReturnKey = [this] { send(); };
    sendButton.onClick = [this] { send(); };
    cancelButton.onClick = [this] { cancel(); };
    newChatButton.setTooltip ("Forget this conversation. The sound stays; changes still waiting are accepted.");
    newChatButton.onClick = [this]
    {
        if (chat.startNewChat() && onNewChat != nullptr)
            onNewChat();
        refresh();
    };
    undoButton.setTooltip ("Take back the last message you accepted, or sound you loaded. Knobs you moved since stay.");
    undoButton.onClick = [this]
    {
        chat.undo();
        refresh();
    };
    likeButton.setTooltip ("You like this sound. Click again to take it back.");
    dislikeButton.setTooltip ("You do not like this sound. Click again to take it back.");
    noteButton.setTooltip ("Say why. The AI is told when you ask for a sound like it");
    likeButton.onClick = [this] { rate (engine::History::Rating::up); };
    dislikeButton.onClick = [this] { rate (engine::History::Rating::down); };
    noteButton.onClick = [this] { askForNote(); };
    for (auto* button : { &likeButton, &dislikeButton })
        button->setColour (juce::TextButton::buttonOnColourId, juce::Colours::steelblue);
    diff.onAccept = [this]
    {
        chat.accept();
        refresh();
    };
    diff.onReject = [this]
    {
        chat.reject();
        refresh();
    };

    transcript.setTitle ("Conversation");
    transcript.setMultiLine (true, true);
    transcript.setReadOnly (true);
    transcript.setCaretVisible (false);

    struct Named
    {
        juce::Component& component;
        const char* id;
    };
    for (auto [component, id] :
         { Named { connection, "connection" }, Named { provider, "provider" }, Named { baseUrl, "baseUrl" },
           Named { model, "model" }, Named { key, "key" }, Named { newChatButton, "newChat" },
           Named { transcript, "transcript" }, Named { status, "status" }, Named { prompt, "prompt" },
           Named { sendButton, "send" } })
    {
        component.setComponentID (id);
        addAndMakeVisible (component);
    }
    for (auto [component, id] :
         { Named { newKey, "newKey" }, Named { saveKeyButton, "saveKey" }, Named { keepKeyButton, "keepKey" },
           Named { replaceKeyButton, "replaceKey" }, Named { removeKeyButton, "removeKey" },
           Named { keyHint, "keyHint" }, Named { useAppsButton, "useApps" } })
    {
        component.setComponentID (id);
        addChildComponent (component);
    }
    diff.setComponentID ("diff");
    cancelButton.setComponentID ("cancel");
    addChildComponent (diff);
    undoButton.setComponentID ("undo");
    addChildComponent (cancelButton);
    addChildComponent (undoButton);
    likeButton.setComponentID ("like");
    dislikeButton.setComponentID ("dislike");
    noteButton.setComponentID ("note");
    for (auto* button : { &likeButton, &dislikeButton, &noteButton })
        addChildComponent (button);

    static_assert (std::tuple_size_v<decltype (chips)> == chipTable.size());
    for (std::size_t i = 0; i < chips.size(); ++i)
    {
        const juce::String words (chipTable[i].words);
        chips[i].setButtonText (words);
        chips[i].setComponentID (chipTable[i].id);
        chips[i].setTooltip ("Writes this in the message. Nothing is sent until you press Send.");
        chips[i].onClick = [this, words] { suggest (words); };
        addAndMakeVisible (chips[i]);
    }

    // As the last message was sent, when the editor is opened again.
    const auto& last = chat.lastProvider();
    int index = 0;
    for (std::size_t i = 0; i < choices.size(); ++i)
        if (choices[i].id == last.presetId)
            index = static_cast<int> (i);
    provider.setSelectedItemIndex (index, juce::dontSendNotification);
    choose (index);
    if (last.presetId.isNotEmpty())
    {
        baseUrl.setText (last.baseUrl, false);
        model.setText (last.model, false);
    }
    opensForMissing = true;
    refreshKey();

    refresh();
    startTimerHz (refreshHz);
}

ChatPanel::~ChatPanel()
{
    stopTimer();
}

void ChatPanel::choose (int index)
{
    if (index < 0 || index >= static_cast<int> (choices.size()))
        return;

    const auto& c = choices[static_cast<std::size_t> (index)];
    baseUrl.setText (c.baseUrl, false);
    model.setText (c.model, false);
    newKey.clear(); // what was pasted was for another provider
    replacingKey = false;
    opensForMissing = false;
    if (c.keyVariable.isNotEmpty())
        chat.getKeys().check (c.id.toStdString());
    refreshKey();
    showConnection (connection.getToggleState());
}

const engine::ProviderChoice* ChatPanel::chosen() const
{
    const auto index = provider.getSelectedItemIndex();
    return index >= 0 && index < static_cast<int> (choices.size()) ? &choices[static_cast<std::size_t> (index)]
                                                                   : nullptr;
}

void ChatPanel::refreshKey()
{
    using Status = engine::KeyRing::Status;
    const auto* c = chosen();
    if (c == nullptr)
        return;

    auto& keys = chat.getKeys();
    const bool needsKey = c->keyVariable.isNotEmpty();
    const auto now = needsKey ? keys.status (c->id.toStdString()) : Status {};
    if (shownKey.doing == Status::Doing::saving && now.doing == Status::Doing::nothing && now.problem.empty())
        replacingKey = false;
    shownKey = now;

    if (opensForMissing && (! needsKey || now.key != Status::Key::unknown))
    {
        opensForMissing = false;
        if (needsKey && now.key == Status::Key::none && ! c->keyIsSet)
            showConnection (true);
    }

    const bool open = connection.getToggleState();
    const bool canSave = needsKey && keys.canSave();
    const bool idle = now.doing == Status::Doing::nothing;
    const bool isSaved = now.key == Status::Key::saved;
    const bool asks = canSave && idle && (replacingKey || now.key == Status::Key::none);
    key.setText (! needsKey                                 ? juce::String ("No key needed")
                     : now.doing == Status::Doing::saving   ? juce::String ("Saving the key...")
                     : now.doing == Status::Doing::removing ? juce::String ("Removing the key...")
                     : isSaved                              ? juce::String ("Key saved")
                     : now.key == Status::Key::unknown      ? juce::String ("Looking for a saved key...")
                     : c->keyIsSet                          ? "Key from " + c->keyVariable
                                                            : "Set " + c->keyVariable + " and restart",
                 juce::dontSendNotification);
    newKey.setTextToShowWhenEmpty (c->keyIsSet && ! isSaved ? "Paste one to use instead of " + c->keyVariable
                                                            : juce::String ("Paste your API key"),
                                   juce::Colours::grey);
    keyHint.setText (now.problem.empty() ? keys.about() : now.problem, juce::dontSendNotification);
    keyHint.setTooltip (keyHint.getText());

    key.setVisible (open && ! asks);
    newKey.setVisible (open && asks);
    saveKeyButton.setVisible (open && asks);
    keepKeyButton.setVisible (open && asks && isSaved);
    replaceKeyButton.setVisible (open && canSave && idle && isSaved && ! replacingKey);
    removeKeyButton.setVisible (replaceKeyButton.isVisible());
    // While changes wait to be decided there is only room for what went wrong.
    keyHint.setVisible (open && canSave && (! diff.isVisible() || ! now.problem.empty()));
    useAppsButton.setVisible (open && ! diff.isVisible());
    resized();
}

void ChatPanel::saveKey()
{
    const auto* c = chosen();
    if (c == nullptr)
        return;
    chat.getKeys().save (c->id.toStdString(), newKey.getText().toStdString());
    newKey.clear();                                          // it is never shown again, nor kept here
    shownKey.doing = engine::KeyRing::Status::Doing::saving; // it may be done already
    refreshKey();
}

void ChatPanel::askToRemoveKey()
{
    const auto* c = chosen();
    if (c == nullptr)
        return;
    removeWindow = std::make_unique<juce::AlertWindow> ("Remove the API key for " + c->name + "?",
                                                        "Every DAW on this computer stops using it. It cannot be "
                                                        "shown or brought back here.",
                                                        juce::MessageBoxIconType::NoIcon, this);
    removeWindow->addButton ("Remove", 1);
    removeWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    removeWindow->enterModalState (
        true,
        juce::ModalCallbackFunction::create (
            [self = juce::Component::SafePointer<ChatPanel> (this), id = c->id.toStdString()] (int button)
            {
                if (self == nullptr || self->removeWindow == nullptr)
                    return;
                if (button == 1)
                    self->chat.getKeys().remove (id);
                self->removeWindow->setVisible (false);
                self->refreshKey();
            }));
}

void ChatPanel::showConnection (bool open)
{
    connection.setToggleState (open, juce::dontSendNotification);
    connection.setButtonText (provider.getText() + ", " + model.getText());
    for (auto* setting : std::initializer_list<juce::Component*> { &provider, &baseUrl, &model })
        setting->setVisible (open);
    for (auto& chip : chips)
        chip.setVisible (! open); // its room is taken
    refreshKey();                 // its row, and the layout
}

void ChatPanel::suggest (const juce::String& words)
{
    const auto typed = prompt.getText().trimEnd();
    if (! typed.containsIgnoreCase (words))
        prompt.setText (typed.isEmpty() ? words : typed + ", " + words.toLowerCase(), false);
    prompt.moveCaretToEnd();
    if (prompt.isShowing())
        prompt.grabKeyboardFocus(); // so Return sends it
}

void ChatPanel::send()
{
    const auto index = provider.getSelectedItemIndex();
    if (chat.isBusy() || index < 0 || index >= static_cast<int> (choices.size()))
        return; // what was typed stays, for when the turn is over

    if (prompt.getText().trim().isEmpty())
    {
        status.setText ("Type a message first.", juce::dontSendNotification);
        return;
    }

    if (chat.send (choices[static_cast<std::size_t> (index)].id, baseUrl.getText(), model.getText(), prompt.getText(),
                   {}))
    {
        prompt.clear();
        showConnection (false); // room for the answer
    }
    refresh();
}

void ChatPanel::cancel()
{
    chat.cancel();
    cancelButton.setEnabled (false);
    status.setText ("Cancelling...", juce::dontSendNotification);
}

void ChatPanel::rate (engine::History::Rating rating)
{
    const auto id = chat.currentResult();
    const auto* entry = id ? chat.getHistory().find (*id) : nullptr;
    if (entry != nullptr)
        chat.rate (*id, entry->rating == rating ? engine::History::Rating::none : rating);
    refresh();
}

void ChatPanel::askForNote()
{
    const auto id = chat.currentResult();
    const auto* entry = id ? chat.getHistory().find (*id) : nullptr;
    if (entry == nullptr)
        return;

    noteWindow = std::make_unique<juce::AlertWindow> ("Why?", "What do you like or dislike about this sound?",
                                                      juce::MessageBoxIconType::NoIcon, this);
    noteWindow->addTextEditor ("note", entry->note);
    noteWindow->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    noteWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    noteWindow->enterModalState (
        true,
        juce::ModalCallbackFunction::create (
            [self = juce::Component::SafePointer<ChatPanel> (this), result = *id, rating = entry->rating] (int button)
            {
                if (self == nullptr || self->noteWindow == nullptr)
                    return;
                if (button == 1)
                    self->chat.rate (result, rating, self->noteWindow->getTextEditorContents ("note").trim());
                self->noteWindow->setVisible (false);
                self->refresh();
            }));
}

juce::String ChatPanel::transcriptText() const
{
    juce::StringArray lines;
    for (const auto& turn : chat.turns())
    {
        if (! lines.isEmpty())
            lines.add ({});
        lines.add ("You: " + turn.prompt);
        if (! turn.reply.liked.isEmpty())
            lines.add ("[Told the AI you like: " + turn.reply.liked.joinIntoString ("; ") + "]");
        if (! turn.reply.disliked.isEmpty())
            lines.add ("[Told the AI you disliked: " + turn.reply.disliked.joinIntoString ("; ") + "]");
        if (turn.reply.text.isNotEmpty())
            lines.add (turn.reply.text);
        if (turn.reply.note.isNotEmpty())
            lines.add (turn.reply.note);
        if (turn.state == Turn::State::accepted)
            lines.add ("[Accepted]");
        else if (turn.state == Turn::State::rejected)
            lines.add ("[Rejected]");
        else if (turn.state == Turn::State::undone)
            lines.add ("[Undone]");
    }
    return lines.joinIntoString ("\n");
}

void ChatPanel::refresh()
{
    if (const auto* c = chosen(); c != nullptr && c->keyVariable.isNotEmpty()
        && (opensForMissing || chat.getKeys().status (c->id.toStdString()) != shownKey))
        refreshKey(); // another window may have saved one

    // Apart from the rest: a knob moved by hand leaves the card, and the conversation stays where it is.
    if (auto waiting = chat.waiting(); waiting != shownChanges)
    {
        shownChanges = std::move (waiting);
        diff.show (shownChanges);
    }

    const auto current = chat.currentResult();
    const auto* rateable = current ? chat.getHistory().find (*current) : nullptr;
    const Shown now { chat.getRevision(),
                      chat.isBusy(),
                      chat.isUndecided(),
                      chat.canUndo(),
                      rateable == nullptr ? 0 : rateable->id,
                      rateable == nullptr ? engine::History::Rating::none : rateable->rating };
    if (now == shown)
        return;
    shown = now;

    transcript.setText (transcriptText(), false);
    transcript.moveCaretToEnd(); // scrolls to the newest

    sendButton.setVisible (! now.busy);
    cancelButton.setVisible (now.busy);
    cancelButton.setEnabled (now.busy);
    newChatButton.setEnabled (! now.busy);
    useAppsButton.setEnabled (! now.busy);
    using Rating = engine::History::Rating;
    undoButton.setVisible (now.canUndo);
    likeButton.setVisible (now.rateable != 0);
    dislikeButton.setVisible (now.rateable != 0);
    noteButton.setVisible (now.rating != Rating::none);
    likeButton.setToggleState (now.rating == Rating::up, juce::dontSendNotification);
    dislikeButton.setToggleState (now.rating == Rating::down, juce::dontSendNotification);
    status.setText (now.busy            ? "Working. You will hear changes as they are made."
                        : now.undecided ? "Play it, then accept or reject. Another message accepts it."
                                        : "",
                    juce::dontSendNotification);

    diff.setVisible (now.undecided);
    refreshKey(); // the card takes the hint's room; the buttons above the message come and go
}

bool ChatPanel::isInUse() const
{
    return ! prompt.isEmpty() || ! newKey.isEmpty() || chat.isBusy() || hasKeyboardFocus (true);
}

void ChatPanel::paint (juce::Graphics& g)
{
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId).withMultipliedAlpha (0.5f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText ("Chat", getLocalBounds().reduced (padding).removeFromTop (row).removeFromLeft (titleWidth),
                juce::Justification::centredLeft);
}

void ChatPanel::resized()
{
    auto area = getLocalBounds().reduced (padding);

    auto top = area.removeFromTop (row);
    top.removeFromLeft (titleWidth);
    newChatButton.setBounds (top.removeFromRight (buttonWidth));
    top.removeFromRight (gap);
    connection.setBounds (top);
    area.removeFromTop (gap);

    if (connection.getToggleState())
    {
        for (auto* setting : std::initializer_list<juce::Component*> { &provider, &baseUrl, &model })
        {
            setting->setBounds (area.removeFromTop (row));
            area.removeFromTop (gap);
        }
        auto keyRow = area.removeFromTop (row);
        area.removeFromTop (gap);
        for (auto* button : { &removeKeyButton, &replaceKeyButton, &keepKeyButton, &saveKeyButton })
            if (button->isVisible())
            {
                button->setBounds (keyRow.removeFromRight (keyButtonWidth));
                keyRow.removeFromRight (gap);
            }
        key.setBounds (keyRow);
        newKey.setBounds (keyRow);
        if (keyHint.isVisible())
        {
            keyHint.setBounds (area.removeFromTop (hintHeight));
            area.removeFromTop (gap);
        }
        if (useAppsButton.isVisible())
        {
            useAppsButton.setBounds (area.removeFromTop (row));
            area.removeFromTop (gap);
        }
    }

    auto bottom = area.removeFromBottom (row);
    const auto button = bottom.removeFromRight (buttonWidth);
    sendButton.setBounds (button);
    cancelButton.setBounds (button);
    bottom.removeFromRight (gap);
    prompt.setBounds (bottom);
    area.removeFromBottom (gap);
    if (! connection.getToggleState())
    {
        auto examples = area.removeFromBottom (smallRow);
        area.removeFromBottom (gap);
        for (std::size_t i = 0; i < chips.size(); ++i)
        {
            chips[i].setBounds (examples.removeFromLeft (chipTable[i].width));
            examples.removeFromLeft (gap);
        }
    }
    status.setBounds (area.removeFromBottom (statusHeight));

    const std::initializer_list<juce::TextButton*> extras { &undoButton, &noteButton, &dislikeButton, &likeButton };
    if (std::any_of (extras.begin(), extras.end(), [] (const auto* extra) { return extra->isVisible(); }))
    {
        auto about = area.removeFromBottom (smallRow); // about the sound that plays
        area.removeFromBottom (gap);
        for (auto* extra : extras)
            if (extra->isVisible())
            {
                extra->setBounds (about.removeFromRight (extra == &undoButton ? buttonWidth : ratingWidth));
                about.removeFromRight (gap);
            }
    }

    if (diff.isVisible())
    {
        diff.setBounds (area.removeFromBottom (juce::jmin (diffHeight, area.getHeight() - 2 * gap)));
        area.removeFromBottom (gap);
    }
    transcript.setBounds (area);
}

} // namespace synombie::ui
