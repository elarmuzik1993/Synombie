#include "synombie/engine/ChatWorker.h"

#include "synombie/engine/Providers.h"

#include <juce_events/juce_events.h>

#include <chrono>
#include <string>
#include <utility>

namespace synombie::engine
{

namespace
{
juce::String toString (const std::string& s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}

std::string newId()
{
    return juce::Uuid().toDashedString().toStdString();
}

/** What came of a turn that left nothing for the user to decide. */
agent::TurnOutcome outcomeWithoutChanges (agent::TurnEnd end)
{
    if (end == agent::TurnEnd::failed)
        return agent::TurnOutcome::failed;
    return end == agent::TurnEnd::cancelled ? agent::TurnOutcome::cancelled : agent::TurnOutcome::unchanged;
}
} // namespace

ChatWorker::ChatWorker (PatchBinding& patchBinding, std::unique_ptr<agent::IHttpClient> client,
                        storage::PresetLibrary presets, std::shared_ptr<storage::UserSettings> userSettings,
                        std::shared_ptr<agent::ITurnLog> turnLog, std::shared_ptr<storage::IoWorker> ioWorker)
    : binding (patchBinding),
      http (std::move (client)),
      settings (std::move (userSettings)),
      log (std::move (turnLog)),
      disk (std::move (ioWorker)),
      library (presets),
      runner (patchBinding, std::move (presets), ToolRunner::Edits::partOfTurn),
      session (*http, host, clock),
      instanceId (newId()),
      sessionId (newId())
{
}

ChatWorker::~ChatWorker()
{
    stopTimer();
    alive->store (false); // a reply already posted to the message thread is dropped
    runner.shutdown();    // a tool waiting for the message thread returns now
    cancel();
    if (worker.joinable())
        worker.join();

    if (isBusy() && unlogged) // its reply was dropped, but it ran and was paid for
    {
        unlogged->turn = std::move (lastResult);
        logTurn (unlogged->turn.changes.empty() ? outcomeWithoutChanges (unlogged->turn.end)
                                                : agent::TurnOutcome::undecided);
    }
    logTurn (agent::TurnOutcome::undecided);
}

bool ChatWorker::send (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model,
                       const juce::String& prompt, Done done)
{
    JUCE_ASSERT_MESSAGE_THREAD

    auto connection = connectionTo (presetId, baseUrl, model);
    if (connection.preset == nullptr || isBusy() || ! isOn())
        return false;

    accept();
    logTurn (agent::TurnOutcome::undecided); // a project loaded over it: accept() had nothing to do
    if (worker.joinable())                   // the last turn has finished: busy was false
        worker.join();
    transcript.push_back ({ prompt.trim(), {}, Turn::State::running });
    provider = { presetId, baseUrl, model };
    unlogged = agent::TurnRecord { newId(),
                                   sessionId,
                                   instanceId,
                                   juce::Time::getCurrentTime().toISO8601 (true).toStdString(),
                                   presetId.toStdString(),
                                   model.toStdString(),
                                   prompt.trim().toStdString(),
                                   {},
                                   agent::TurnOutcome::undecided };
    lastResult = {};
    ++revision;
    busy = true;
    cancelled = false;
    dropTurn = false;
    startTimerHz (15); // until the turn is decided: another instance may switch the chat off

    worker = std::thread (
        [this, to = std::move (connection), text = prompt.trim().toStdString(), onDone = std::move (done),
         token = alive]() mutable
        {
            lastResult = session.run (to, text, cancelled);
            to.apiKey.assign (to.apiKey.size(), '\0'); // cleared once the turn is done

            juce::MessageManager::callAsync (
                [this, finished = std::move (onDone), token]
                {
                    if (! token->load())
                        return; // the owner is gone
                    const auto reply = finish();
                    if (finished)
                        finished (reply);
                });
        });
    return true;
}

ChatWorker::Reply ChatWorker::finish()
{
    busy = false;
    binding.pullFromHost(); // a knob the user moved a moment ago is not the turn's
    const auto result = std::exchange (lastResult, {});
    Reply reply { result.end == agent::TurnEnd::done, toString (result.text), toString (result.note),
                  binding.patch().pending() };
    if (reply.changes.empty()) // nothing to decide: close the transaction, which leaves no undo step
        binding.edit ([] (patch::Patch& p) { return p.commit(); });
    transcript.back().reply = reply;
    transcript.back().state = reply.changes.empty() ? Turn::State::done : Turn::State::undecided;
    if (! reply.changes.empty())
    {
        History::Entry entry;
        entry.prompt = transcript.back().prompt;
        entry.provider = provider.presetId;
        entry.model = provider.model;
        entry.made = juce::Time::getCurrentTime();
        entry.patch = binding.patch().state();
        entry.changes = reply.changes;
        transcript.back().result = history.add (std::move (entry));
    }
    ++revision;
    if (unlogged)
    {
        unlogged->turn = result;
        unlogged->turn.changes = patch::describeDiff (reply.changes); // what the card shows
    }
    if (reply.changes.empty())
        logTurn (outcomeWithoutChanges (result.end));
    if (dropTurn || ! isOn())
    {
        logTurn (agent::TurnOutcome::cancelled); // the switch took it back, not the user's ears
        reject();
        reply.changes.clear();
    }
    return reply;
}

void ChatWorker::logTurn (agent::TurnOutcome outcome)
{
    if (! unlogged)
        return;
    unlogged->outcome = outcome;
    if (log != nullptr)
        log->append (*unlogged);
    unlogged.reset();
}

bool ChatWorker::setOn (bool on)
{
    JUCE_ASSERT_MESSAGE_THREAD
    const auto saved = settings->setChatOn (on);
    followSwitch();
    return saved;
}

void ChatWorker::followSwitch()
{
    if (! isOn())
    {
        if (! isBusy())
            accept();
        else if (! std::exchange (dropTurn, true))
            cancel();
    }
    if (! isBusy() && ! isUndecided())
        stopTimer();
}

void ChatWorker::cancel()
{
    cancelled = true; // before the client's own: see agent::HttpRequest::cancelled
    http->cancel();
}

bool ChatWorker::isUndecided() const noexcept
{
    return ! isBusy() && binding.patch().inTransaction();
}

std::vector<patch::Change> ChatWorker::waiting() const
{
    return isUndecided() ? binding.patch().pending() : std::vector<patch::Change>();
}

void ChatWorker::decide (bool accepted)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (! isUndecided())
        return;

    const auto before = binding.patch().newestStep();
    binding.edit (
        [accepted] (patch::Patch& p)
        {
            if (accepted)
                p.commit();
            else
                p.reject();
            return accepted;
        });
    session.decided (accepted);
    logTurn (accepted ? agent::TurnOutcome::accepted : agent::TurnOutcome::rejected);
    if (! transcript.empty())
    {
        transcript.back().state = accepted ? Turn::State::accepted : Turn::State::rejected;
        history.decide (transcript.back().result, accepted ? History::Decision::accepted : History::Decision::rejected);
        if (accepted)
            rememberStep (before, transcript.size() - 1, {});
    }
    ++revision;
}

bool ChatWorker::rememberStep (std::optional<std::uint64_t> before, std::optional<std::size_t> turn, std::string loaded)
{
    const auto made = binding.patch().newestStep();
    if (! made || made == before)
        return false;
    if (ownSteps.size() >= patch::Patch::maxUndoSteps)
        ownSteps.erase (ownSteps.begin());
    const auto& state = binding.patch().state();
    ownSteps.push_back ({ *made, turn, std::move (loaded), state.mods, state.wavetableScripts });
    return true;
}

bool ChatWorker::loadResult (std::uint64_t id)
{
    JUCE_ASSERT_MESSAGE_THREAD
    const auto* entry = history.find (id);
    if (isBusy() || entry == nullptr)
        return false;

    const auto prompt = entry->prompt.toStdString();
    replacePatch ("Load: " + prompt, "the sound you had made for \"" + prompt + "\"", entry->patch);
    return true;
}

void ChatWorker::replacePatch (const std::string& label, const std::string& sound, const patch::PatchState& state)
{
    accept();
    const auto before = binding.patch().newestStep();
    binding.edit (
        [&] (patch::Patch& p)
        {
            p.begin (label);
            p.replace (state);
            return p.commit();
        });
    if (rememberStep (before, {}, sound)) // nothing changed when it is what plays already
        session.loaded (sound);
    ++revision;
}

void ChatWorker::listPresets (std::function<void (const Presets&)> done)
{
    JUCE_ASSERT_MESSAGE_THREAD
    disk->post (
        [token = alive, from = library, onDone = std::move (done)]
        {
            juce::MessageManager::callAsync (
                [token, presets = from.list(), onDone]
                {
                    if (token->load())
                        onDone (presets);
                });
        });
}

void ChatWorker::loadPreset (const storage::PresetLibrary::Entry& preset,
                             std::function<void (const LoadedFromLibrary&)> done)
{
    JUCE_ASSERT_MESSAGE_THREAD
    disk->post (
        [this, token = alive, from = library, preset, onDone = std::move (done)]
        {
            juce::MessageManager::callAsync (
                [this, token, name = preset.name, read = from.load (preset), onDone]
                {
                    if (! token->load())
                        return;
                    LoadedFromLibrary loaded { read.error, read.warnings };
                    if (loaded.error.empty() && isBusy())
                        loaded.error = "The chat is working: try again when it has answered.";
                    if (loaded.error.empty())
                        replacePatch ("Load " + name, "the preset \"" + name + "\" from their library", read.state);
                    if (onDone)
                        onDone (loaded);
                });
        });
}

bool ChatWorker::saveResult (std::uint64_t id, std::function<void (const SavedResult&)> done)
{
    JUCE_ASSERT_MESSAGE_THREAD
    using Saving = History::Entry::Saving;
    const auto* entry = history.find (id);
    if (entry == nullptr || entry->saving != Saving::no)
        return false;

    // The job has copies only: this chat may be gone before it runs.
    history.setSaving (id, Saving::now);
    disk->post (
        [this, id, token = alive, to = library, result = *entry, onDone = std::move (done)]
        {
            const auto saved = saveToLibrary (to, result);
            juce::MessageManager::callAsync (
                [this, id, token, saved, onDone]
                {
                    if (! token->load())
                        return;
                    if (saved.error.empty())
                        history.setSaving (id, Saving::done, toString (saved.name));
                    else
                        history.setSaving (id, Saving::no);
                    if (onDone)
                        onDone (saved);
                });
        });
    return true;
}

bool ChatWorker::canUndo() const noexcept
{
    const auto& patch = binding.patch();
    if (isBusy() || patch.inTransaction() || ownSteps.empty())
        return false;
    const auto& last = ownSteps.back();
    return patch.newestStep() == last.step && patch.state().mods == last.mods
        && patch.state().wavetableScripts == last.scripts;
}

void ChatWorker::undo()
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (! canUndo())
        return;

    binding.edit ([] (patch::Patch& p) { return p.undo(); });
    if (const auto& last = ownSteps.back(); last.turn)
    {
        auto& turn = transcript[*last.turn];
        turn.state = Turn::State::undone;
        history.decide (turn.result, History::Decision::undone);
        session.undone (patch::describeDiff (turn.reply.changes));
    }
    else
    {
        session.loadUndone (last.loaded);
    }
    ownSteps.pop_back();
    ++revision;
}

bool ChatWorker::startNewChat()
{
    if (isBusy())
        return false;
    accept();
    logTurn (agent::TurnOutcome::undecided);
    session.clear();
    sessionId = newId();
    transcript.clear();
    ownSteps.clear();
    ++revision;
    return true;
}

void ChatWorker::Host::beginTurn (std::string_view label)
{
    runner.onMessageThread (
        [name = std::string (label)] (PatchBinding& b)
        {
            return b.edit (
                [&] (patch::Patch& p)
                {
                    p.begin (name);
                    return tools::ToolResult {};
                });
        });
}

tools::ToolResult ChatWorker::Host::call (const tools::Tool& tool, const nlohmann::json& args)
{
    return runner.run (tool.name, args);
}

std::string ChatWorker::Host::changes()
{
    const auto given = runner.onMessageThread (
        [] (PatchBinding& b)
        {
            b.pullFromHost(); // a knob the user moved is not the turn's (PAT-06)
            return tools::ToolResult { false, patch::describeDiff (b.patch().pending()) };
        });
    return given.isError ? std::string() : given.text;
}

void ChatWorker::Host::rejectTurn()
{
    runner.onMessageThread (
        [] (PatchBinding& b)
        {
            return b.edit (
                [] (patch::Patch& p)
                {
                    p.reject();
                    return tools::ToolResult {};
                });
        });
}

std::chrono::milliseconds ChatWorker::Clock::now() const
{
    return std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch());
}

} // namespace synombie::engine
