#pragma once

#include "synombie/engine/ChatWorker.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <utility>
#include <vector>

namespace synombie::ui
{

/** Opens the presets saved in the user's library, by name; a click on one loads it (RDD LIB-04, LIB-08). The
    folder is read anew each time, so presets copied in by hand show up. In the header, as the library
    works with the chat off too (CHT-06). A timer greys it out while a turn is running. Message
    thread. */
class LibraryButton
    : public juce::TextButton
    , private juce::Timer
{
public:
    explicit LibraryButton (engine::ChatWorker& worker);
    ~LibraryButton() override;

    /** What a click opens, once the folder is read: Undo while there is something to undo, then these, then the same
        again to delete one (LIB-10), which asks first, then a way to clear what was learnt of the user's taste
        (SND-05). */
    juce::PopupMenu menu (const std::vector<storage::PresetLibrary::Entry>& presets);

    void refresh() { setEnabled (! chat.isBusy()); }

    std::function<void (const juce::String&)> onMessage; // a sentence for the user: what a load or a delete came to

    /** Shows a question, and hands on the number of the button pressed. A test answers in its place. */
    using Ask = std::function<void (const juce::MessageBoxOptions&, std::function<void (int)>)>;
    Ask ask = [] (const juce::MessageBoxOptions& options, std::function<void (int)> onAnswer)
    { juce::AlertWindow::showAsync (options, std::move (onAnswer)); };

private:
    void timerCallback() override { refresh(); }
    void open();
    void askToForget();
    void askToDelete (const storage::PresetLibrary::Entry& preset);
    void load (const storage::PresetLibrary::Entry& preset);

    engine::ChatWorker& chat;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryButton)
};

} // namespace synombie::ui
