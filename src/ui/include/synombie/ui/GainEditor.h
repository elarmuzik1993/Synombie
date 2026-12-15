#pragma once

#include "synombie/engine/GainProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

class GainEditor : public juce::AudioProcessorEditor
{
public:
    explicit GainEditor (engine::GainProcessor& p);
    ~GainEditor() override = default;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Slider gainSlider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label gainLabel { {}, "Gain" };
    juce::AudioProcessorValueTreeState::SliderAttachment gainAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GainEditor)
};

} // namespace synombie::ui
