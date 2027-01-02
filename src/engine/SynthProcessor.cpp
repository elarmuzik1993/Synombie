#include "synombie/engine/SynthProcessor.h"

#include "synombie/net/JuceHttpClient.h"
#include "synombie/schema/Schema.h"
#include "synombie/storage/SystemTrash.h"

#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <utility>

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

/** The key beside the preset's own in the state a DAW project keeps, which preset files never have. */
constexpr const char* instanceKey = "instance";

/** A name as one short line. */
juce::String cleanName (const juce::String& name)
{
    juce::String line;
    for (auto c = name.getCharPointer(); ! c.isEmpty(); ++c)
        line << (*c < 0x20 || *c == 0x7f ? juce::String (" ") : juce::String::charToString (*c));
    return line.trim().substring (0, 64).trim();
}

/** The name this object holds, or nothing. */
juce::String nameIn (const nlohmann::json& object)
{
    if (object.is_object())
        if (const auto name = object.find ("name"); name != object.end() && name->is_string())
            return cleanName (juce::String::fromUTF8 (name->get<std::string>().c_str()));
    return {};
}
} // namespace

SynthProcessor::SynthProcessor (std::shared_ptr<storage::UserSettings> userSettings,
                                std::shared_ptr<agent::ITurnLog> turnLog,
                                std::shared_ptr<const storage::TasteMemory> taste, std::shared_ptr<KeyRing> keys,
                                std::shared_ptr<McpHub> mcpHub)
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      choices (std::move (userSettings)),
      state (*this, nullptr, "State", params::createLayout()),
      volumeDb (rawParameter (state, schema::ids::masterVolumeDb)),
      chat (patchBinding, std::make_unique<net::JuceHttpClient>(),
            storage::PresetLibrary (storage::PresetLibrary::defaultFolder(), storage::systemTrash()), choices,
            std::move (turnLog), storage::IoWorker::shared(), std::move (taste), std::move (keys)),
      hub (std::move (mcpHub))
{
    for (const auto& spec : schema::parameters())
        parameterValues.push_back (&rawParameter (state, spec.id));
    blockValues.assign (parameterValues.size(), 0.0);
    hubId = hub->join (mcpTools, [this] { return describe(); });
}

double SynthProcessor::getTailLengthSeconds() const
{
    const auto value = [this] (std::string_view id)
    {
        const auto* parameter = state.getRawParameterValue (params::idFor (id).getParamID());
        return parameter != nullptr ? static_cast<double> (parameter->load()) : 0.0;
    };

    // -80 dB is 80 / 60 of the release time, which is to -60 dB.
    auto seconds = value ("env1.release_ms") / 1000.0 * 80.0 / 60.0;
    if (value ("fx.delay_mix") > 0.0)
    {
        const auto feedback = juce::jlimit (0.0, dsp::maxDelayFeedback, value ("fx.delay_feedback"));
        const auto repeats = feedback > 1.0e-4 ? 1.0 + std::ceil (std::log (1.0e-4) / std::log (feedback)) : 1.0;
        seconds += repeats * value ("fx.delay_ms") / 1000.0;
    }
    if (value ("fx.reverb_mix") > 0.0)
    {
        const auto ringMs = dsp::Reverb::ringMs ({ value ("fx.reverb_decay_ms"), value ("fx.reverb_size") });
        seconds += (dsp::Reverb::preDelayMs + ringMs * 80.0 / 60.0) / 1000.0;
    }
    return seconds;
}

SynthProcessor::~SynthProcessor()
{
    closing.emplace();  // no timer or posted call runs while the members go
    hub->leave (hubId); // no agent's call is in this instance from here on
}

McpHub::Description SynthProcessor::describe() const
{
    const auto patchName = cleanName (juce::String::fromUTF8 (patch::nameOf (patchBinding.patch().state()).c_str()));
    const auto& name = typedName.isNotEmpty() ? typedName : trackName.isNotEmpty() ? trackName : patchName;
    return { name.isNotEmpty() ? name.toStdString() : std::string (SYNOMBIE_PLUGIN_PRODUCT_NAME),
             patchName.toStdString() };
}

std::string SynthProcessor::getInstanceName()
{
    return hub->nameFor (hubId, describe().name);
}

std::string SynthProcessor::getSoundName() const
{
    return describe().patch;
}

void SynthProcessor::renameSound (const juce::String& name)
{
    const auto clean = cleanName (name).toStdString();
    if (clean == getSoundName())
        return;
    patchBinding.edit (
        [&clean] (patch::Patch& p)
        {
            p.setName (clean.empty() ? std::string (patch::unnamed) : clean);
            return true;
        });
}

void SynthProcessor::renameInstance (const juce::String& name)
{
    const auto clean = cleanName (name);
    if (clean == typedName)
        return;
    typedName = clean;
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails {}.withNonParameterStateChanged (true));
}

void SynthProcessor::updateTrackProperties (const TrackProperties& properties)
{
    if (properties.name.has_value()) // a host may tell of the colour alone
        trackName = cleanName (*properties.name);
}

void SynthProcessor::prepareToPlay (double sampleRate, int)
{
    path.prepare (sampleRate);
    volume.prepare (sampleRate);
    limiter.prepare (sampleRate);
    reset();
}

void SynthProcessor::releaseResources() {}

void SynthProcessor::reset()
{
    path.reset();
    songPlays = false;
    volume.setGainDecibels (volumeDb.load (std::memory_order_relaxed));
    volume.reset();
    limiter.reset();
}

bool SynthProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.getMainInputChannelSet().isDisabled())
        return false;

    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void SynthProcessor::readSong() noexcept
{
    // What the host leaves out stays as it was last told: a stopped song keeps its tempo.
    const auto* head = getPlayHead();
    const auto position = head != nullptr ? head->getPosition() : juce::nullopt;
    const auto plays = position && position->getIsPlaying();
    songStarted = plays && ! songPlays;
    songPlays = plays;
    songBeats.reset();
    if (! position)
        return;
    if (const auto beats = position->getPpqPosition(); plays && beats)
        songBeats = *beats;

    auto tempo = songTempo.get();
    if (const auto bpm = position->getBpm(); bpm && std::isfinite (*bpm) && *bpm > 0.0)
        tempo.bpm = juce::jlimit (1.0, 1000.0, *bpm);
    if (const auto signature = position->getTimeSignature();
        signature && signature->numerator > 0 && signature->denominator > 0)
        tempo.beatsPerBar = 4.0 * signature->numerator / signature->denominator;
    songTempo.set (tempo);
}

void SynthProcessor::placeFreeLfos() noexcept
{
    const auto tempo = songTempo.get();
    for (std::size_t i = 0; i < dsp::numLfos; ++i)
    {
        const auto cycles =
            songBeats ? voiceMapping.songCycles (blockValues, i, *songBeats, tempo) : std::optional<double>();
        if (cycles)
            path.voices().placeFreeLfo (i, *cycles);
        else if (songStarted) // no place in the song: at least each run through it is the same
            path.voices().placeFreeLfo (i, 0.0);
    }
}

void SynthProcessor::handleMidi (const juce::MidiMessage& message) noexcept
{
    auto& voices = path.voices();
    if (message.isNoteOn())
        voices.noteOn (message.getNoteNumber(), message.getFloatVelocity());
    else if (message.isNoteOff())
        voices.noteOff (message.getNoteNumber());
    else if (message.isAllNotesOff() || message.isAllSoundOff())
        voices.allNotesOff();
    else if (message.isControllerOfType (1))
        voices.setModWheel (static_cast<float> (message.getControllerValue()) / 127.0f);
    else if (message.isSustainPedalOn() || message.isSustainPedalOff())
        voices.setSustainPedal (message.isSustainPedalOn());
    else if (message.isPitchWheel())
    {
        // 0 to 16383 around 8192: one step more below than above, so each side has its own scale.
        const auto moved = message.getPitchWheelValue() - 8192;
        voices.setPitchBend (moved / (moved < 0 ? 8192.0 : 8191.0));
    }
}

void SynthProcessor::renderSound (juce::AudioBuffer<float>& buffer, const dsp::VoiceSettings& settings,
                                  const dsp::EffectSettings& effects, int start, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    const auto numChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);
    if (numChannels == 2)
    {
        path.process (settings, effects, buffer.getWritePointer (0, start), buffer.getWritePointer (1, start),
                      numSamples);
        return;
    }
    if (numChannels < 1)
        return;

    // Mono: the sound renders in stereo, in short pieces on the stack, and is summed at -6 dB.
    auto* out = buffer.getWritePointer (0, start);
    for (int done = 0; done < numSamples;)
    {
        constexpr int piece = 64;
        std::array<float, piece> left {}, right {};
        const auto n = juce::jmin (piece, numSamples - done);
        path.process (settings, effects, left.data(), right.data(), n);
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
    readSong();
    auto settings = voiceMapping.map (blockValues, songTempo.get());
    const auto effects = voiceMapping.mapEffects (blockValues);

    // The newest mod routes and drawn shapes, copied out so their object goes straight back to be freed (R21).
    if (auto* newest = modulationHandOver.takeNewest())
    {
        modulation = *newest;
        modulationHandOver.retire (newest);
    }
    settings.routes = modulation.routes;
    settings.curves = modulation.curves;
    placeFreeLfos();

    // Split the block at each MIDI event, so notes start on their exact sample.
    int position = 0;

    for (const auto metadata : midi)
    {
        const auto eventPosition = juce::jlimit (0, numSamples, metadata.samplePosition);
        renderSound (buffer, settings, effects, position, eventPosition - position);
        if (metadata.numBytes <= 3) // a SysEx means nothing here, and JUCE would malloc to copy it (R01)
            handleMidi (metadata.getMessage());
        position = eventPosition;
    }

    renderSound (buffer, settings, effects, position, numSamples - position);

    volume.setGainDecibels (volumeDb.load (std::memory_order_relaxed));
    const auto channels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels(), 2);
    volume.process (buffer.getArrayOfWritePointers(), channels, numSamples);
    if (channels > 0)
        limiter.process (buffer.getWritePointer (0), channels > 1 ? buffer.getWritePointer (1) : nullptr, numSamples);
}

void SynthProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const HostCallLock lock;
    auto preset = patchBinding.toPresetJson();
    if (typedName.isNotEmpty())
    {
        auto project = nlohmann::json::parse (preset);
        project[instanceKey] = { { "name", typedName.toStdString() } };
        preset = project.dump();
    }
    destData.replaceAll (preset.data(), preset.size());
}

void SynthProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    const HostCallLock lock;
    const std::string_view text (static_cast<const char*> (data), static_cast<size_t> (sizeInBytes));
    if (text.front() == '{')
    {
        if (patchBinding.loadPresetJson (text).ok()) // a refused preset changes nothing
        {
            const auto project = nlohmann::json::parse (text, nullptr, false);
            const auto instance = project.find (instanceKey);
            typedName = instance != project.end() ? nameIn (*instance) : juce::String();
        }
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
