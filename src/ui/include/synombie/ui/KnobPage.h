#pragma once

#include "synombie/engine/PatchBinding.h"
#include "synombie/patch/PatchState.h"
#include "synombie/schema/ParamSpec.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace synombie::ui
{

/** Every parameter of the schema as a control, generated from the table (RDD SCH-06): a knob for
    float and int, a toggle for bool, a menu for enum, each attached to its host parameter and
    laid out in one box per group (osc1, filter, master...) or effect, whose on/off switch is beside its name.
    What does nothing as the patch is (patch::isIdle) is dimmed, and still turns. The envelopes share a box, and so do
    the LFOs, with a tab each, so more of them need no more room; an LFO's has an Edit button (edit.lfo1...) for its
   drawn shape. A new schema row shows up here with no change to this code. Message thread. */
class KnobPage
    : public juce::Component
    , private juce::Timer
{
public:
    KnobPage (juce::AudioProcessorValueTreeState& state, engine::PatchBinding& binding);
    ~KnobPage() override;

    /** The height the page needs at this width: the groups flow left to right and wrap. */
    int getHeightForWidth (int width);

    /** The control for a schema id (a Slider, ToggleButton or ComboBox), or nullptr. */
    juce::Component* findControl (std::string_view schemaId) const;

    /** Brings this group's tab to the front (env2, lfo1...); one without a tab always shows. */
    void showGroup (const juce::String& name);

    /** Where a group's box is, on the page. */
    juce::Rectangle<int> getGroupBounds (const juce::String& name) const;

    /** Called with the LFO ("lfo2") when its Edit button is pressed, and when another LFO's tab is. */
    std::function<void (const juce::String&)> onEditShape, onLfoShown;

    /** Dims what does nothing in the patch as it is now; a timer calls it. */
    void refresh();
    bool isDimmed (std::string_view schemaId) const;

    int getNumControls() const noexcept { return static_cast<int> (controls.size()); }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    struct Control
    {
        const schema::ParamSpec* spec = nullptr;
        std::unique_ptr<juce::Component> widget;
        std::unique_ptr<juce::Label> label;
        // After the widget: attachments go first when a Control is destroyed.
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboBox;
    };

    struct Group
    {
        juce::String name;  // schema::sectionOf: osc1, lfo2, fx.delay
        juce::String title; // what people read
        size_t first = 0, count = 0;
        juce::String family;                    // "env", "lfo": groups in a row that share a box; else empty
        std::unique_ptr<juce::TextButton> tab;  // of a group with a family
        std::unique_ptr<juce::TextButton> edit; // an LFO's: draws its shape
        bool shown = true;
        juce::Rectangle<int> bounds;
    };

    void timerCallback() override { refresh(); }
    void addTab (Group& group);

    /** Places every group at this width; returns the height used. With apply false, only measures. */
    int layout (int width, bool apply);

    engine::PatchBinding& binding;
    std::optional<patch::PatchState> shown; // the patch the dimming is for
    std::vector<Control> controls;
    std::vector<Group> groups;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobPage)
};

} // namespace synombie::ui
