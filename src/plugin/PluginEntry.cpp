#include "Vst3AgentTools.h"
#include "synombie/ui/SynthEditor.h"

namespace
{

// The shipped processor: the engine's, plus the editor and the VST3 interface for agents. No audio code lives here.
class PluginProcessor final : public synombie::engine::SynthProcessor
{
public:
    PluginProcessor()
        : SynthProcessor (synombie::engine::sharedUserSettings(), synombie::engine::userTurnLog(),
                          synombie::engine::userTaste(), synombie::engine::KeyRing::shared(),
                          synombie::engine::McpHub::shared())
    {
    }

    juce::AudioProcessorEditor* createEditor() override { return new synombie::ui::SynthEditor (*this); }
    bool hasEditor() const override { return true; }
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &agentTools; }

private:
    synombie::plugin::Vst3AgentTools agentTools { getHostTools() };
};

} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
