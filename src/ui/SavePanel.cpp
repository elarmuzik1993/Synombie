#include "synombie/ui/SavePanel.h"

#include "synombie/patch/PatchState.h"

#include <initializer_list>
#include <string>

namespace synombie::ui
{

namespace
{
constexpr int row = 24;
constexpr int gap = 4;
constexpr int padding = 6;
constexpr int labelWidth = 56;
constexpr int buttonWidth = 80;
constexpr int timeToRead = 2000; // ms

juce::String readable (const std::string& text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}
} // namespace

SavePanel::SavePanel (engine::ChatWorker& chatWorker, engine::PatchBinding& patchBinding)
    : chat (chatWorker),
      binding (patchBinding)
{
    const auto add = [this] (juce::Component& component, const juce::String& id)
    {
        component.setComponentID (id);
        addAndMakeVisible (component);
    };
    add (nameLabel, "nameLabel");
    add (name, "name");
    add (tagsLabel, "tagsLabel");
    add (tags, "tags");
    add (status, "status");
    add (cancelButton, "cancel");
    add (saveButton, "save");

    name.setTitle ("Name of the sound");
    tags.setTitle ("Tags, separated by commas");
    tags.setTextToShowWhenEmpty ("Optional: bass, dark", juce::Colours::grey);
    status.setJustificationType (juce::Justification::topLeft);
    status.setMinimumHorizontalScale (1.0f);
    for (auto* field : { &name, &tags })
    {
        field->onReturnKey = [this] { save(); };
        field->onEscapeKey = [this] { cancel(); };
    }
    saveButton.onClick = [this] { save(); };
    cancelButton.onClick = [this] { cancel(); };
    setWantsKeyboardFocus (true); // the fields give it up while it saves
}

SavePanel::~SavePanel()
{
    stopTimer();
}

void SavePanel::open()
{
    if (stage == Stage::saved)
    {
        stopTimer();
        setStage (Stage::typing);
        say ({});
    }
    // A loaded preset's name stays with the patch through later edits.
    const auto grewFrom = binding.patch().state().meta.value ("name", std::string());
    const auto isStale = name.getText() == filledIn && grewFrom != filledFor;
    if (stage == Stage::typing && (name.isEmpty() || isStale))
    {
        fillIn (grewFrom == patch::PatchState().meta.value ("name", std::string()) ? juce::String()
                                                                                   : readable (grewFrom));
        if (isStale)
            say ({});
    }
    focusName();
}

void SavePanel::fillIn (const juce::String& suggestion)
{
    filledIn = suggestion;
    filledFor = binding.patch().state().meta.value ("name", std::string());
    name.setText (suggestion, false);
}

void SavePanel::focusName()
{
    if (! name.isShowing())
        return;
    name.grabKeyboardFocus();
    name.selectAll();
}

bool SavePanel::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
        cancel();
    else if (key == juce::KeyPress::returnKey)
        save();
    else
        return false;
    return true;
}

void SavePanel::save()
{
    if (stage != Stage::typing)
        return;
    setStage (Stage::saving);
    say ("Saving...");
    chat.saveSound ({ name.getText(), engine::tagsIn (tags.getText()) },
                    [self = juce::Component::SafePointer<SavePanel> (this)] (const engine::SavedResult& result)
                    {
                        if (self != nullptr)
                            self->hear (result);
                    });
}

void SavePanel::hear (const engine::SavedResult& result)
{
    if (! isVisible() && onMessage)
        onMessage (result.error.empty() ? "Saved to your library as \"" + readable (result.name) + "\"."
                                        : "Not saved. " + readable (result.error));
    if (result.error.empty())
    {
        setStage (Stage::saved);
        say ("Saved as \"" + readable (result.name) + "\".");
        name.clear();
        tags.clear();
        startTimer (timeToRead);
        return;
    }

    setStage (Stage::typing);
    if (result.freeName.empty())
        say (readable (result.error));
    else
    {
        say ("That name is taken. Press Save to use this one.");
        fillIn (readable (result.freeName));
    }
    focusName();
}

void SavePanel::cancel()
{
    if (stage == Stage::typing)
    {
        name.clear();
        tags.clear();
        say ({});
    }
    close();
}

void SavePanel::close()
{
    stopTimer();
    if (onClose)
        onClose();
}

void SavePanel::setStage (Stage next)
{
    stage = next;
    if (stage != Stage::typing && hasKeyboardFocus (true))
        grabKeyboardFocus(); // else a second Return would go to the DAW
    for (auto* component : std::initializer_list<juce::Component*> { &name, &tags, &saveButton })
        component->setEnabled (stage == Stage::typing);
    cancelButton.setButtonText (stage == Stage::typing ? "Cancel" : "Close");
}

void SavePanel::say (const juce::String& what)
{
    status.setText (what, juce::dontSendNotification);
    status.setTooltip (what); // a folder's path may not fit
}

void SavePanel::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId)); // it lies over the knobs
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText ("Save this sound", getLocalBounds().reduced (padding).removeFromTop (row),
                juce::Justification::centredLeft);
}

void SavePanel::resized()
{
    auto area = getLocalBounds().reduced (padding);
    area.removeFromTop (row); // the title
    const auto place = [&area] (juce::Label& label, juce::TextEditor& field)
    {
        area.removeFromTop (gap);
        auto line = area.removeFromTop (row);
        label.setBounds (line.removeFromLeft (labelWidth));
        field.setBounds (line);
    };
    place (nameLabel, name);
    place (tagsLabel, tags);

    auto bottom = area.removeFromBottom (row);
    saveButton.setBounds (bottom.removeFromRight (buttonWidth));
    bottom.removeFromRight (gap);
    cancelButton.setBounds (bottom.removeFromRight (buttonWidth));
    area.removeFromTop (gap);
    area.removeFromBottom (gap);
    status.setBounds (area);
}

} // namespace synombie::ui
