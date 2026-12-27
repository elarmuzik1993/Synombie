#pragma once

#include "synombie/agent/Connection.h"
#include "synombie/agent/IKeyStore.h"
#include "synombie/storage/IoWorker.h"

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace synombie::engine
{

/** The user's API keys (NFR-06): saves and removes them in the system's store, and finds the one for a turn, the
    saved key or else the preset's environment variable. One object for every instance in the process, so what
    one window saves the others show.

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

    /** What is known of a provider's saved key, without the key itself. */
    struct Status
    {
        enum class Key
        {
            unknown, // check() has not answered yet
            none,
            saved
        };
        enum class Doing
        {
            nothing,
            saving,
            removing
        };
        Key key = Key::unknown;
        Doing doing = Doing::nothing;
        std::string problem; // why the last save or remove failed, one plain sentence
        bool operator== (const Status&) const = default;
    };

    /** Any thread but the audio thread, as the next five; none of them waits. */
    Status status (const std::string& presetId) const;

    /** Whether this system can save a key, and what to tell the user about where it goes. */
    bool canSave() const noexcept { return store != nullptr; }
    std::string about() const { return store != nullptr ? store->about() : std::string(); }

    /** Each starts a job whose outcome status() shows. check() looks whether a key is saved, and never makes the
        system ask the user. save() and remove() do nothing while either runs. */
    void check (const std::string& presetId);
    void save (const std::string& presetId, std::string key);
    void remove (const std::string& presetId);

private:
    using Change = std::function<void (Status&)>;
    void change (const std::string& presetId, const Change& how);
    bool begin (const std::string& presetId, Status::Doing what);

    mutable std::mutex mutex;
    std::map<std::string, Status> known; // by preset id, under the mutex
    const std::shared_ptr<agent::IKeyStore> store;
    const Environment environment;
    storage::IoWorker worker; // last, so that it ends before what its jobs use

    KeyRing (const KeyRing&) = delete;
    KeyRing& operator= (const KeyRing&) = delete;
};

} // namespace synombie::engine
