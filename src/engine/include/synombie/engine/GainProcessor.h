#pragma once

#include "synombie/dsp/Gain.h"
#include "synombie/engine/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace synombie::engine
{

/** The headless processor. The plugin target subclasses it only to add an editor, so tests
    exercise exactly the audio path that ships. */
class GainProcessor : public juce::AudioProcessor
{
public:
    GainProcessor();
    ~GainProcessor() override = default;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void reset() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }

    const juce::String getName() const override { return SYNOMBIE_PLUGIN_PRODUCT_NAME; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

private:
    juce::AudioProcessorValueTreeState state;
    std::atomic<float>& gainDb; // owned by `state`; read lock-free on the audio thread
    dsp::Gain gain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GainProcessor)
};

} // namespace synombie::engine
