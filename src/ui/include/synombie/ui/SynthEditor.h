#pragma once

#include "synombie/engine/SynthProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** M0 editor: the master volume only. M0's next task replaces it with a knob page generated
    from the parameter schema (RDD SCH-06); the chat panel and its on/off toggle (CHT-06)
    follow in M2. */
class SynthEditor : public juce::AudioProcessorEditor
{
public:
    explicit SynthEditor (engine::SynthProcessor& p);
    ~SynthEditor() override = default;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title { {}, SYNOMBIE_PLUGIN_PRODUCT_NAME };
    juce::Label hint { {}, "M0 test tone: play MIDI notes" };
    juce::Slider volumeSlider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label volumeLabel { {}, "Volume" };
    juce::AudioProcessorValueTreeState::SliderAttachment volumeAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthEditor)
};

} // namespace synombie::ui
