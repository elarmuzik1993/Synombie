// The token agents show (NFR-07) and the switch that is remembered (MCP-06), docs/plans/2026-12-28-mcp-for-agents.md.
#include "synombie/engine/McpTools.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/storage/McpToken.h"
#include "synombie/storage/UserSettings.h"

#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

#if ! JUCE_WINDOWS
#include <sys/stat.h>
#endif

using namespace synombie;
using Catch::Matchers::ContainsSubstring;

namespace
{
struct TemporaryFolder
{
    TemporaryFolder() { REQUIRE (folder.createDirectory().wasOk()); }
    ~TemporaryFolder() { folder.deleteRecursively(); }
    juce::File file (const char* name) const { return folder.getChildFile (name); }

    const juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                  .getChildFile ("synombie-token-" + juce::Uuid().toString());
};

bool startsWithin (engine::SynthProcessor& p, int milliseconds)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    while (! p.getMcpHub().getServer().isRunning() && std::chrono::steady_clock::now() < end)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    return p.getMcpHub().getServer().isRunning();
}
} // namespace

TEST_CASE ("the token is made once and kept, for this user only (NFR-07)", "[storage][mcp][token]")
{
    const TemporaryFolder temp;
    const auto file = temp.file ("new folder/mcp-token");
    storage::McpToken first (file);
    CHECK (first.current().empty());
    CHECK_FALSE (file.exists()); // nothing until it is needed

    REQUIRE (first.prepare().empty());
    const auto token = first.current();
    CHECK (token.size() == 64); // 32 bytes as hex
    CHECK (token.find_first_not_of ("0123456789abcdef") == std::string::npos);
    CHECK (first.prepare().empty());
    CHECK (first.current() == token);

    storage::McpToken later (file); // the DAW was closed and opened
    REQUIRE (later.prepare().empty());
    CHECK (later.current() == token);

    const auto isPrivate = [&file]
    {
#if JUCE_WINDOWS
        return file.existsAsFile(); // the folder decides, and AppData is the user's
#else
        struct stat info
        {
        };
        return ::stat (file.getFullPathName().toRawUTF8(), &info) == 0 && (info.st_mode & 0777) == 0600;
#endif
    };
    CHECK (isPrivate());

    REQUIRE (later.renew().empty());
    CHECK (later.current() != token);
    CHECK (isPrivate());
    CHECK (file.getParentDirectory().getNumberOfChildFiles (juce::File::findFiles) == 1); // nothing left beside it
    REQUIRE (first.prepare().empty());
    CHECK (first.current() == later.current());

    for (const auto* damaged : { "", "short", "Z0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcde" })
    {
        REQUIRE (file.replaceWithText (damaged));
        storage::McpToken repaired (file);
        REQUIRE (repaired.prepare().empty());
        CHECK (repaired.current().size() == 64);
        CHECK (file.loadFileAsString().toStdString() == repaired.current());
    }
}

TEST_CASE ("many starts at once end up with one token", "[storage][mcp][token]")
{
    for (int round = 0; round < 25; ++round)
    {
        const TemporaryFolder temp;
        std::array<std::string, 8> tokens;
        std::array<std::thread, 8> starts;
        std::atomic<bool> go { false };
        for (std::size_t i = 0; i < starts.size(); ++i)
            starts[i] = std::thread (
                [&, i]
                {
                    storage::McpToken token (temp.file ("mcp-token"));
                    while (! go)
                        std::this_thread::yield();
                    if (token.prepare().empty())
                        tokens[i] = token.current();
                });
        go = true;
        for (auto& start : starts)
            start.join();
        CHECK (tokens[0].size() == 64);
        for (const auto& token : tokens)
            CHECK (token == tokens[0]);
        CHECK (temp.folder.getNumberOfChildFiles (juce::File::findFiles) == 1);
    }
}

TEST_CASE ("a token the user sets goes first, and one that cannot be kept is said", "[storage][mcp][token]")
{
    const TemporaryFolder temp;
    const std::string mine (24, 'm');
    storage::McpToken fixed (temp.file ("mcp-token"), mine);
    CHECK (fixed.prepare().empty());
    CHECK (fixed.current() == mine);
    CHECK_THAT (fixed.renew(), ContainsSubstring ("SYNOMBIE_MCP_TOKEN"));
    CHECK (fixed.current() == mine);
    CHECK_FALSE (temp.file ("mcp-token").exists());

    storage::McpToken tooShort (temp.file ("mcp-token"), "guess me");
    CHECK (tooShort.prepare().empty());
    CHECK (tooShort.current().size() == 64);

    REQUIRE (temp.file ("a file").replaceWithText ("x"));
    storage::McpToken nowhere (temp.file ("a file").getChildFile ("mcp-token"));
    CHECK_THAT (nowhere.prepare(), ContainsSubstring ("cannot be"));
    CHECK (nowhere.current().empty());
}

TEST_CASE ("MCP is off until switched on, then on for every later instance (MCP-06)", "[storage][mcp][engine][token]")
{
    const TemporaryFolder temp;
    const auto settingsFile = temp.file ("settings.json"), tokenFile = temp.file ("mcp-token");
    const auto make = [&] // as after a restart: everything is read again
    {
        const auto settings = std::make_shared<storage::UserSettings> (settingsFile);
        return std::make_unique<engine::SynthProcessor> (
            settings, nullptr, nullptr, std::make_shared<engine::KeyRing>(),
            std::make_shared<engine::McpHub> (settings, std::make_shared<storage::McpToken> (tokenFile)));
    };
    auto p = make();
    CHECK_FALSE (startsWithin (*p, 100)); // a fresh install opens no port
    CHECK_FALSE (tokenFile.exists());

    p->getMcpHub().switchOn (true);
    if (! p->getMcpHub().getServer().isRunning())
        SKIP ("ports 47800 to 47809 are all taken here");
    CHECK (p->getMcpHub().getProblem().isEmpty());
    const auto token = p->getMcpHub().getToken();

    // Nothing the user may give away holds it.
    engine::McpTools tools (p->getPatchBinding(), storage::PresetLibrary (temp.file ("Library")));
    REQUIRE_FALSE (tools.call ("save_preset", R"({"name":"Shared"})").isError);
    juce::MemoryBlock project;
    p->getStateInformation (project);
    REQUIRE (temp.file ("project").replaceWithData (project.getData(), project.getSize()));
    int searched = 0;
    for (const auto& file : temp.folder.findChildFiles (juce::File::findFiles, true))
    {
        if (file == tokenFile)
            continue;
        juce::MemoryBlock bytes;
        REQUIRE (file.loadFileAsData (bytes));
        INFO (file.getFullPathName());
        CHECK (std::string_view (static_cast<const char*> (bytes.getData()), bytes.getSize()).find (token)
               == std::string_view::npos);
        ++searched;
    }
    CHECK (searched >= 3); // the settings, the project and the preset

    p.reset();
    p = make();
    CHECK_FALSE (p->getMcpHub().getServer().isRunning()); // not while the host is still making it
    CHECK (startsWithin (*p, 5000));
    CHECK (p->getMcpHub().getToken() == token); // so the line pasted before still works

    p->getMcpHub().switchOn (false);
    p.reset();
    p = make();
    CHECK_FALSE (startsWithin (*p, 100));

    // Closed before it came to start: nothing is left to run.
    p->getMcpHub().switchOn (true);
    p.reset();
    make().reset();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
}

TEST_CASE ("MCP stays off, and says why, when its token cannot be kept", "[mcp][engine][token]")
{
    const TemporaryFolder temp;
    REQUIRE (temp.file ("a file").replaceWithText ("x"));
    const auto settings = std::make_shared<storage::UserSettings>();
    engine::SynthProcessor p (
        settings, nullptr, nullptr, std::make_shared<engine::KeyRing>(),
        std::make_shared<engine::McpHub> (
            settings, std::make_shared<storage::McpToken> (temp.file ("a file").getChildFile ("mcp-token"))));
    p.getMcpHub().switchOn (true);
    CHECK_FALSE (p.getMcpHub().getServer().isRunning());
    CHECK (p.getMcpHub().getProblem().contains ("token cannot be"));
    CHECK_FALSE (settings->isMcpOn());
}
