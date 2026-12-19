#pragma once

#include "synombie/schema/ParamSpec.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <string_view>
#include <vector>

namespace synombie::ui
{

/** Every parameter of the schema as a control, generated from the table (RDD SCH-06): a knob for
    float and int, a toggle for bool, a menu for enum, each attached to its host parameter and
    laid out in one box per group (osc1, filter, master...). A new schema row shows up here with
    no change to this code. Message thread. */
class KnobPage : public juce::Component
{
public:
    explicit KnobPage (juce::AudioProcessorValueTreeState& state);
    ~KnobPage() override;

    /** The height the page needs at this width: the groups flow left to right and wrap. */
    int getHeightForWidth (int width);

    /** The control for a schema id (a Slider, ToggleButton or ComboBox), or nullptr. */
    juce::Component* findControl (std::string_view schemaId) const;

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
        juce::String name;
        size_t first = 0, count = 0;
        juce::Rectangle<int> bounds;
    };

    /** Places every group at this width; returns the height used. With apply false, only measures. */
    int layout (int width, bool apply);

    std::vector<Control> controls;
    std::vector<Group> groups;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnobPage)
};

} // namespace synombie::ui
