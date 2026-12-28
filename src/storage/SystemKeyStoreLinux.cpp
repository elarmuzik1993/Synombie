#include "synombie/storage/SystemKeyStore.h"

#include <juce_core/juce_core.h>

#if JUCE_LINUX || JUCE_BSD

#include <dlfcn.h>

#include <cstdint>
#include <utility>

namespace synombie::storage
{

namespace
{
// What libsecret's and GLib's headers declare: the library is loaded when first needed, not linked, as not every
// machine has it and the plugin must open all the same.
struct Attribute
{
    const char* name;
    int type;
};
struct Schema
{
    const char* name;
    int flags;
    Attribute attributes[32];
    int reserved;
    void* reservedPointers[7];
};
struct Error
{
    std::uint32_t domain;
    int code;
    char* message;
};

const Schema& schema()
{
    static const Schema s { "org.synombie.ApiKey", 0, { { "service", 0 }, { "account", 0 } }, 0, {} };
    return s;
}

constexpr const char* end = nullptr; // of the attributes in a call

struct Library
{
    explicit Library (const std::string& name)
    {
        // Never closed: GLib keeps threads and types that do not survive it.
        void* handle = dlopen (name.c_str(), RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE);
        if (handle == nullptr)
            return;
        isLoaded = find (handle, "secret_password_store_sync", store)
            && find (handle, "secret_password_lookup_sync", lookup)
            && find (handle, "secret_password_clear_sync", clear)
            && find (handle, "secret_password_search_sync", search)
            && find (handle, "secret_password_free", freePassword) && find (handle, "g_error_free", freeError)
            && find (handle, "g_list_free_full", freeList) && find (handle, "g_object_unref", unref);
    }

    template<typename Function>
    static bool find (void* handle, const char* name, Function& function)
    {
        function = reinterpret_cast<Function> (dlsym (handle, name));
        return function != nullptr;
    }

    bool isLoaded = false;
    int (*store) (const Schema*, const char* collection, const char* label, const char* password, void* cancellable,
                  Error**, ...) = nullptr;
    char* (*lookup) (const Schema*, void* cancellable, Error**, ...) = nullptr;
    int (*clear) (const Schema*, void* cancellable, Error**, ...) = nullptr;
    void* (*search) (const Schema*, int flags, void* cancellable, Error**, ...) = nullptr;
    void (*freePassword) (char*) = nullptr;
    void (*freeError) (Error*) = nullptr;
    void (*freeList) (void* list, void (*freeItem) (void*)) = nullptr;
    void (*unref) (void*) = nullptr;
};

class SecretService final : public agent::IKeyStore
{
public:
    SecretService (std::string serviceName, std::string libraryName)
        : service (std::move (serviceName)),
          libraryFile (std::move (libraryName))
    {
    }

    [[nodiscard]] std::string about() const override
    {
        return "Kept in your system's keyring, for every DAW. It may ask you to unlock it.";
    }

    bool has (std::string_view presetId) override { return find (std::string (presetId)).exists; }

    Read read (std::string_view presetId) override
    {
        const std::string account (presetId);
        const auto found = find (account); // asks nothing, and tells a keyring that is not there from an empty one
        if (! found.problem.empty())
            return { {}, found.problem, true };
        if (! found.exists)
            return {};

        Error* error = nullptr;
        char* key =
            library().lookup (&schema(), nullptr, &error, "service", service.c_str(), "account", account.c_str(), end);
        if (key == nullptr)
        {
            const auto why = take (error);
            return { {}, "The keyring did not give the saved API key. Unlock it and try again." + why };
        }
        Read result { key, {} };
        library().freePassword (key); // wipes it too
        return result;
    }

    std::string save (std::string_view presetId, std::string_view key) override
    {
        if (! library().isLoaded)
            return missing;
        const std::string account (presetId);
        std::string secret (key);
        const auto label = service + " API key (" + account + ")";
        Error* error = nullptr;
        const auto saved = library().store (&schema(), nullptr, label.c_str(), secret.c_str(), nullptr, &error,
                                            "service", service.c_str(), "account", account.c_str(), end);
        secret.assign (secret.size(), '\0');
        const auto why = take (error);
        return saved != 0 ? std::string() : "The keyring did not save the API key." + why;
    }

    std::string remove (std::string_view presetId) override
    {
        if (! library().isLoaded)
            return missing;
        const std::string account (presetId);
        Error* error = nullptr;
        library().clear (&schema(), nullptr, &error, "service", service.c_str(), "account", account.c_str(), end);
        const bool failed = error != nullptr; // removing none is no error
        const auto why = take (error);
        return failed ? "The keyring did not remove the API key." + why : std::string();
    }

private:
    struct Found
    {
        bool exists = false;
        std::string problem; // no keyring to look in
    };

    /** Looks without unlocking anything. */
    Found find (const std::string& account)
    {
        if (! library().isLoaded)
            return { false, missing };
        Error* error = nullptr;
        void* items = library().search (&schema(), 0, nullptr, &error, "service", service.c_str(), "account",
                                        account.c_str(), end);
        if (error != nullptr)
            return {
                false, "No keyring answers on this computer: start one, or set the environment variable." + take (error)
            };
        if (items == nullptr)
            return {};
        library().freeList (items, library().unref);
        return { true, {} };
    }

    /** The error's own words in brackets, or nothing. Frees it. */
    std::string take (Error* error)
    {
        if (error == nullptr)
            return {};
        auto text = error->message != nullptr ? " (" + std::string (error->message) + ")" : std::string();
        library().freeError (error);
        return text;
    }

    /** Loaded by the first call that needs it; every such call is on one thread (IKeyStore.h). */
    const Library& library()
    {
        if (loaded == nullptr)
            loaded = std::make_unique<Library> (libraryFile);
        return *loaded;
    }

    const std::string missing = "This computer cannot save keys: install libsecret, or set the environment variable.";
    const std::string service, libraryFile;
    std::unique_ptr<Library> loaded;
};
} // namespace

std::unique_ptr<agent::IKeyStore> systemKeyStore (std::string service, std::string linuxLibrary)
{
    return std::make_unique<SecretService> (std::move (service), std::move (linuxLibrary));
}

} // namespace synombie::storage

#endif
