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
    return entry.made.formatted ("%H:%M") + "  " + prompt + "  (" + describe (entry.decision) + ")";
}
} // namespace

HistoryButton::HistoryButton (engine::ChatWorker& worker)
    : juce::TextButton ("History"),
      chat (worker)
{
    setTooltip ("Every sound the chat made since this SYNOMBIE was opened. Click one to load it.");
    onClick = [this] { menu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)); };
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
    return result;
}

} // namespace synombie::ui
