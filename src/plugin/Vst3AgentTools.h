#pragma once

#include "synombie/engine/HostTools.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>
#include <memory>

namespace synombie::plugin
{

/** Offers engine::HostTools to VST3 hosts as an IAgentTools, beside the interfaces JUCE gives the plugin. */
class Vst3AgentTools final : public juce::VST3ClientExtensions
{
public:
    explicit Vst3AgentTools (std::shared_ptr<engine::HostTools> tools);
    ~Vst3AgentTools() override;

    /** JUCE asks here first when a host queries the component. */
    std::int32_t queryIAudioProcessor (const Steinberg::TUID iid, void** object) override;

private:
    class Interface;
    Interface* const offered; // counted: a host's reference may outlive this object

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Vst3AgentTools)
};

} // namespace synombie::plugin
