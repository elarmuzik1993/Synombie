#include "synombie/engine/SynthProcessor.h"

#include "synombie/net/JuceHttpClient.h"
#include "synombie/schema/Schema.h"

#include <array>

namespace synombie::engine
{

namespace
{
std::atomic<float>& rawParameter (juce::AudioProcessorValueTreeState& state, std::string_view schemaId)
{
    auto* value = state.getRawParameterValue (params::idFor (schemaId).getParamID());
    jassert (value != nullptr);
    return *value;
}
} // namespace

SynthProcessor::SynthProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "State", params::createLayout()),
      volumeDb (rawParameter (state, schema::ids::masterVolumeDb)),
      providerCall (std::make_unique<net::JuceHttpClient>())
{
}

SynthProcessor::~SynthProcessor()
{
    stopMcp();
}

bool SynthProcessor::startMcp()
{
    if (mcpServer.isRunning())
        return true;

    // NFR-07: a random 32-byte token; an agent's setup keeps working across runs when the user
    // sets SYNOMBIE_MCP_TOKEN (M0; the Connect panel of M3 keeps one per install).
    const auto fromEnvironment = juce::SystemStats::getEnvironmentVariable ("SYNOMBIE_MCP_TOKEN", {}).trim();
    mcpToken = fromEnvironment.length() >= 16 ? fromEnvironment : juce::String (net::McpServer::makeToken());
    return mcpServer.start (mcpToken.toStdString());
}

void SynthProcessor::stopMcp()
{
    mcpTools.shutdown(); // a call waiting for the message thread returns now, so the worker can stop
    mcpServer.stop();
    mcpTools.resume();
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
    const auto preset = patchBinding.toPresetJson();
    destData.replaceAll (preset.data(), preset.size());
}

void SynthProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    const std::string_view text (static_cast<const char*> (data), static_cast<size_t> (sizeInBytes));
    if (text.front() == '{')
    {
        patchBinding.loadPresetJson (text); // a refused preset changes nothing
        return;
    }

    if (auto xml = getXmlFromBinary (data, sizeInBytes)) // saved by an M0 build
        if (xml->hasTagName (state.state.getType()))
        {
            state.replaceState (juce::ValueTree::fromXml (*xml));
            patchBinding.pullFromHost();
        }
}

} // namespace synombie::engine
