#pragma once

#include "synombie/engine/ChatWorker.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdint>
#include <functional>

namespace synombie::ui
{

/** Opens the chat's results, newest first; a click on one loads it (RDD LIB-01, LIB-02), and
    a submenu saves one to the library (LIB-03). In the header,
    as History works with the chat off too (CHT-06). A timer greys it out while there is nothing to
    show or a turn is running. Message thread. */
class HistoryButton
    : public juce::TextButton
    , private juce::Timer
{
public:
    explicit HistoryButton (engine::ChatWorker& worker);
    ~HistoryButton() override;

    /** What a click opens: Undo while there is something to undo, then the results, then those not saved yet. */
    juce::PopupMenu menu();

    void refresh();

    std::function<void (const juce::String&)> onMessage; // a sentence for the user: what a save came to

private:
    void save (std::uint64_t id);
    void timerCallback() override { refresh(); }

    engine::ChatWorker& chat;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HistoryButton)
};

} // namespace synombie::ui
