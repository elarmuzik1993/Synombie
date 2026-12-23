#pragma once

#include "synombie/agent/ChatSession.h"
#include "synombie/engine/PatchBinding.h"
#include "synombie/engine/ToolRunner.h"
#include "synombie/patch/Diff.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace synombie::engine
{

/** One instance's chat (CHT-02 to CHT-05): runs each turn on a thread of its own, its tools on this
    instance, and hands the reply to the message thread. Never blocks the message or audio thread.

    A turn's changes are heard at once and wait for accept() or reject() (PAT-05). A new prompt accepts
    what is still waiting, as "darker still" builds on it; it stays one undo step of its own.

    Everything here is called on the message thread. The destructor cancels a turn in progress and
    waits for its thread; its reply is dropped. */
class ChatWorker
{
public:
    /** How a turn ended, for the chat panel. */
    struct Reply
    {
        bool ok = false;                    // the model finished; otherwise `note` says what stopped it
        juce::String text;                  // the model's words, may be empty
        juce::String note;                  // one plain sentence, empty when ok (CHT-05)
        std::vector<patch::Change> changes; // for the diff card (PAT-04); empty: nothing to decide
    };
    using Done = std::function<void (const Reply&)>;

    ChatWorker (PatchBinding& patchBinding, std::unique_ptr<agent::IHttpClient> client,
                storage::PresetLibrary presets = storage::PresetLibrary (storage::PresetLibrary::defaultFolder()));
    ~ChatWorker();

    /** Starts a turn; `done` runs later on the message thread. False, and nothing sent, while a turn is
        running or when the preset id is unknown. */
    bool send (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model,
               const juce::String& prompt, Done done);

    bool isBusy() const noexcept { return busy.load(); }

    /** Ends the turn as soon as it can; its reply still comes, with what it had changed so far. */
    void cancel();

    /** Whether the last turn's changes wait for the user. */
    bool isUndecided() const noexcept;

    /** Keeps the last turn's changes as one undo step, or puts the patch back as it was before the
        turn. Do nothing while a turn is running or when nothing waits. */
    void accept() { decide (true); }
    void reject() { decide (false); }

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

    void decide (bool accepted);
    Reply finish (const agent::TurnResult& result);

    PatchBinding& binding;
    std::unique_ptr<agent::IHttpClient> http;
    ToolRunner runner;
    Host host { runner };
    Clock clock;
    agent::ChatSession session; // the turn's thread while busy, the message thread otherwise
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::atomic<bool> cancelled { false };
    std::atomic<bool> busy { false };
    std::thread worker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChatWorker)
};

} // namespace synombie::engine
