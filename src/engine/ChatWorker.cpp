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
                        std::shared_ptr<agent::ITurnLog> turnLog, std::shared_ptr<storage::IoWorker> ioWorker,
                        std::shared_ptr<const storage::TasteMemory> tasteMemory, std::shared_ptr<KeyRing> keyRing)
    : binding (patchBinding),
      http (std::move (client)),
      settings (std::move (userSettings)),
      log (std::move (turnLog)),
      disk (std::move (ioWorker)),
      library (presets),
      taste (std::move (tasteMemory)),
      keys (std::move (keyRing)),
      runner (patchBinding, std::move (presets), ToolRunner::Edits::partOfTurn),
      session (*http, host, clock),
      instanceId (newId()),
      sessionId (newId())
{
}

ChatWorker::~ChatWorker()
{
    stopTimer();
    noteTweaks();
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

    binding.pullFromHost();
    noteTweaks();
    decide (true, By::program);
    logTurn (agent::TurnOutcome::undecided); // a project loaded over it: there was nothing to decide
    if (playing && playing->waiting)         // likewise
        playing.reset();
    if (worker.joinable()) // the last turn has finished: busy was false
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
    lastTaste = {};
    ++revision;
    busy = true;
    cancelled = false;
    dropTurn = false;
    startTimerHz (15); // until the turn is decided: another instance may switch the chat off

    worker = std::thread (
        [this, to = std::move (connection), text = prompt.trim().toStdString(), onDone = std::move (done),
         token = alive]() mutable
        {
            if (taste != nullptr)
                lastTaste = agent::tasteFor (text, taste->sounds());
            keys->unlock (to, cancelled);
            lastResult = session.run (to, text, cancelled, tools::SchemaLevel::full, {}, lastTaste.text);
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
    Reply reply { result.end == agent::TurnEnd::done,
                  toString (result.text),
                  toString (result.note),
                  binding.patch().pending(),
                  {},
                  {} };
    for (const auto& name : lastTaste.liked)
        reply.liked.add (toString (name));
    for (const auto& prompt : lastTaste.disliked)
        reply.disliked.add (toString (prompt));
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
        entry.turnId = unlogged ? unlogged->turnId : std::string();
        entry.made = juce::Time::getCurrentTime();
        entry.patch = binding.patch().state();
        entry.changes = reply.changes;
        transcript.back().result = history.add (std::move (entry));
        playing = Playing { transcript.back().result, true, {} };
    }
    ++revision;
    if (unlogged)
    {
        unlogged->turn = result;
        unlogged->turn.changes = patch::describeDiff (reply.changes); // what the card shows, by id
    }
    if (reply.changes.empty())
        logTurn (outcomeWithoutChanges (result.end));
    if (dropTurn || ! isOn())
    {
        logTurn (agent::TurnOutcome::cancelled); // the switch took it back, not the user's ears
        decide (false, By::program);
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
            decide (true, By::program);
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

void ChatWorker::decide (bool accepted, By by)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (! isUndecided())
        return;

    binding.pullFromHost();
    noteTweaks();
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
        if (auto* entry = history.find (transcript.back().result))
        {
            entry->decision = accepted ? History::Decision::accepted : History::Decision::rejected;
            if (by == By::user)
                noteTaste (*entry, accepted ? agent::TasteSignal::Kind::kept : agent::TasteSignal::Kind::rejected);
        }
        if (accepted)
            rememberStep (before, transcript.size() - 1, {});
    }
    if (const auto step = binding.patch().newestStep(); accepted && playing && step)
        playing = Playing { playing->id, false, step };
    else
        playing.reset();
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
    ownSteps.push_back ({ *made, turn, std::move (loaded), state.mods, state.wavetableScripts, state.lfoPoints });
    return true;
}

bool ChatWorker::loadResult (std::uint64_t id)
{
    JUCE_ASSERT_MESSAGE_THREAD
    auto* entry = history.find (id);
    if (isBusy() || entry == nullptr)
        return false;

    const auto prompt = entry->prompt.toStdString();
    if (replacePatch ("Load: " + prompt, "the sound you had made for \"" + prompt + "\"", entry->patch))
        noteTaste (*entry, agent::TasteSignal::Kind::reloaded);
    if (const auto step = binding.patch().newestStep())
        playing = Playing { id, false, step };
    return true;
}

bool ChatWorker::replacePatch (const std::string& label, const std::string& sound, const patch::PatchState& state)
{
    binding.pullFromHost();
    noteTweaks();
    decide (true, By::program);
    playing.reset();
    const auto before = binding.patch().newestStep();
    binding.edit (
        [&] (patch::Patch& p)
        {
            p.begin (label);
            p.replace (state);
            return p.commit();
        });
    const auto changed = rememberStep (before, {}, sound);
    if (changed)
        session.loaded (sound);
    ++revision;
    return changed;
}

void ChatWorker::forgetTaste (std::function<void (bool)> done)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (taste == nullptr)
        return;
    disk->post (
        [token = alive, memory = taste, onDone = std::move (done)]
        {
            juce::MessageManager::callAsync (
                [token, forgotten = memory->forget(), onDone]
                {
                    if (token->load() && onDone)
                        onDone (forgotten);
                });
        });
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

void ChatWorker::deletePreset (const storage::PresetLibrary::Entry& preset,
                               std::function<void (const std::string&)> done)
{
    JUCE_ASSERT_MESSAGE_THREAD
    disk->post (
        [this, token = alive, from = library, preset, onDone = std::move (done)]
        {
            juce::MessageManager::callAsync (
                [this, token, error = from.remove (preset), onDone]
                {
                    if (token->load())
                        checkSaved (
                            [error, onDone]
                            {
                                if (onDone)
                                    onDone (error);
                            });
                });
        });
}

void ChatWorker::checkSaved (std::function<void()> done)
{
    JUCE_ASSERT_MESSAGE_THREAD
    using Saving = History::Entry::Saving;
    struct SavedEntry
    {
        std::uint64_t id;
        juce::File folder;
        std::string created;
    };
    std::vector<SavedEntry> saved;
    for (const auto& entry : history.entries())
        if (entry.saving == Saving::done)
            saved.push_back ({ entry.id, entry.savedIn, createdOf (entry) });
    if (saved.empty())
    {
        if (done)
            done();
        return;
    }

    disk->post (
        [this, token = alive, from = library, toFind = std::move (saved), onDone = std::move (done)]
        {
            auto gone = toFind;
            std::erase_if (gone, [&from] (const SavedEntry& one) { return from.holds (one.folder, one.created); });
            juce::MessageManager::callAsync (
                [this, token, gone, onDone]
                {
                    if (! token->load())
                        return;
                    for (const auto& one : gone)
                        if (auto* entry = history.find (one.id); entry != nullptr && entry->savedIn == one.folder)
                        {
                            entry->saving = Saving::no;
                            entry->savedAs.clear();
                            entry->savedIn = juce::File();
                        }
                    if (onDone)
                        onDone();
                });
        });
}

bool ChatWorker::saveResult (std::uint64_t id, std::function<void (const SavedResult&)> done)
{
    JUCE_ASSERT_MESSAGE_THREAD
    using Saving = History::Entry::Saving;
    auto* entry = history.find (id);
    if (entry == nullptr || entry->saving != Saving::no)
        return false;

    if (currentResult() == id) // as it is heard now
    {
        binding.pullFromHost();
        noteTweaksAfresh (*entry);
    }

    writeToLibrary (id, *entry, {}, std::move (done));
    return true;
}

void ChatWorker::saveSound (PresetLabel label, std::function<void (const SavedResult&)> done)
{
    JUCE_ASSERT_MESSAGE_THREAD
    binding.pullFromHost();
    const auto& now = binding.patch().state();
    const auto id = currentResult();
    auto* entry = id ? history.find (*id) : nullptr;
    if (entry == nullptr)
    {
        History::Entry byHand;
        byHand.made = juce::Time::getCurrentTime();
        byHand.patch = now;
        writeToLibrary ({}, std::move (byHand), std::move (label), std::move (done));
        return;
    }

    const auto isNew = entry->saving == History::Entry::Saving::no;
    if (isNew)
        noteTweaksAfresh (*entry);
    auto copy = *entry; // as it is heard now: once saved, an entry no longer follows the user's tweaks
    copy.tweaks = patch::diff (copy.patch, now);
    copy.tweaked = copy.tweaks.empty() ? std::nullopt : std::optional (now);
    writeToLibrary (isNew ? id : std::nullopt, std::move (copy), std::move (label), std::move (done));
}

void ChatWorker::writeToLibrary (std::optional<std::uint64_t> id, History::Entry copy, std::optional<PresetLabel> label,
                                 std::function<void (const SavedResult&)> done)
{
    using Saving = History::Entry::Saving;
    copy.liked = true; // saving it says so
    copy.judged = juce::Time::getCurrentTime();
    if (auto* entry = id ? history.find (*id) : nullptr)
        entry->saving = Saving::now;
    // The job has copies only: this chat may be gone before it runs.
    disk->post (
        [this, id, token = alive, to = library, result = std::move (copy), named = std::move (label),
         tempo = binding.songTempo(), onDone = std::move (done)]
        {
            const auto saved = saveToLibrary (to, result, tempo, named);
            juce::MessageManager::callAsync (
                [this, id, token, saved, onDone]
                {
                    if (! token->load())
                        return;
                    if (auto* savedEntry = id ? history.find (*id) : nullptr)
                    {
                        savedEntry->saving = saved.error.empty() ? Saving::done : Saving::no;
                        if (saved.error.empty())
                        {
                            savedEntry->savedAs = toString (saved.name);
                            savedEntry->savedIn = saved.folder;
                            noteTaste (*savedEntry, agent::TasteSignal::Kind::saved, savedEntry->savedAs);
                        }
                    }
                    if (onDone)
                        onDone (saved);
                });
        });
}

std::optional<std::uint64_t> ChatWorker::currentResult() const noexcept
{
    if (isBusy() || ! playing)
        return {};
    const auto& patch = binding.patch();
    const auto untouched =
        playing->waiting ? patch.inTransaction() : ! patch.inTransaction() && patch.newestStep() == playing->step;
    return untouched ? std::optional (playing->id) : std::nullopt;
}

void ChatWorker::rate (std::uint64_t id, History::Rating rating, const juce::String& note)
{
    JUCE_ASSERT_MESSAGE_THREAD
    using Kind = agent::TasteSignal::Kind;
    using Rating = History::Rating;
    auto* entry = history.find (id);
    if (entry == nullptr || (entry->rating == rating && entry->note == note))
        return;
    entry->rating = rating;
    entry->note = rating == Rating::none ? juce::String() : note;
    noteTaste (*entry,
               rating == Rating::up         ? Kind::liked
                   : rating == Rating::down ? Kind::disliked
                                            : Kind::unrated,
               entry->note);
    ++revision;
}

void ChatWorker::noteTaste (History::Entry& entry, agent::TasteSignal::Kind kind, const juce::String& detail)
{
    using Kind = agent::TasteSignal::Kind;
    if (kind == Kind::kept || kind == Kind::saved || kind == Kind::reloaded)
        entry.liked = true;
    else if (kind == Kind::rejected || kind == Kind::undone)
        entry.liked = false;

    entry.judged = juce::Time::getCurrentTime();

    if (log != nullptr)
        log->noteTaste (
            { entry.turnId, entry.judged.toISO8601 (true).toStdString(), kind, detail.toStdString(), entry.isLiked() });
    updateSaved (entry);
}

void ChatWorker::updateSaved (const History::Entry& entry)
{
    if (entry.saving == History::Entry::Saving::done)
        disk->post (
            [to = library, folder = entry.savedIn, created = createdOf (entry), judged = tasteOf (entry)]
            {
                if (to.holds (folder, created)) // not deleted since, nor another sound in its place
                    to.updateInfo (folder, "taste", judged);
            });
}

void ChatWorker::noteTweaks()
{
    const auto id = currentResult();
    auto* entry = id ? history.find (*id) : nullptr;
    if (entry == nullptr || entry->saving != History::Entry::Saving::no)
        return; // a saved preset's tweaks are those it was saved with

    const auto& now = binding.patch().state();
    auto changes = patch::diff (entry->patch, now);
    if (changes.empty() || changes == entry->tweaks)
        return;
    entry->tweaked = now;
    entry->tweaks = std::move (changes);
    noteTaste (*entry, agent::TasteSignal::Kind::tweaked, toString (patch::describeDiff (entry->tweaks)));
}

void ChatWorker::noteTweaksAfresh (History::Entry& current)
{
    current.tweaked.reset();
    current.tweaks.clear();
    noteTweaks();
}

bool ChatWorker::canUndo() const noexcept
{
    const auto& patch = binding.patch();
    if (isBusy() || patch.inTransaction() || ownSteps.empty())
        return false;
    const auto& last = ownSteps.back();
    return patch.newestStep() == last.step && patch.state().mods == last.mods
        && patch.state().wavetableScripts == last.scripts && patch.state().lfoPoints == last.shapes;
}

void ChatWorker::undo()
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (! canUndo())
        return;

    binding.pullFromHost();
    noteTweaks();
    playing.reset();
    binding.edit ([] (patch::Patch& p) { return p.undo(); });
    if (const auto& last = ownSteps.back(); last.turn)
    {
        auto& turn = transcript[*last.turn];
        turn.state = Turn::State::undone;
        if (auto* entry = history.find (turn.result))
        {
            entry->decision = History::Decision::undone;
            noteTaste (*entry, agent::TasteSignal::Kind::undone);
        }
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
    decide (true, By::program);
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
