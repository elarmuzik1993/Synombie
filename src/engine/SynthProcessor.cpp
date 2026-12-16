#include "synombie/engine/SynthProcessor.h"

#include <array>

namespace synombie::engine
{

juce::AudioProcessorValueTreeState::ParameterLayout params::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        masterVolume, "Master volume", juce::NormalisableRange<float> { masterVolumeMinDb, masterVolumeMaxDb, 0.01f },
        masterVolumeDefaultDb, juce::AudioParameterFloatAttributes {}.withLabel ("dB")));

    return layout;
}

namespace
{
std::atomic<float>& rawParameter (juce::AudioProcessorValueTreeState& state, const juce::ParameterID& id)
{
    auto* value = state.getRawParameterValue (id.getParamID());
    jassert (value != nullptr);
    return *value;
}
} // namespace

SynthProcessor::SynthProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "State", params::createLayout()),
      volumeDb (rawParameter (state, params::masterVolume))
{
}

void SynthProcessor::prepareToPlay (double sampleRate, int)
{
    voices.prepare (sampleRate);
    volume.prepare (sampleRate);
    reset();
}

void SynthProcessor::releaseResources() {}

void SynthProcessor::reset()
{
    voices.reset();
    volume.setGainDecibels (volumeDb.load (std::memory_order_relaxed));
    volume.reset();
}

bool SynthProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.getMainInputChannelSet().isDisabled())
        return false;

    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void SynthProcessor::handleMidi (const juce::MidiMessage& message) noexcept
{
    if (message.isNoteOn())
        voices.noteOn (message.getNoteNumber(), message.getFloatVelocity());
    else if (message.isNoteOff())
        voices.noteOff (message.getNoteNumber());
    else if (message.isAllNotesOff() || message.isAllSoundOff())
        voices.allNotesOff();
}

void SynthProcessor::renderVoices (juce::AudioBuffer<float>& buffer, int start, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    std::array<float*, 2> channels {};
    const auto numChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);

    for (int ch = 0; ch < numChannels; ++ch)
        channels[static_cast<size_t> (ch)] = buffer.getWritePointer (ch, start);

    voices.process (channels.data(), numChannels, numSamples);
}

void SynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) noexcept
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    buffer.clear();

    // Split the block at each MIDI event, so notes start on their exact sample.
    int position = 0;

    for (const auto metadata : midi)
    {
        const auto eventPosition = juce::jlimit (0, numSamples, metadata.samplePosition);
        renderVoices (buffer, position, eventPosition - position);
        handleMidi (metadata.getMessage());
        position = eventPosition;
    }

    renderVoices (buffer, position, numSamples - position);

    volume.setGainDecibels (volumeDb.load (std::memory_order_relaxed));
    volume.process (buffer.getArrayOfWritePointers(), juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels()),
                    numSamples);
}

void SynthProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SynthProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

} // namespace synombie::engine
