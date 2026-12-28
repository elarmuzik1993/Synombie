#include "synombie/ui/SynthEditor.h"

namespace
{

// The shipped processor: the engine's, plus the editor. No audio code lives here.
class PluginProcessor final : public synombie::engine::SynthProcessor
{
public:
    PluginProcessor()
        : SynthProcessor (synombie::engine::sharedUserSettings(), synombie::engine::userTurnLog(),
                          synombie::engine::userTaste(), synombie::engine::KeyRing::shared(),
                          synombie::engine::sharedMcpToken())
    {
    }

    juce::AudioProcessorEditor* createEditor() override { return new synombie::ui::SynthEditor (*this); }
    bool hasEditor() const override { return true; }
};

} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
