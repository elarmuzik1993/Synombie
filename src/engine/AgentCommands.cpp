#include "synombie/engine/AgentCommands.h"

#include "synombie/net/McpProtocol.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <sstream>

namespace synombie::engine
{

namespace
{
constexpr auto serverName = "synombie";

bool has (const std::string& text, std::string_view part)
{
    return text.find (part) != std::string::npos;
}

std::string inQuotes (const std::string& text)
{
    return "\"" + text + "\"";
}

/** A word of a terminal's line. Only the paths and the header have anything that needs quotes. */
std::string word (const std::string& text)
{
    return has (text, " ") ? inQuotes (text) : text;
}

std::string line (const Command& command, Platform platform)
{
    auto text = word (command.front());
    if (platform == Platform::windows && text.front() == '"')
        text = "& " + text; // or PowerShell prints it
    for (auto it = command.begin() + 1; it != command.end(); ++it)
        text += " " + word (*it);
    return text;
}
} // namespace

std::string_view nameOf (AgentApp app)
{
    return app == AgentApp::claudeCode ? "Claude Code" : "Antigravity";
}

std::vector<std::string> programsFor (AgentApp app, Platform platform)
{
    const bool claude = app == AgentApp::claudeCode;
    if (platform == Platform::windows)
        return { claude ? "~/.local/bin/claude.exe" : "~/.gemini/bin/agy.exe" };
    if (platform == Platform::macOS)
    {
        if (claude)
            return { "~/.local/bin/claude", "/opt/homebrew/bin/claude", "/usr/local/bin/claude",
                     // The desktop app's own copy, by version
                     "~/Library/Application Support/Claude/claude-code/*/*/claude.app/Contents/MacOS/claude" };
        return { "~/.gemini/bin/agy", "~/.local/bin/agy", "/opt/homebrew/bin/agy", "/usr/local/bin/agy" };
    }
    if (claude)
        return { "~/.local/bin/claude", "/usr/local/bin/claude", "/usr/bin/claude" };
    return { "~/.gemini/bin/agy", "~/.local/bin/agy", "/usr/local/bin/agy", "/usr/bin/agy" };
}

/** What the app calls itself to the server; appCalled() knows it. */
static std::string_view labelOf (AgentApp app)
{
    return app == AgentApp::claudeCode ? "claude-code" : "antigravity";
}

Command addCommand (AgentApp app, const std::string& program, const std::string& url, const std::string& token)
{
    const auto header = "Authorization: Bearer " + token;
    const auto which = std::string (net::mcpAppHeader) + ": " + std::string (labelOf (app));
    if (app == AgentApp::claudeCode) // scope user: in every folder, not only the one it runs in
        return { program,    "mcp", "add",      "--scope", "user",     "--transport", "http",
                 serverName, url,   "--header", header,    "--header", which };
    return { program, "mcp", "add", "--header", header, "--header", which, serverName, url };
}

std::optional<Command> removeCommand (AgentApp app, const std::string& program)
{
    if (app == AgentApp::claudeCode)
        return Command { program, "mcp", "remove", "--scope", "user", serverName };
    return std::nullopt;
}

Command lookCommand (AgentApp app, const std::string& program)
{
    if (app == AgentApp::claudeCode)
        return { program, "mcp", "get", serverName };
    return { program, "mcp", "list" };
}

Command signInCheckCommand (AgentApp app, const std::string& program)
{
    if (app == AgentApp::claudeCode)
        return { program, "auth", "status" };
    return { program, "login", "--status" };
}

SignIn signInFrom (AgentApp app, int exitCode, const std::string& output)
{
    if (app == AgentApp::antigravity)
        return exitCode == 0                                 ? SignIn::yes
            : exitCode == 1 && has (output, "not signed in") ? SignIn::no
                                                             : SignIn::unknown;

    const auto first = output.find ('{');
    const auto last = output.rfind ('}');
    if (first == std::string::npos || last == std::string::npos || last < first)
        return SignIn::unknown;
    const auto answer = nlohmann::json::parse (output.substr (first, last - first + 1), nullptr, false);
    if (! answer.is_object()) // what does not parse is none either
        return SignIn::unknown;
    const auto is = answer.find ("loggedIn");
    if (is == answer.end() || ! is->is_boolean())
        return SignIn::unknown;
    return is->get<bool>() ? SignIn::yes : SignIn::no;
}

Command signInCommand (AgentApp app, const std::string& program)
{
    if (app == AgentApp::claudeCode)
        return { program, "auth", "login" };
    return { program, "login" };
}

std::string_view pageOf (AgentApp app)
{
    return app == AgentApp::claudeCode ? "https://claude.com/claude-code" : "https://antigravity.google";
}

bool isSetUp (AgentApp app, int exitCode, const std::string& output, const std::string& url, bool isOn)
{
    if (exitCode != 0)
        return false;
    if (app == AgentApp::claudeCode) // "Connected" is its own check, made with the token it has
        return has (output, "User config") && has (output, url) && (! isOn || has (output, "Connected"));

    std::istringstream lines (output);
    for (std::string one; std::getline (lines, one);)
        if (has (one, serverName) && has (one, url))
            return true;
    return false;
}

std::string lineToCopy (AgentApp app, const std::string& program, Platform platform, const std::string& url,
                        const std::string& token)
{
    const auto run = ! program.empty() ? program : std::string (app == AgentApp::claudeCode ? "claude" : "agy");
    const auto add = line (addCommand (app, run, url, token), platform);
    if (const auto remove = removeCommand (app, run))
        return line (*remove, platform) + "; " + add; // the first may find nothing to remove
    return add;
}

std::optional<AgentApp> appCalled (std::string_view clientName)
{
    std::string name (clientName);
    std::transform (name.begin(), name.end(), name.begin(),
                    [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });
    if (name == "claude-code")
        return AgentApp::claudeCode;
    if (name.starts_with ("antigravity"))
        return AgentApp::antigravity;
    return std::nullopt;
}

} // namespace synombie::engine
