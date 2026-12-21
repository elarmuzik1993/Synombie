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
    for (const auto& spec : schema::parameters())
        parameterValues.push_back (&rawParameter (state, spec.id));
    blockValues.assign (parameterValues.size(), 0.0);
}

double SynthProcessor::getTailLengthSeconds() const
{
    const auto* release = state.getRawParameterValue (params::idFor ("env1.release_ms").getParamID());
    // -80 dB is 80 / 60 of the release time, which is to -60 dB.
    return release != nullptr ? static_cast<double> (release->load()) / 1000.0 * 80.0 / 60.0 : 0.0;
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
    else if (message.isControllerOfType (1))
        voices.setModWheel (static_cast<float> (message.getControllerValue()) / 127.0f);
}

void SynthProcessor::renderVoices (juce::AudioBuffer<float>& buffer, const dsp::VoiceSettings& settings, int start,
                                   int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    const auto numChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);
    if (numChannels == 2)
    {
        voices.process (settings, buffer.getWritePointer (0, start), buffer.getWritePointer (1, start), numSamples);
        return;
    }
    if (numChannels < 1)
        return;

    // Mono: the voices render in stereo, in short pieces on the stack, and are summed at -6 dB.
    auto* out = buffer.getWritePointer (0, start);
    for (int done = 0; done < numSamples;)
    {
        constexpr int piece = 64;
        std::array<float, piece> left {}, right {};
        const auto n = juce::jmin (piece, numSamples - done);
        voices.process (settings, left.data(), right.data(), n);
        for (int i = 0; i < n; ++i)
            out[done + i] += 0.5f * (left[static_cast<size_t> (i)] + right[static_cast<size_t> (i)]);
        done += n;
    }
}

void SynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) noexcept
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();
    buffer.clear();

    // Every knob's target, read once for the block (R10, R34); the voices glide to them (R13).
    for (size_t i = 0; i < parameterValues.size(); ++i)
        blockValues[i] = static_cast<double> (parameterValues[i]->load (std::memory_order_relaxed));
    auto settings = voiceMapping.map (blockValues);

    // The newest mod routes, copied out so their object goes straight back to be freed (R21).
    if (auto* newest = routesHandOver.takeNewest())
    {
        routes = *newest;
        routesHandOver.retire (newest);
    }
    settings.routes = routes;

    // Split the block at each MIDI event, so notes start on their exact sample.
    int position = 0;

    for (const auto metadata : midi)
    {
        const auto eventPosition = juce::jlimit (0, numSamples, metadata.samplePosition);
        renderVoices (buffer, settings, position, eventPosition - position);
        handleMidi (metadata.getMessage());
        position = eventPosition;
    }

    renderVoices (buffer, settings, position, numSamples - position);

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
