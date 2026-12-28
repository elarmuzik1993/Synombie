#include "synombie/engine/KeyRing.h"

#include "synombie/engine/Providers.h"
#include "synombie/storage/SystemKeyStore.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <utility>

namespace synombie::engine
{

KeyRing::KeyRing (std::unique_ptr<agent::IKeyStore> keyStore, Environment variables)
    : store (std::move (keyStore)),
      environment (variables != nullptr ? std::move (variables) : [] (const std::string& variable)
                       { return keyFromEnvironment (variable).toStdString(); })
{
}

std::shared_ptr<KeyRing> KeyRing::shared()
{
    struct OnSystemStore
    {
        KeyRing ring { storage::systemKeyStore() };
    };
    // As IoWorker::shared(): JUCE counts the holders under a lock.
    const auto holder = std::make_shared<juce::SharedResourcePointer<OnSystemStore>>();
    return { holder, &holder->get().ring };
}

void KeyRing::unlock (agent::Connection& connection, const std::atomic<bool>& cancelled)
{
    if (connection.preset == nullptr || connection.preset->keyVariable.empty())
        return;

    connection.canSaveKey = canSave();
    if (store != nullptr)
    {
        const auto answer = std::make_shared<std::promise<agent::IKeyStore::Read>>();
        auto coming = answer->get_future();
        const auto givenUp = std::make_shared<std::atomic<bool>> (false);
        worker.post (
            [answer, givenUp, keys = store, id = std::string (connection.preset->id)]
            {
                if (! givenUp->load()) // else it would ask the user for nothing
                    answer->set_value (keys->read (id));
            });
        while (coming.wait_for (std::chrono::milliseconds (20)) != std::future_status::ready)
            if (cancelled.load())
            {
                givenUp->store (true);
                return;
            }

        auto found = coming.get();
        const auto fromVariable =
            found.unavailable ? environment (std::string (connection.preset->keyVariable)) : std::string();
        if (! fromVariable.empty())
        {
            connection.apiKey = fromVariable;
            return;
        }
        connection.keyProblem = std::move (found.problem);
        connection.apiKey = std::move (found.key);
        connection.keyWasSaved = ! connection.apiKey.empty();
        change (std::string (connection.preset->id),
                [&connection, isThere = ! found.unavailable] (Status& s)
                {
                    if (s.doing == Status::Doing::nothing) // else what is being done knows better
                        s.key = isThere && (connection.keyWasSaved || ! connection.keyProblem.empty())
                            ? Status::Key::saved
                            : Status::Key::none;
                });
        if (connection.keyWasSaved || ! connection.keyProblem.empty())
            return; // never another account's key in place of the one the user chose
    }
    connection.apiKey = environment (std::string (connection.preset->keyVariable));
}

KeyRing::Status KeyRing::status (const std::string& presetId) const
{
    if (store == nullptr)
        return { Status::Key::none, Status::Doing::nothing, {} };
    const std::scoped_lock lock (mutex);
    const auto found = known.find (presetId);
    return found == known.end() ? Status {} : found->second;
}

void KeyRing::change (const std::string& presetId, const Change& how)
{
    const std::scoped_lock lock (mutex);
    how (known[presetId]);
}

bool KeyRing::begin (const std::string& presetId, Status::Doing what)
{
    if (store == nullptr)
        return false;
    bool free = false;
    change (presetId,
            [&free, what] (Status& s)
            {
                free = s.doing == Status::Doing::nothing;
                if (free)
                {
                    s.doing = what;
                    s.problem.clear();
                }
            });
    return free;
}

void KeyRing::check (const std::string& presetId)
{
    if (! begin (presetId, Status::Doing::nothing))
        return;
    worker.post (
        [this, presetId]
        {
            const auto saved = store->has (presetId);
            change (presetId,
                    [saved] (Status& s)
                    {
                        if (s.doing == Status::Doing::nothing)
                            s.key = saved ? Status::Key::saved : Status::Key::none;
                    });
        });
}

void KeyRing::save (const std::string& presetId, std::string key)
{
    const auto isSpace = [] (char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (! key.empty() && isSpace (key.back()))
        key.pop_back();
    key.erase (key.begin(), std::find_if_not (key.begin(), key.end(), isSpace));

    // It becomes a line of the request's header: nothing that could start another.
    const bool usable =
        ! key.empty() && std::all_of (key.begin(), key.end(), [] (char c) { return c > ' ' && c < 127; });
    if (! begin (presetId, usable ? Status::Doing::saving : Status::Doing::nothing))
        return;
    if (! usable)
    {
        change (presetId,
                [empty = key.empty()] (Status& s) {
                    s.problem = empty ? "Paste the API key first."
                                      : "That is not an API key: it has spaces or letters no key has.";
                });
        return;
    }
    worker.post (
        [this, presetId, secret = std::make_shared<std::string> (std::move (key))]
        {
            auto problem = store->save (presetId, *secret);
            secret->assign (secret->size(), '\0');
            change (presetId,
                    [&problem] (Status& s)
                    {
                        s.doing = Status::Doing::nothing;
                        if (problem.empty())
                            s.key = Status::Key::saved;
                        s.problem = std::move (problem);
                    });
        });
}

void KeyRing::remove (const std::string& presetId)
{
    if (! begin (presetId, Status::Doing::removing))
        return;
    worker.post (
        [this, presetId]
        {
            auto problem = store->remove (presetId);
            change (presetId,
                    [&problem] (Status& s)
                    {
                        s.doing = Status::Doing::nothing;
                        if (problem.empty())
                            s.key = Status::Key::none;
                        s.problem = std::move (problem);
                    });
        });
}

} // namespace synombie::engine
