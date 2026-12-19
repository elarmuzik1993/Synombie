#pragma once

#include "synombie/dsp/Gain.h"
#include "synombie/dsp/SineVoices.h"
#include "synombie/engine/Parameters.h"
#include "synombie/engine/ProviderCall.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace synombie::engine
{

/** The headless instrument. The plugin target subclasses it only to add an editor, so tests
    exercise exactly the audio path that ships.

    M0 sound: polyphonic sines through the master volume. The real engine (RDD ENG-01 to
    ENG-08) replaces the voices in M1; the bus layout, MIDI handling and state stay. */
class SynthProcessor : public juce::AudioProcessor
{
public:
    SynthProcessor();
    ~SynthProcessor() override = default;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void reset() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    /** The audio thread (AUDIO-THREAD.md): never allocates, locks, waits or throws. */
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) noexcept override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }

    const juce::String getName() const override { return SYNOMBIE_PLUGIN_PRODUCT_NAME; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return dsp::SineVoices::defaultFadeSeconds; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** The M0 provider spike: one prompt to OpenRouter or Ollama, off the audio and message
        threads (RDD PRV-02, CHT-03). Message thread. */
    ProviderCall& getProviderCall() noexcept { return providerCall; }

private:
    void handleMidi (const juce::MidiMessage& message) noexcept;
    void renderVoices (juce::AudioBuffer<float>& buffer, int start, int numSamples) noexcept;

    juce::AudioProcessorValueTreeState state;
    std::atomic<float>& volumeDb; // owned by `state`; read lock-free on the audio thread
    static_assert (std::atomic<float>::is_always_lock_free, "AUDIO-THREAD.md R71");
    dsp::SineVoices voices;
    dsp::Gain volume;
    ProviderCall providerCall; // composition root: the concrete HTTPS client is built here

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthProcessor)
};

} // namespace synombie::engine
