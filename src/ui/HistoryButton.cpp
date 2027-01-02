#include "synombie/ui/HistoryButton.h"

namespace synombie::ui
{

namespace
{
constexpr int refreshHz = 10;
constexpr int promptCharacters = 60;

using Decision = engine::History::Decision;

juce::String describe (Decision decision)
{
    switch (decision)
    {
        case Decision::waiting:
            return "not decided";
        case Decision::accepted:
            return "accepted";
        case Decision::rejected:
            return "rejected";
        case Decision::undone:
            return "undone";
    }
    return {};
}

juce::String lineFor (const engine::History::Entry& entry)
{
    auto prompt = entry.prompt.replaceCharacters ("\r\n\t", "   ");
    if (prompt.length() > promptCharacters)
        prompt = prompt.substring (0, promptCharacters).trimEnd() + "...";
    using Rating = engine::History::Rating;
    return entry.made.formatted ("%H:%M") + "  " + prompt + "  (" + describe (entry.decision)
        + (entry.tweaks.empty() ? "" : ", tweaked")
        + (entry.rating == Rating::up         ? ", liked"
               : entry.rating == Rating::down ? ", disliked"
                                              : "")
        + (entry.saving == engine::History::Entry::Saving::done ? ", saved as " + entry.savedAs : juce::String()) + ")";
}
} // namespace

HistoryButton::HistoryButton (engine::ChatWorker& worker)
    : juce::TextButton ("History"),
      chat (worker)
{
    setTooltip (
        "Every sound the chat made since this SYNOMBIE was opened. Click one to load it, or save it to your library.");
    onClick = [this]
    {
        chat.checkSaved (
            [self = juce::Component::SafePointer<HistoryButton> (this)]
            {
                if (self != nullptr)
                    self->menu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (self.getComponent()));
            });
    };
    refresh();
    startTimerHz (refreshHz);
}

HistoryButton::~HistoryButton()
{
    stopTimer();
}

void HistoryButton::refresh()
{
    setEnabled (! chat.isBusy() && ! chat.getHistory().entries().empty());
}

juce::PopupMenu HistoryButton::menu()
{
    // The menu can outlive the editor, and the entry it names can be gone by the click.
    const juce::Component::SafePointer<HistoryButton> self (this);
    juce::PopupMenu result;
    if (chat.canUndo())
    {
        result.addItem ("Undo the last accepted message or load",
                        [self]
                        {
                            if (self != nullptr)
                                self->chat.undo();
                        });
        result.addSeparator();
    }

    const auto& entries = chat.getHistory().entries();
    for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry)
        result.addItem (lineFor (*entry),
                        [self, id = entry->id]
                        {
                            if (self != nullptr)
                                self->chat.loadResult (id);
                        });

    juce::PopupMenu unsaved;
    for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry)
        if (entry->saving == engine::History::Entry::Saving::no)
            unsaved.addItem (lineFor (*entry),
                             [self, id = entry->id]
                             {
                                 if (self != nullptr)
                                     self->save (id);
                             });
    result.addSeparator();
    result.addSubMenu ("Save to library", unsaved, unsaved.getNumItems() > 0);
    return result;
}

void HistoryButton::save (std::uint64_t id)
{
    const juce::Component::SafePointer<HistoryButton> self (this);
    chat.saveResult (id,
                     [self] (const engine::SavedResult& saved)
                     {
                         if (self == nullptr || ! self->onMessage)
                             return;
                         const auto toJuce = [] (const std::string& s)
                         { return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size())); };
                         self->onMessage (saved.error.empty()
                                              ? "Saved to your library as \"" + toJuce (saved.name) + "\"."
                                              : "Not saved. " + toJuce (saved.error));
                     });
}

} // namespace synombie::ui
