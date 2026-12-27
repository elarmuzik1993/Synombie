#include "synombie/storage/SystemKeyStore.h"

#include <juce_core/juce_core.h>

#include <utility>

#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif

namespace synombie::storage
{

#if JUCE_MAC
namespace
{
/** Releases what a Core Foundation call made. */
template<typename Ref>
class Owned
{
public:
    explicit Owned (Ref r = nullptr) noexcept
        : ref (r)
    {
    }
    ~Owned()
    {
        if (ref != nullptr)
            CFRelease (ref);
    }
    Owned (const Owned&) = delete;
    Owned& operator= (const Owned&) = delete;

    [[nodiscard]] Ref get() const noexcept { return ref; }

private:
    Ref ref;
};

const UInt8* bytesOf (std::string_view text)
{
    return reinterpret_cast<const UInt8*> (text.data());
}

CFStringRef makeString (std::string_view text)
{
    return CFStringCreateWithBytes (nullptr, bytesOf (text), static_cast<CFIndex> (text.size()), kCFStringEncodingUTF8,
                                    false);
}

/** One plain sentence, or none when it went well. */
std::string sentenceFor (OSStatus status)
{
    switch (status)
    {
        case errSecSuccess:
            return {};
        case errSecUserCanceled:
        case errSecAuthFailed:
        case errSecInteractionNotAllowed:
            return "macOS did not let this program use the saved API key. Try again, and choose Always Allow when it "
                   "asks.";
        case errSecInvalidOwnerEdit:
            return "macOS lets only the program that saved this key change it. Remove it there, or in Keychain "
                   "Access.";
        default:
            break;
    }
    const Owned text (SecCopyErrorMessageString (status, nullptr));
    return "The macOS keychain refused (" + juce::String::fromCFString (text.get()).toStdString() + ", "
        + std::to_string (status) + ").";
}

class MacKeychain final : public agent::IKeyStore
{
public:
    explicit MacKeychain (std::string serviceName)
        : service (std::move (serviceName))
    {
    }

    [[nodiscard]] std::string about() const override
    {
        return "Kept in your Mac's keychain, for every DAW. macOS may ask for your login password: choose Always "
               "Allow.";
    }

    bool has (std::string_view presetId) override
    {
        const Query query (service, presetId);
        return SecItemCopyMatching (query.get(), nullptr) == errSecSuccess;
    }

    Read read (std::string_view presetId) override
    {
        const Query query (service, presetId);
        CFDictionarySetValue (query.get(), kSecReturnData, kCFBooleanTrue);
        CFTypeRef found = nullptr;
        const auto status = SecItemCopyMatching (query.get(), &found);
        const Owned data (static_cast<CFDataRef> (found));
        if (status == errSecItemNotFound)
            return {};
        if (status != errSecSuccess || data.get() == nullptr)
            return { {}, sentenceFor (status == errSecSuccess ? errSecDecode : status) };
        return { std::string (reinterpret_cast<const char*> (CFDataGetBytePtr (data.get())),
                              static_cast<std::size_t> (CFDataGetLength (data.get()))),
                 {} };
    }

    std::string save (std::string_view presetId, std::string_view key) override
    {
        const Owned data (CFDataCreate (nullptr, bytesOf (key), static_cast<CFIndex> (key.size())));
        const Query query (service, presetId);
        const Owned change (
            CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
        CFDictionarySetValue (change.get(), kSecValueData, data.get());
        const auto status = SecItemUpdate (query.get(), change.get());
        if (status != errSecItemNotFound)
            return sentenceFor (status);
        CFDictionarySetValue (query.get(), kSecValueData, data.get());
        return sentenceFor (SecItemAdd (query.get(), nullptr));
    }

    std::string remove (std::string_view presetId) override
    {
        const Query query (service, presetId);
        const auto status = SecItemDelete (query.get());
        return status == errSecItemNotFound ? std::string() : sentenceFor (status);
    }

private:
    /** The one entry of this preset, as every call names it. */
    class Query
    {
    public:
        Query (std::string_view serviceName, std::string_view presetId)
            : fields (CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                                 &kCFTypeDictionaryValueCallBacks))
        {
            const Owned name (makeString (serviceName)), account (makeString (presetId));
            CFDictionarySetValue (get(), kSecClass, kSecClassGenericPassword);
            CFDictionarySetValue (get(), kSecAttrService, name.get());
            CFDictionarySetValue (get(), kSecAttrAccount, account.get());
        }
        [[nodiscard]] CFMutableDictionaryRef get() const noexcept { return fields.get(); }

    private:
        Owned<CFMutableDictionaryRef> fields;
    };

    const std::string service;
};
} // namespace

std::unique_ptr<agent::IKeyStore> systemKeyStore (std::string service)
{
    return std::make_unique<MacKeychain> (std::move (service));
}
#else
std::unique_ptr<agent::IKeyStore> systemKeyStore (std::string)
{
    return nullptr;
}
#endif

} // namespace synombie::storage
