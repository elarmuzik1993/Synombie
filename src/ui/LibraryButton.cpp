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
        result.addItem ("Nothing saved yet. Press Save to keep the sound you hear.", false, false, nullptr);
    for (const auto& preset : presets)
        result.addItem (lineFor (preset),
                        [self, preset]
                        {
                            if (self != nullptr)
                                self->load (preset);
                        });
    if (! presets.empty())
    {
        juce::PopupMenu toDelete;
        for (const auto& preset : presets)
            toDelete.addItem (lineFor (preset),
                              [self, preset]
                              {
                                  if (self != nullptr)
                                      self->askToDelete (preset);
                              });
        result.addSeparator();
        result.addSubMenu ("Delete a sound", std::move (toDelete));
    }
    if (chat.usesTaste())
    {
        result.addSeparator();
        result.addItem ("Forget my taste...",
                        [self]
                        {
                            if (self != nullptr)
                                self->askToForget();
                        });
    }
    return result;
}

void LibraryButton::askToForget()
{
    const auto options =
        juce::MessageBoxOptions()
            .withTitle ("Forget my taste?")
            .withMessage ("The AI will no longer be told of sounds you have liked or disliked until "
                          "now. Your presets and logs stay on your disk.")
            .withButton ("Forget", 1)
            .withButton (juce::MessageBoxButtonOptions ("Cancel", 0).setRole (juce::MessageBoxButtonRole::cancel))
            .withAssociatedComponent (this);
    ask (options,
         [self = juce::Component::SafePointer<LibraryButton> (this)] (int button)
         {
             if (self == nullptr || button != 1)
                 return;
             self->chat.forgetTaste (
                 [self] (bool forgotten)
                 {
                     if (self != nullptr && self->onMessage)
                         self->onMessage (forgotten ? "Forgotten. SYNOMBIE learns your taste afresh from now on."
                                                    : "Not forgotten: the library folder cannot be written.");
                 });
         });
}

void LibraryButton::askToDelete (const storage::PresetLibrary::Entry& preset)
{
    const juce::String trash (storage::trashName);
    const auto options =
        juce::MessageBoxOptions()
            .withTitle ("Delete \"" + toJuce (preset.name) + "\"?")
            .withMessage ("It goes to the " + trash + ", and you can put it back from there.")
            .withButton (juce::MessageBoxButtonOptions ("Cancel", 0).setRole (juce::MessageBoxButtonRole::cancel))
            .withButton ("Delete", 1)
            .withAssociatedComponent (this);
    ask (options,
         [self = juce::Component::SafePointer<LibraryButton> (this), preset, trash] (int button)
         {
             if (self == nullptr || button != 1)
                 return;
             self->chat.deletePreset (preset,
                                      [self, trash, name = toJuce (preset.name)] (const std::string& error)
                                      {
                                          if (self != nullptr && self->onMessage)
                                              self->onMessage (error.empty()
                                                                   ? "\"" + name + "\" is in the " + trash + "."
                                                                   : "Not deleted. " + toJuce (error));
                                      });
         });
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
