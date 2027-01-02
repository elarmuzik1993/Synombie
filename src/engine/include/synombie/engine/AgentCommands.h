#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace synombie::engine
{

/** The AI apps that SYNOMBIE can connect for the user (MCP-05). Each has a command of its own that adds an MCP
    server to its settings, so SYNOMBIE never writes those files. Everything here is pure: what to run, and what the
    answer means. AgentApps runs it. */
enum class AgentApp
{
    claudeCode,
    antigravity,
    codex
};
inline constexpr std::array agentApps { AgentApp::claudeCode, AgentApp::antigravity, AgentApp::codex };

enum class Platform
{
    macOS,
    windows,
    other // not "linux", which GCC defines as a macro
};

/** The program, then its arguments: never a shell's line, so nothing in them is interpreted. */
using Command = std::vector<std::string>;

/** As the user knows it. */
std::string_view nameOf (AgentApp app);

/** Where its command may be, the likeliest first. "~/" is the home folder and "*" any one folder. */
std::vector<std::string> programsFor (AgentApp app, Platform platform);

/** Codex can store no header, so its token and name go in the address (net::addressWith). */
Command addCommand (AgentApp app, const std::string& program, const std::string& url, const std::string& token);

/** For an app that refuses to add what it has already; none for one that replaces it. */
std::optional<Command> removeCommand (AgentApp app, const std::string& program);

/** Asks the app what it has; isSetUp() reads the answer. With `isOn` false, SYNOMBIE's endpoint does not run: the app
    cannot have reached it, so having the address is enough. Codex also shows the token it has: another than `token`,
    unless that is empty (not known yet), no longer works. */
Command lookCommand (AgentApp app, const std::string& program);
bool isSetUp (AgentApp app, int exitCode, const std::string& output, const std::string& url, bool isOn,
              const std::string& token = {});

/** Whether somebody is signed in to the app, as far as it says: an older one may not know the question. */
enum class SignIn
{
    unknown,
    no,
    yes
};

/** Asks the app; signInFrom() reads the answer, which may hold the user's email address: nobody keeps it. */
Command signInCheckCommand (AgentApp app, const std::string& program);
SignIn signInFrom (AgentApp app, int exitCode, const std::string& output);

/** Opens the browser and waits until the user has signed in there. */
Command signInCommand (AgentApp app, const std::string& program);

/** The page to get the app from. */
std::string_view pageOf (AgentApp app);

/** The same for a terminal, for when SYNOMBIE cannot run it. It holds the token: for the clipboard only. Without a
    program it names the command alone. */
std::string lineToCopy (AgentApp app, const std::string& program, Platform platform, const std::string& url,
                        const std::string& token);

/** The app that gives an MCP server this name, if it is one of these. */
std::optional<AgentApp> appCalled (std::string_view clientName);

} // namespace synombie::engine
