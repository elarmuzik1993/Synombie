#include "synombie/ui/LibraryButton.h"

#include <string>

namespace synombie::ui
{

namespace
{
constexpr int refreshHz = 10;

juce::String toJuce (const std::string& text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}

juce::String lineFor (const storage::PresetLibrary::Entry& preset)
{
    juce::StringArray tags;
    for (const auto& tag : preset.tags)
        tags.add (toJuce (tag));
    return toJuce (preset.name) + (tags.isEmpty() ? juce::String() : "  (" + tags.joinIntoString (", ") + ")");
}
} // namespace

LibraryButton::LibraryButton (engine::ChatWorker& worker)
    : juce::TextButton ("Library"),
      chat (worker)
{
    setTooltip ("The sounds saved in your library. Click one to load it.");
    onClick = [this] { open(); };
    refresh();
    startTimerHz (refreshHz);
}

LibraryButton::~LibraryButton()
{
    stopTimer();
}

void LibraryButton::open()
{
    const juce::Component::SafePointer<LibraryButton> self (this);
    chat.listPresets (
        [self] (const std::vector<storage::PresetLibrary::Entry>& presets)
        {
            if (self != nullptr)
                self->menu (presets).showMenuAsync (
                    juce::PopupMenu::Options().withTargetComponent (self.getComponent()));
        });
}

juce::PopupMenu LibraryButton::menu (const std::vector<storage::PresetLibrary::Entry>& presets)
{
    const juce::Component::SafePointer<LibraryButton> self (this); // the menu can outlive the editor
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
    if (presets.empty())
        result.addItem ("Nothing saved yet. Save a sound from History.", false, false, nullptr);
    for (const auto& preset : presets)
        result.addItem (lineFor (preset),
                        [self, preset]
                        {
                            if (self != nullptr)
                                self->load (preset);
                        });
    return result;
}

void LibraryButton::load (const storage::PresetLibrary::Entry& preset)
{
    const juce::Component::SafePointer<LibraryButton> self (this);
    chat.loadPreset (preset,
                     [self, name = toJuce (preset.name)] (const engine::LoadedFromLibrary& loaded)
                     {
                         if (self == nullptr || ! self->onMessage)
                             return;
                         auto message =
                             loaded.error.empty() ? "Loaded \"" + name + "\"." : "Not loaded. " + toJuce (loaded.error);
                         for (const auto& warning : loaded.warnings)
                             message += " " + toJuce (warning);
                         self->onMessage (message);
                     });
}

} // namespace synombie::ui
