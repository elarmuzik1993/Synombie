#include "synombie/storage/McpToken.h"

#include "synombie/storage/UserSettings.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <random>
#include <system_error>
#include <utility>

#if ! JUCE_WINDOWS
#include <fcntl.h>
#include <unistd.h>
#endif

namespace synombie::storage
{

namespace
{
constexpr std::size_t tokenLength = 64;   // 32 bytes as hex
constexpr std::size_t shortestFixed = 16; // of one the user sets

/** 32 random bytes as hex, from the system's random source. */
std::string makeToken()
{
    std::random_device source;
    static constexpr char digits[] = "0123456789abcdef";
    std::string text;
    for (int word = 0; word < 8; ++word)
    {
        auto bits = static_cast<std::uint32_t> (source());
        for (int nibble = 0; nibble < 8; ++nibble, bits >>= 4)
            text += digits[bits & 0xfu];
    }
    return text;
}

bool isToken (const std::string& text)
{
    return text.size() == tokenLength
        && std::all_of (text.begin(), text.end(),
                        [] (char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

/** The file's text, empty when there is no file, or nothing when it is there but cannot be read. */
std::optional<std::string> read (const juce::File& file)
{
    if (! file.exists())
        return std::string();
    juce::FileInputStream in (file);
    if (! in.openedOk())
        return std::nullopt;
    return in.readEntireStreamAsString().trim().toStdString();
}

std::filesystem::path pathOf (const juce::File& file)
{
#if JUCE_WINDOWS
    return { file.getFullPathName().toWideCharPointer() };
#else
    return { file.getFullPathName().toRawUTF8() };
#endif
}

/** Makes a file that only this user can read, from its first byte on. */
bool writeNew (const juce::File& file, const std::string& text)
{
#if JUCE_WINDOWS
    return file.replaceWithText (juce::String (text)); // AppData is the user's own: files there inherit that
#else
    const auto handle =
        ::open (file.getFullPathName().toRawUTF8(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, S_IRUSR | S_IWUSR);
    if (handle < 0)
        return false;
    const auto written = ::write (handle, text.data(), text.size());
    return ::close (handle) == 0 && written == static_cast<ssize_t> (text.size());
#endif
}

/** Puts `text` in the file, whole: no reader sees half of it. Unless it `replaces`, a file that is there already
    stays, and that counts as done: another DAW was first. */
bool write (const juce::File& file, const std::string& text, bool replaces)
{
    if (! file.getParentDirectory().createDirectory().wasOk())
        return false;
    const auto next = file.getSiblingFile (file.getFileName() + "." + juce::Uuid().toString());
    std::error_code error;
    bool done = writeNew (next, text);
    if (done && ! replaces)
    {
        std::filesystem::create_hard_link (pathOf (next), pathOf (file), error); // refused when the file is there
        replaces = error && ! file.exists();                                     // a disk without hard links
    }
    if (done && replaces)
    {
        std::filesystem::rename (pathOf (next), pathOf (file), error);
        done = ! error;
    }
    next.deleteFile();
    return done;
}
} // namespace

McpToken::McpToken (juce::File tokenFile, std::string fixedToken)
    : file (std::move (tokenFile)),
      isFixed (fixedToken.size() >= shortestFixed)
{
    if (isFixed)
        token = std::move (fixedToken);
}

juce::File McpToken::defaultFile()
{
    return UserSettings::defaultFile().getSiblingFile ("mcp-token");
}

std::shared_ptr<McpToken> McpToken::shared()
{
    struct OnDefaultFile : McpToken
    {
        OnDefaultFile()
            : McpToken (defaultFile(),
                        juce::SystemStats::getEnvironmentVariable ("SYNOMBIE_MCP_TOKEN", {}).trim().toStdString())
        {
        }
    };
    // As UserSettings::shared(): JUCE counts the holders under a lock.
    const auto holder = std::make_shared<juce::SharedResourcePointer<OnDefaultFile>>();
    return { holder, &holder->get() };
}

std::string McpToken::current() const
{
    const std::scoped_lock lock (mutex);
    return token;
}

std::string McpToken::prepare()
{
    return isFixed ? std::string() : readOrMake (false);
}

std::string McpToken::renew()
{
    return isFixed ? "The token comes from SYNOMBIE_MCP_TOKEN: change it there." : readOrMake (true);
}

std::string McpToken::readOrMake (bool replace)
{
    if (file == juce::File())
    {
        const std::scoped_lock lock (mutex);
        if (replace || token.empty())
            token = makeToken();
        return {};
    }

    const auto cannot = [this] (const char* what)
    { return std::string ("The MCP token cannot be ") + what + ": " + file.getFullPathName().toStdString(); };
    const bool wasThere = file.exists(); // one that appears from here on is another DAW's, and stays
    auto kept = read (file);
    if (! kept && ! replace)
        return cannot ("read");
    if (replace || ! isToken (*kept)) // there is none, or the file is damaged
    {
        if (! write (file, makeToken(), replace || wasThere))
            return cannot ("saved");
        kept = read (file); // two DAWs starting together end up with one token: the first one's
        if (! kept || ! isToken (*kept))
            return cannot ("read");
    }
    const std::scoped_lock lock (mutex);
    token = std::move (*kept);
    return {};
}

} // namespace synombie::storage
