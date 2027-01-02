#pragma once

#include "synombie/dsp/Gain.h"
#include "synombie/dsp/Limiter.h"
#include "synombie/dsp/RealTime.h"
#include "synombie/dsp/SignalPath.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/HostCallLock.h"
#include "synombie/engine/McpHub.h"
#include "synombie/engine/McpTools.h"
#include "synombie/engine/Parameters.h"
#include "synombie/engine/PatchBinding.h"
#include "synombie/net/McpServer.h"
#include "synombie/render/VoiceMapping.h"
#include "synombie/storage/TurnLog.h"
#include "synombie/storage/UserSettings.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <optional>
#include <vector>

namespace synombie::engine
{

/** The user's settings, one object for every instance in the process (CHT-06). */
inline std::shared_ptr<storage::UserSettings> sharedUserSettings()
{
    return storage::UserSettings::shared();
}

/** The user's turn log (EVL-01), written by the one I/O worker of the process. */
inline std::shared_ptr<agent::ITurnLog> userTurnLog()
{
    return std::make_shared<storage::TurnLog> (storage::TurnLog::defaultFolder(), storage::IoWorker::shared());
}

/** What the user's own library and logs say of their taste (SND-05). */
inline std::shared_ptr<const storage::TasteMemory> userTaste()
{
    return std::make_shared<const storage::TasteMemory> (storage::PresetLibrary::defaultFolder(),
                                                         storage::TurnLog::defaultFolder());
}

/** The headless instrument. The plugin target subclasses it only to add an editor, so tests
    exercise exactly the audio path that ships.

    Sound: the signal path (the voices, drive, delay and reverb, RDD ENG-01 to
    ENG-06, ENG-15) through the master volume and the output limiter (ENG-16). */
class SynthProcessor : public juce::AudioProcessor
{
public:
    /** The plugin passes sharedUserSettings(), userTurnLog(), userTaste(), KeyRing::shared() and McpHub::shared();
       without them the user's own files and keychain are never touched. */
    explicit SynthProcessor (
        std::shared_ptr<storage::UserSettings> userSettings = std::make_shared<storage::UserSettings>(),
        std::shared_ptr<agent::ITurnLog> turnLog = nullptr, std::shared_ptr<const storage::TasteMemory> taste = nullptr,
        std::shared_ptr<KeyRing> keys = std::make_shared<KeyRing>(),
        std::shared_ptr<McpHub> mcpHub = std::make_shared<McpHub>());
    ~SynthProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void reset() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    /** The audio thread (AUDIO-THREAD.md): never allocates, locks, waits or throws. */
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) noexcept SYNOMBIE_NONBLOCKING override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }

    const juce::String getName() const override { return SYNOMBIE_PLUGIN_PRODUCT_NAME; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    /** The amp envelope's release to -80 dB, then the delay's repeats and the reverb to
        the same level. */
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    /** The patch as preset JSON (HST-03, SCH-04), so a DAW project keeps routes and scripts too.
        Message thread, as the patch model is. */
    void getStateInformation (juce::MemoryBlock& destData) override;

    /** Reads preset JSON, or the parameter XML that M0 builds saved. Anything else is ignored. */
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** The patch model and its host parameters (TDD "Patch model"). Message thread. */
    PatchBinding& getPatchBinding() noexcept { return patchBinding; }

    /** The built-in chat: turns that change this instance's patch (RDD CHT-02 to CHT-05). Message
        thread. */
    ChatWorker& getChat() noexcept { return chat; }

    /** The user's choices, for the editor's size. Message thread. */
    storage::UserSettings& getUserSettings() noexcept { return *choices; }

    /** The local MCP endpoint this instance shares with every other in the process (RDD MCP-01, MCP-03, MCP-06). */
    McpHub& getMcpHub() noexcept { return *hub; }

    /** What agents call this instance, as its Connect panel says (HST-04): the name the user typed, else the DAW's
        track name, else the patch's, else the product's; numbered when another has it. Message thread. */
    std::string getInstanceName();

    /** The sound's own name (SND-06), as one short line; empty when it has none. Message thread. */
    std::string getSoundName() const;

    /** The user's name for the sound, kept in the patch; an empty one takes its name away. No undo step: Undo and
        Reject bring the earlier name back with the earlier sound. Message thread. */
    void renameSound (const juce::String& name);

    /** The user's own name for this instance, kept with the DAW project and not in the patch; an empty one gives the
        choice back. Message thread. */
    void renameInstance (const juce::String& name);

    /** The user is at this instance's window, which agents are told of. Message thread. */
    void windowUsed() { hub->windowUsed (hubId); }

    /** The host's name for the track. Message thread. */
    void updateTrackProperties (const TrackProperties& properties) override;

private:
    McpHub::Description describe() const;
    void readSong() noexcept;
    void placeFreeLfos() noexcept;
    void handleMidi (const juce::MidiMessage& message) noexcept;
    void renderSound (juce::AudioBuffer<float>& buffer, const dsp::VoiceSettings& settings,
                      const dsp::EffectSettings& effects, int start, int numSamples) noexcept;

    std::optional<HostCallLock> closing; // taken by the destructor; first, so held until every member is gone
    std::shared_ptr<storage::UserSettings> choices; // the user's, shared with the chat
    juce::AudioProcessorValueTreeState state;
    std::atomic<float>& volumeDb; // owned by `state`; read lock-free on the audio thread
    static_assert (std::atomic<float>::is_always_lock_free, "AUDIO-THREAD.md R71");
    std::vector<std::atomic<float>*> parameterValues; // every schema row's atomic, in schema order
    std::vector<double> blockValues;                  // their values, read once per block (R10)
    render::VoiceMapping voiceMapping;
    dsp::SignalPath path;
    dsp::Gain volume;
    dsp::Limiter limiter;
    ModulationHandOver modulationHandOver;       // patchBinding publishes, processBlock takes
    dsp::VoiceModulation modulation;             // the audio thread's copy of the newest
    SongTempo songTempo;                         // processBlock keeps it up to date
    std::optional<double> songBeats;             // where a playing song is, when the host says (audio thread)
    bool songPlays = false, songStarted = false; // now, and since this block (audio thread)
    PatchBinding patchBinding { state, modulationHandOver, songTempo }; // after `state`, whose parameters it holds
    ChatWorker chat;                   // composition root: its HTTPS client is built here
    juce::String typedName, trackName; // message thread
    McpTools mcpTools { patchBinding };
    std::shared_ptr<McpHub> hub;
    std::string hubId; // from the constructor's end to the destructor's start

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthProcessor)
};

} // namespace synombie::engine
