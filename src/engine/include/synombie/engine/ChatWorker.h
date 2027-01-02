#pragma once

#include "synombie/agent/ChatSession.h"
#include "synombie/agent/ITurnLog.h"
#include "synombie/engine/History.h"
#include "synombie/engine/KeyRing.h"
#include "synombie/engine/PatchBinding.h"
#include "synombie/engine/ResultSaver.h"
#include "synombie/engine/ToolRunner.h"
#include "synombie/patch/Diff.h"
#include "synombie/storage/IoWorker.h"
#include "synombie/storage/TasteMemory.h"
#include "synombie/storage/UserSettings.h"

#include <juce_events/juce_events.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

namespace synombie::engine
{

/** What loading a preset from the library came to. */
struct LoadedFromLibrary
{
    std::string error; // one plain sentence; when set, the patch is unchanged
    std::vector<std::string> warnings;
};

/** One instance's chat (CHT-02 to CHT-05): runs each turn on a thread of its own, its tools on this
    instance, and hands the reply to the message thread. Never blocks the message or audio thread.

    A turn's changes are heard at once and wait for accept() or reject() (PAT-05). A new prompt accepts
    what is still waiting, as "darker still" builds on it; it stays one undo step of its own.

    Everything here is called on the message thread. The destructor cancels a turn in progress and
    waits for its thread; its reply is dropped. */
class ChatWorker final : private juce::Timer
{
public:
    /** How a turn ended, for the chat panel. */
    struct Reply
    {
        bool ok = false;                    // the model finished; otherwise `note` says what stopped it
        juce::String text;                  // the model's words, may be empty
        juce::String note;                  // one plain sentence, empty when ok (CHT-05)
        std::vector<patch::Change> changes; // for the diff card (PAT-04); empty: nothing to decide
        juce::StringArray liked, disliked;  // sounds of the user's the model was told of (SND-05)
    };

    /** A message and what came of it, for the chat panel. */
    struct Turn
    {
        enum class State
        {
            running,
            done, // it left nothing to decide
            undecided,
            accepted,
            rejected,
            undone // accepted, then taken back
        };
        juce::String prompt;
        Reply reply; // empty while it runs
        State state = State::running;
        std::uint64_t result = 0; // its History entry; 0 when it changed nothing
    };

    /** Where the last message went, as the user typed it. Empty before the first. */
    struct Provider
    {
        juce::String presetId, baseUrl, model;
    };

    using Done = std::function<void (const Reply&)>;

    ChatWorker (PatchBinding& patchBinding, std::unique_ptr<agent::IHttpClient> client,
                storage::PresetLibrary presets = storage::PresetLibrary (storage::PresetLibrary::defaultFolder()),
                std::shared_ptr<storage::UserSettings> userSettings = std::make_shared<storage::UserSettings>(),
                std::shared_ptr<agent::ITurnLog> turnLog = nullptr, // without one, no turn is logged
                std::shared_ptr<storage::IoWorker> ioWorker = std::make_shared<storage::IoWorker>(),
                std::shared_ptr<const storage::TasteMemory> tasteMemory = nullptr, // without one, none is used
                std::shared_ptr<KeyRing> keyRing = std::make_shared<KeyRing>());   // the environment's keys only
    ~ChatWorker() override;

    /** Whether the user has the chat on (CHT-06), one choice for every instance. While it is off,
        send() refuses. */
    bool isOn() const noexcept { return settings->isChatOn(); }

    /** Switches it for every instance; each follows within a timer tick. Off cancels a turn in progress
        and puts the patch back; changes that wait are accepted, for nothing is left to decide them with.
        The conversation is kept. False when the choice could not be saved for next time. */
    bool setOn (bool on);

    /** Starts a turn; `done` runs later on the message thread. False, and nothing sent, while a turn is
        running, when the chat is off or when the preset id is unknown. */
    bool send (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model,
               const juce::String& prompt, Done done);

    bool isBusy() const noexcept { return busy.load(); }

    /** Ends the turn as soon as it can; its reply still comes, with what it had changed so far. */
    void cancel();

    /** Whether the last turn's changes wait for the user. */
    bool isUndecided() const noexcept;

    /** What accept() would keep and reject() take back now: the last turn's changes, less the knobs the
        user has moved since (PAT-06). Empty when nothing waits. */
    std::vector<patch::Change> waiting() const;

    /** Keeps the last turn's changes as one undo step, or puts the patch back as it was before the
        turn. Do nothing while a turn is running or when nothing waits. */
    void accept() { decide (true, By::user); }
    void reject() { decide (false, By::user); }

    /** Whether undo() would do something: a turn of this chat was accepted or a result loaded, nothing
        runs or waits, and the patch's newest undo step is still that one's. An agent's edit, or a route edited by hand
        since, hides it: undoing would take those too. A knob moved since does not, it stays (PAT-06). */
    bool canUndo() const noexcept;

    /** Takes back the newest accepted turn (PAT-05) or load; call again for the one before it. */
    void undo();

    /** The name of the sound that plays, empty when it has none. */
    std::string soundName() const { return patch::nameOf (binding.patch().state()); }

    /** Every sound the chat made, kept when a new chat starts (LIB-01). */
    const History& getHistory() const noexcept { return history; }

    /** Puts a result back exactly as it was, as one undo step (LIB-02); with the chat off too. What
        waits is accepted first, as by a new prompt. False while a turn runs or for an entry that is gone. */
    bool loadResult (std::uint64_t id);

    /** Saves a result to the library (LIB-03) on the I/O worker; `done` runs later on the message thread,
        unless this chat is gone by then: the save itself is always finished. Any time, also while a turn
        runs. False for an entry that is gone, saved already or on its way. */
    bool saveResult (std::uint64_t id, std::function<void (const SavedResult&)> done);

    /** Saves what is heard now to the library under the user's own name for it (LIB-09), whoever made it, also with
        the chat off or a turn running. Not an edit, and decides nothing that waits. The current result is saved as
        saveResult() does. `done` hears what came of it, as saveResult()'s does. */
    void saveSound (PresetLabel label, std::function<void (const SavedResult&)> done);

    /** The result whose sound plays now, with the user's own tweaks if any: what a thumb up or down is about.
        None while a turn runs, or once an agent, a preset or a project has changed the sound. */
    std::optional<std::uint64_t> currentResult() const noexcept;

    /** The user's thumb up or down for a result, with why if they say (SND-04); `none` takes it back. It
        reaches a preset saved from it too. Does nothing for an entry that is gone. */
    void rate (std::uint64_t id, History::Rating rating, const juce::String& note = {});

    /** The API keys its turns use, shared with other instances. */
    KeyRing& getKeys() const noexcept { return *keys; }

    /** Whether prompts go with what is remembered of the user's taste (SND-05). */
    bool usesTaste() const noexcept { return taste != nullptr; }

    /** Starts learning the user's taste afresh; `done` hears later, on the message thread, whether it could be
        written down. Presets and logs stay. Does nothing without a taste memory. */
    void forgetTaste (std::function<void (bool)> done);

    /** Reads what the library holds (LIB-04) on the I/O worker; `done` runs later on the message thread, as
        saveResult()'s does. */
    using Presets = std::vector<storage::PresetLibrary::Entry>;
    void listPresets (std::function<void (const Presets&)> done);

    /** Loads one of them (LIB-08): read on the I/O worker, then put in place as loadResult() does, with the
        chat off too. Refused when a turn is running by then. */
    void loadPreset (const storage::PresetLibrary::Entry& preset, std::function<void (const LoadedFromLibrary&)> done);

    /** Moves one of them to the system's trash (LIB-10) on the I/O worker; `done` hears why not, or nothing when it
        is there, on the message thread, as saveResult()'s does. Not an edit: the sound that plays stays. */
    void deletePreset (const storage::PresetLibrary::Entry& preset, std::function<void (const std::string&)> done);

    /** Looks on the I/O worker whether the presets History was saved as are still there, for another window or the
        user may have deleted them: an entry whose preset is gone counts as unsaved again. Then `done`, on the
        message thread; at once when nothing was saved. */
    void checkSaved (std::function<void()> done);

    /** This chat's messages, oldest first. Kept here, so that an editor closed and opened again shows
        them; getRevision() moves whenever they change. */
    const std::vector<Turn>& turns() const noexcept { return transcript; }
    int getRevision() const noexcept { return revision; }
    const Provider& lastProvider() const noexcept { return provider; }

    /** Forgets the conversation; what waits is accepted. False while a turn is running. */
    bool startNewChat();

private:
    /** The turn's way to the synth, called on its thread. */
    class Host final : public agent::IToolHost
    {
    public:
        explicit Host (ToolRunner& toolRunner)
            : runner (toolRunner)
        {
        }
        void beginTurn (std::string_view label) override;
        tools::ToolResult call (const tools::Tool& tool, const nlohmann::json& args) override;
        std::string changes() override;
        void rejectTurn() override;

    private:
        ToolRunner& runner;
    };

    class Clock final : public agent::IClock
    {
    public:
        std::chrono::milliseconds now() const override;
    };

    void timerCallback() override { followSwitch(); }
    void followSwitch();

    /** Who decided: only the user's own decision says what they think of the sound. */
    enum class By
    {
        user,
        program // the next prompt, a load, a new chat or the chat's switch did it for them
    };
    void decide (bool accepted, By by);

    /** Logs what the user did with a result; for all but tweaks, and what is not a verdict, sets whether they
        like it and brings a preset saved from it up to date. */
    void noteTaste (History::Entry& entry, agent::TasteSignal::Kind kind, const juce::String& detail = {});
    void updateSaved (const History::Entry& entry);

    /** Keeps what the user changed by hand in the current result, before the sound changes or is saved. */
    void noteTweaks();

    /** The same, those it had before forgotten: the user may have taken them back. */
    void noteTweaksAfresh (History::Entry& current);

    /** Has the I/O worker save a copy of an entry. With `id` that History entry, if it is not saved yet, then counts
        as saved, and as liked. */
    void writeToLibrary (std::optional<std::uint64_t> id, History::Entry copy, std::optional<PresetLabel> label,
                         std::function<void (const SavedResult&)> done);

    Reply finish();

    /** The undo step of an accepted turn or a load, and what the patch had then that knobs do not show. */
    struct OwnStep
    {
        std::uint64_t step = 0;
        std::optional<std::size_t> turn; // in the transcript; none for a load
        std::string loaded;              // a load's: the sound, as ChatSession::loaded() takes it
        std::vector<patch::ModRoute> mods;
        decltype (patch::PatchState::wavetableScripts) scripts;
        decltype (patch::PatchState::lfoPoints) shapes;
    };

    /** Remembers the undo step made since `before`, if there is one, so that undo() can take it back. */
    bool rememberStep (std::optional<std::uint64_t> before, std::optional<std::size_t> turn, std::string loaded);

    /** Puts a whole sound in place as one undo step, what waits accepted first, and tells the model.
        False when that sound was playing already. */
    bool replacePatch (const std::string& label, const std::string& sound, const patch::PatchState& state);

    /** The result last heard, and how to tell that nobody else has edited the patch since. */
    struct Playing
    {
        std::uint64_t id = 0;
        bool waiting = false;              // for the user's decision, in its open transaction
        std::optional<std::uint64_t> step; // else the patch's newest undo step at the time
    };

    /** Hands the last turn to the log with what came of it; does nothing when it is there already. */
    void logTurn (agent::TurnOutcome outcome);

    PatchBinding& binding;
    std::unique_ptr<agent::IHttpClient> http;
    std::shared_ptr<storage::UserSettings> settings;
    std::shared_ptr<agent::ITurnLog> log;
    const std::shared_ptr<storage::IoWorker> disk;
    const storage::PresetLibrary library;
    const std::shared_ptr<const storage::TasteMemory> taste; // read on the turn's thread, written on the disk's
    const std::shared_ptr<KeyRing> keys;                     // asked on the turn's thread
    ToolRunner runner;
    Host host { runner };
    Clock clock;
    agent::ChatSession session;    // the turn's thread while busy, the message thread otherwise
    std::vector<Turn> transcript;  // this and the next five: the message thread's
    std::vector<OwnStep> ownSteps; // oldest first
    History history;
    std::optional<Playing> playing;
    Provider provider;
    int revision = 0;
    const std::string instanceId;
    std::string sessionId;                     // the message thread's, as the next: new with each chat
    std::optional<agent::TurnRecord> unlogged; // the last turn, until it is decided (EVL-01)
    agent::TurnResult lastResult;              // the turn's thread writes it, then the message thread reads it
    agent::TasteBrief lastTaste;               // likewise: what went with the prompt
    bool dropTurn = false;                     // the message thread's: the chat went off during this turn
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::atomic<bool> cancelled { false };
    std::atomic<bool> busy { false };
    std::thread worker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChatWorker)
};

} // namespace synombie::engine
