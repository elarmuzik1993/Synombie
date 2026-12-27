#pragma once

#include "synombie/agent/Connection.h"
#include "synombie/agent/IKeyStore.h"
#include "synombie/storage/IoWorker.h"

#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace synombie::engine
{

/** Finds the API key for a turn (NFR-06): the one the user saved, else the preset's environment variable.
    One object for every instance in the process.

    The store is asked on a thread of its own, since the system may put a question to the user that stays open for
    minutes: a turn that is cancelled, or whose instance is closed, does not wait for the answer. Only closing the
    last instance does, as no thread may outlive the plugin. */
class KeyRing final
{
public:
    using Environment = std::function<std::string (const std::string& variable)>;

    /** Without a store there is only the environment. */
    explicit KeyRing (std::unique_ptr<agent::IKeyStore> keyStore = nullptr, Environment variables = {});

    /** The one every instance shares, on the system's store. */
    static std::shared_ptr<KeyRing> shared();

    /** Fills in the connection's key and where it came from, or why there is none. Waits, so it runs on the turn's
        thread; returns without a key soon after `cancelled` is set. */
    void unlock (agent::Connection& connection, const std::atomic<bool>& cancelled);

private:
    const std::shared_ptr<agent::IKeyStore> store;
    const Environment environment;
    storage::IoWorker worker; // last, so that it ends before what its jobs use

    KeyRing (const KeyRing&) = delete;
    KeyRing& operator= (const KeyRing&) = delete;
};

} // namespace synombie::engine
