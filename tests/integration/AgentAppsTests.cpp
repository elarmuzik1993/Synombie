// Connecting an AI app with its own setup command (MCP-05). No test here runs a real claude or agy.
#include "synombie/engine/AgentCommands.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <string>

using namespace synombie::engine;
using Catch::Matchers::StartsWith;

namespace
{
const std::string url = "http://127.0.0.1:47800/mcp";
} // namespace

TEST_CASE ("each app is connected with its own command (MCP-05)", "[agents]")
{
    CHECK (addCommand (AgentApp::claudeCode, "/c", url, "T")
           == Command { "/c", "mcp", "add", "--scope", "user", "--transport", "http", "synombie", url, "--header",
                        "Authorization: Bearer T" });
    CHECK (addCommand (AgentApp::antigravity, "/a", url, "T")
           == Command { "/a", "mcp", "add", "--header", "Authorization: Bearer T", "synombie", url });
    CHECK (removeCommand (AgentApp::claudeCode, "/c")
           == Command { "/c", "mcp", "remove", "--scope", "user", "synombie" });
    CHECK_FALSE (removeCommand (AgentApp::antigravity, "/a").has_value()); // adding replaces the old one
    CHECK (lookCommand (AgentApp::claudeCode, "/c") == Command { "/c", "mcp", "get", "synombie" });
    CHECK (lookCommand (AgentApp::antigravity, "/a") == Command { "/a", "mcp", "list" });
}

TEST_CASE ("an app counts as set up only for this address, in every folder (MCP-05)", "[agents]")
{
    const auto claude = [] (const std::string& scope, const std::string& status)
    { return "synombie:\n  Scope: " + scope + "\n  Status: " + status + "\n  URL: " + url + "\n"; };
    CHECK (isSetUp (AgentApp::claudeCode, 0, claude ("User config", "Connected"), url));
    CHECK_FALSE (isSetUp (AgentApp::claudeCode, 0, claude ("Local config", "Connected"), url));
    CHECK_FALSE (isSetUp (AgentApp::claudeCode, 0, claude ("User config", "Failed to connect"), url));
    CHECK_FALSE (isSetUp (AgentApp::claudeCode, 1, claude ("User config", "Connected"), url));

    CHECK (isSetUp (AgentApp::antigravity, 0, "NAME TYPE\nsynombie  http  enabled  " + url, url));
    CHECK_FALSE (isSetUp (AgentApp::antigravity, 0, "synombie  http  enabled  http://127.0.0.1:47801/mcp", url));
    CHECK_FALSE (isSetUp (AgentApp::antigravity, 0, "synombie  http  enabled  x\nother  http  enabled  " + url, url));
}

TEST_CASE ("the line to copy works as pasted (MCP-05)", "[agents]")
{
    CHECK (lineToCopy (AgentApp::antigravity, "/Users/A B/.gemini/bin/agy", Platform::macOS, url, "T")
           == "\"/Users/A B/.gemini/bin/agy\" mcp add --header \"Authorization: Bearer T\" synombie " + url);
    CHECK (lineToCopy (AgentApp::claudeCode, "/c", Platform::macOS, url, "T")
           == "/c mcp remove --scope user synombie; /c mcp add --scope user --transport http synombie " + url
                  + " --header \"Authorization: Bearer T\"");
    CHECK_THAT (lineToCopy (AgentApp::claudeCode, {}, Platform::macOS, url, "T"), StartsWith ("claude mcp remove"));
    CHECK_THAT (lineToCopy (AgentApp::antigravity, {}, Platform::other, url, "T"), StartsWith ("agy mcp add"));
    CHECK_THAT (lineToCopy (AgentApp::antigravity, "C:\\A B\\agy.exe", Platform::windows, url, "T"),
                StartsWith ("& \"C:\\A B\\agy.exe\" mcp add")); // PowerShell runs a quoted program only so
}

TEST_CASE ("an app is known by the name it gives the server (MCP-05)", "[agents]")
{
    CHECK (appCalled ("claude-code") == AgentApp::claudeCode);
    CHECK (appCalled ("Antigravity-client") == AgentApp::antigravity);
    CHECK_FALSE (appCalled ("codex").has_value());
    CHECK_FALSE (appCalled ("").has_value());
}

TEST_CASE ("each app is looked for where its installer puts it (MCP-05)", "[agents]")
{
    for (const auto platform : { Platform::macOS, Platform::windows, Platform::other })
        for (const auto app : agentApps)
            CHECK_FALSE (programsFor (app, platform).empty());
    CHECK (programsFor (AgentApp::antigravity, Platform::macOS).front() == "~/.gemini/bin/agy");
    CHECK (programsFor (AgentApp::claudeCode, Platform::macOS).back()
           == "~/Library/Application Support/Claude/claude-code/*/*/claude.app/Contents/MacOS/claude");
    CHECK (programsFor (AgentApp::claudeCode, Platform::windows).front() == "~/.local/bin/claude.exe");
}
