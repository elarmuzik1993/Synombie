#include "synombie/engine/KeyRing.h"

#include "synombie/engine/Providers.h"
#include "synombie/storage/SystemKeyStore.h"

#include <juce_core/juce_core.h>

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
        connection.keyProblem = std::move (found.problem);
        connection.apiKey = std::move (found.key);
        connection.keyWasSaved = ! connection.apiKey.empty();
        if (connection.keyWasSaved || ! connection.keyProblem.empty())
            return; // never another account's key in place of the one the user chose
    }
    connection.apiKey = environment (std::string (connection.preset->keyVariable));
}

} // namespace synombie::engine
