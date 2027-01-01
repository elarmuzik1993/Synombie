#pragma once

#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/PatchBinding.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace synombie::ui
{

/** Saves the sound heard now to the library under the user's own name for it, whoever made it (RDD LIB-09). A name that
    is taken is never replaced: a free one is put in its place, for a second press.

    The editor's Save button opens it over the knobs. It keeps what was typed until the sound is saved or the user
    cancels, so that closing it to turn a knob loses nothing. Children carry component ids (name, tags, status, save,
    cancel) for tests and accessibility. Message thread. */
class SavePanel
    : public juce::Component
    , private juce::Timer
{
public:
    SavePanel (engine::ChatWorker& chatWorker, engine::PatchBinding& patchBinding);
    ~SavePanel() override;

    static constexpr int preferredWidth = 380;
    static constexpr int preferredHeight = 164; // padding, 4 rows, two lines of status, gaps

    /** Gets it ready to type in: called once it is visible. */
    void open();

    /** It is done: after a save, Cancel or Escape. */
    std::function<void()> onClose;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    enum class Stage
    {
        typing,
        saving,
        saved
    };

    void timerCallback() override { close(); }
    void save();
    void hear (const engine::SavedResult& result);
    void cancel();
    void close();
    void setStage (Stage next);
    void say (const juce::String& what);

    engine::ChatWorker& chat;
    engine::PatchBinding& binding;
    juce::Label nameLabel { {}, "Name" }, tagsLabel { {}, "Tags" }, status;
    juce::TextEditor name, tags;
    juce::TextButton saveButton { "Save" }, cancelButton { "Cancel" };
    Stage stage = Stage::typing;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SavePanel)
};

} // namespace synombie::ui
