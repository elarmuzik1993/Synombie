#pragma once

#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/KnobPage.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** The editor: a title and the knob page generated from the schema (RDD SCH-06). The chat
    panel and its on/off toggle (CHT-06) join it in M2. Message thread. */
class SynthEditor : public juce::AudioProcessorEditor
{
public:
    explicit SynthEditor (engine::SynthProcessor& p);
    ~SynthEditor() override = default;

    KnobPage& getKnobPage() noexcept { return knobs; }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title { {}, SYNOMBIE_PLUGIN_PRODUCT_NAME };
    juce::Label hint { {}, "M0 test tone: play MIDI notes. Only master volume changes the sound yet." };
    KnobPage knobs;
    juce::TooltipWindow tooltips { this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthEditor)
};

} // namespace synombie::ui
