#include "dspws/ui/GainEditor.h"

namespace
{

// The shipped processor: the engine's, plus the editor. No audio code lives here.
class PluginProcessor final : public dspws::engine::GainProcessor
{
public:
    juce::AudioProcessorEditor* createEditor() override { return new dspws::ui::GainEditor (*this); }
    bool hasEditor() const override { return true; }
};

} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
