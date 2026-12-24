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
} // namespace

ChatWorker::ChatWorker (PatchBinding& patchBinding, std::unique_ptr<agent::IHttpClient> client,
                        storage::PresetLibrary presets, std::shared_ptr<storage::UserSettings> userSettings)
    : binding (patchBinding),
      http (std::move (client)),
      settings (std::move (userSettings)),
      runner (patchBinding, std::move (presets), ToolRunner::Edits::partOfTurn),
      session (*http, host, clock)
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
}

bool ChatWorker::send (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model,
                       const juce::String& prompt, Done done)
{
    JUCE_ASSERT_MESSAGE_THREAD

    auto connection = connectionTo (presetId, baseUrl, model);
    if (connection.preset == nullptr || isBusy() || ! isOn())
        return false;

    accept();
    if (worker.joinable()) // the last turn has finished: busy was false
        worker.join();
    transcript.push_back ({ prompt.trim(), {}, Turn::State::running });
    provider = { presetId, baseUrl, model };
    ++revision;
    busy = true;
    cancelled = false;
    dropTurn = false;
    startTimerHz (15); // until the turn is decided: another instance may switch the chat off

    worker = std::thread (
        [this, to = std::move (connection), text = prompt.trim().toStdString(), onDone = std::move (done),
         token = alive]() mutable
        {
            auto result = session.run (to, text, cancelled);
            to.apiKey.assign (to.apiKey.size(), '\0'); // cleared once the turn is done

            juce::MessageManager::callAsync (
                [this, turn = std::move (result), finished = std::move (onDone), token]
                {
                    if (! token->load())
                        return; // the owner is gone
                    const auto reply = finish (turn);
                    if (finished)
                        finished (reply);
                });
        });
    return true;
}

ChatWorker::Reply ChatWorker::finish (const agent::TurnResult& result)
{
    busy = false;
    Reply reply { result.end == agent::TurnEnd::done, toString (result.text), toString (result.note),
                  binding.patch().pending() };
    if (reply.changes.empty()) // nothing to decide: close the transaction, which leaves no undo step
        binding.edit ([] (patch::Patch& p) { return p.commit(); });
    transcript.back().reply = reply;
    transcript.back().state = reply.changes.empty() ? Turn::State::done : Turn::State::undecided;
    ++revision;
    if (dropTurn || ! isOn())
    {
        reject();
        reply.changes.clear();
    }
    return reply;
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
    if (! transcript.empty())
        transcript.back().state = accepted ? Turn::State::accepted : Turn::State::rejected;
    ++revision;
}

bool ChatWorker::startNewChat()
{
    if (isBusy())
        return false;
    accept();
    session.clear();
    transcript.clear();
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
