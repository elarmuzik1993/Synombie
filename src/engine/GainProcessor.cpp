#include "synombie/engine/GainProcessor.h"

namespace synombie::engine
{

juce::AudioProcessorValueTreeState::ParameterLayout params::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        gain, "Gain", juce::NormalisableRange<float> { gainMinDb, gainMaxDb, 0.01f }, gainDefaultDb,
        juce::AudioParameterFloatAttributes {}.withLabel ("dB")));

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

GainProcessor::GainProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "State", params::createLayout()),
      gainDb (rawParameter (state, params::gain))
{
}

void GainProcessor::prepareToPlay (double sampleRate, int)
{
    gain.prepare (sampleRate);
    gain.setGainDecibels (gainDb.load (std::memory_order_relaxed));
    gain.reset();
}

void GainProcessor::releaseResources() {}

void GainProcessor::reset()
{
    gain.setGainDecibels (gainDb.load (std::memory_order_relaxed));
    gain.reset();
}

bool GainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == out;
}

void GainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numIn = getTotalNumInputChannels();
    const auto numOut = getTotalNumOutputChannels();
    const auto numSamples = buffer.getNumSamples();

    // Outputs with no matching input may hold garbage: clear them.
    for (auto ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    gain.setGainDecibels (gainDb.load (std::memory_order_relaxed));
    gain.process (buffer.getArrayOfWritePointers(), juce::jmin (numIn, buffer.getNumChannels()), numSamples);
}

void GainProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void GainProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

} // namespace synombie::engine
