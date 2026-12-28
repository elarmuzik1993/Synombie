#include "synombie/storage/SystemKeyStore.h"

#include <juce_core/juce_core.h>

#if JUCE_WINDOWS

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// clang-format off
    #include <windows.h>
    #include <wincred.h> // needs windows.h before it
// clang-format on

#include <utility>

namespace synombie::storage
{

namespace
{
std::string refused (DWORD error)
{
    return "Windows Credential Manager refused (error " + std::to_string (error) + ").";
}

class CredentialManager final : public agent::IKeyStore
{
public:
    explicit CredentialManager (std::string serviceName)
        : service (std::move (serviceName))
    {
    }

    [[nodiscard]] std::string about() const override
    {
        return "Kept in Windows Credential Manager, for every DAW. Other programs you run could read it.";
    }

    bool has (std::string_view presetId) override
    {
        auto key = read (presetId).key; // there is no way to look without it
        const bool found = ! key.empty();
        SecureZeroMemory (key.data(), key.size());
        return found;
    }

    Read read (std::string_view presetId) override
    {
        const auto name = nameOf (presetId);
        PCREDENTIALW found = nullptr;
        if (CredReadW (name.c_str(), CRED_TYPE_GENERIC, 0, &found) == FALSE)
        {
            const auto error = GetLastError();
            return { {}, error == ERROR_NOT_FOUND ? std::string() : refused (error) };
        }
        Read result;
        if (found->CredentialBlob != nullptr)
        {
            result.key.assign (reinterpret_cast<const char*> (found->CredentialBlob), found->CredentialBlobSize);
            SecureZeroMemory (found->CredentialBlob, found->CredentialBlobSize);
        }
        CredFree (found);
        return result;
    }

    std::string save (std::string_view presetId, std::string_view key) override
    {
        if (key.size() > CRED_MAX_CREDENTIAL_BLOB_SIZE)
            return "That is too long for Windows Credential Manager to keep.";

        auto name = nameOf (presetId);
        std::string secret (key);
        CREDENTIALW credential {};
        credential.Type = CRED_TYPE_GENERIC;
        credential.TargetName = name.data();
        credential.CredentialBlob = reinterpret_cast<LPBYTE> (secret.data());
        credential.CredentialBlobSize = static_cast<DWORD> (secret.size());
        credential.Persist = CRED_PERSIST_LOCAL_MACHINE; // this user's, on this computer
        const auto error = CredWriteW (&credential, 0) == FALSE ? GetLastError() : ERROR_SUCCESS;
        SecureZeroMemory (secret.data(), secret.size());
        return error == ERROR_SUCCESS ? std::string() : refused (error);
    }

    std::string remove (std::string_view presetId) override
    {
        if (CredDeleteW (nameOf (presetId).c_str(), CRED_TYPE_GENERIC, 0) != FALSE)
            return {};
        const auto error = GetLastError();
        return error == ERROR_NOT_FOUND ? std::string() : refused (error);
    }

private:
    /** As Credential Manager lists it: "SYNOMBIE/openrouter". */
    [[nodiscard]] std::wstring nameOf (std::string_view presetId) const
    {
        return juce::String (service + "/" + std::string (presetId)).toWideCharPointer();
    }

    const std::string service;
};
} // namespace

std::unique_ptr<agent::IKeyStore> systemKeyStore (std::string service, std::string)
{
    return std::make_unique<CredentialManager> (std::move (service));
}

} // namespace synombie::storage

#endif
