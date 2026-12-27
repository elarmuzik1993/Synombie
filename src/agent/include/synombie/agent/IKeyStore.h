#pragma once

#include <string>
#include <string_view>

namespace synombie::agent
{

/** Where the user's API keys are kept, one per provider preset id (NFR-06): the system's own store, never a
    plain file. `storage` implements it (storage::systemKeyStore()); tests use a fake.

    A read may wait minutes for the user, whom the system can ask for leave, and any other call behind it, so
    none but about() runs on the message or audio thread. A problem is one plain sentence for the user, empty when it
   went well; it never holds a key. */
class IKeyStore
{
public:
    virtual ~IKeyStore() = default;

    struct Read
    {
        std::string key; // empty with no problem: none is saved
        std::string problem;
        bool unavailable = false; // there is no store to look in, so no saved key was passed over
    };

    /** Where the keys are kept and what the system may ask, in a sentence or two for the user. */
    [[nodiscard]] virtual std::string about() const = 0;

    /** Whether a key is saved. Never asks the user, and never reads it. */
    virtual bool has (std::string_view presetId) = 0;

    virtual Read read (std::string_view presetId) = 0;

    /** Replaces the one before. */
    virtual std::string save (std::string_view presetId, std::string_view key) = 0;

    /** No problem when there was none. */
    virtual std::string remove (std::string_view presetId) = 0;
};

} // namespace synombie::agent
