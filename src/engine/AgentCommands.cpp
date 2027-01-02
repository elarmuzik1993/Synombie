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

/** A word of a terminal's line. Only the paths, the headers and Codex's address have anything that needs quotes. */
std::string word (const std::string& text)
{
    return text.find_first_of (" ?&") != std::string::npos ? inQuotes (text) : text;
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

struct Names
{
    std::string_view shown;   // as the user knows it
    std::string_view label;   // what it calls itself to the server; appCalled() knows it
    std::string_view command; // in a terminal
    std::string_view page;
};

// No switch here has a default: the compiler names each place that a new app needs.
Names namesOf (AgentApp app)
{
    switch (app)
    {
        case AgentApp::claudeCode:
            return { "Claude Code", "claude-code", "claude", "https://claude.com/claude-code" };
        case AgentApp::antigravity:
            return { "Antigravity", "antigravity", "agy", "https://antigravity.google" };
        case AgentApp::codex:
            return { "Codex", "codex", "codex", "https://openai.com/codex" };
    }
    return {};
}

std::vector<std::string> codexPrograms (Platform platform)
{
    // ChatGPT.app's and VS Code's own copies first: one that npm installed needs node on the PATH, which a DAW lacks.
    switch (platform)
    {
        case Platform::macOS:
            return { "/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex",
                     "~/.vscode/extensions/*/bin/macos-aarch64/codex",
                     "~/.vscode/extensions/*/bin/macos-x86_64/codex",
                     "~/.local/bin/codex",
                     "/opt/homebrew/bin/codex",
                     "/usr/local/bin/codex" };
        case Platform::windows:
            return { "~/.vscode/extensions/*/bin/windows-x86_64/codex.exe", "~/.local/bin/codex.exe" };
        case Platform::other:
            break;
    }
    return { "~/.vscode/extensions/*/bin/linux-x86_64/codex", "~/.local/bin/codex", "/usr/local/bin/codex",
             "/usr/bin/codex" };
}
} // namespace

std::string_view nameOf (AgentApp app)
{
    return namesOf (app).shown;
}

std::vector<std::string> programsFor (AgentApp app, Platform platform)
{
    if (app == AgentApp::codex)
        return codexPrograms (platform);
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

Command addCommand (AgentApp app, const std::string& program, const std::string& url, const std::string& token)
{
    if (app == AgentApp::codex)
        return { program, "mcp", "add", serverName, "--url", net::addressWith (url, token, namesOf (app).label) };
    const auto header = "Authorization: Bearer " + token;
    const auto which = std::string (net::mcpAppHeader) + ": " + std::string (namesOf (app).label);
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
    if (app == AgentApp::antigravity)
        return { program, "mcp", "list" };
    return { program, "mcp", "get", serverName };
}

Command signInCheckCommand (AgentApp app, const std::string& program)
{
    if (app == AgentApp::claudeCode)
        return { program, "auth", "status" };
    if (app == AgentApp::codex)
        return { program, "login", "status" };
    return { program, "login", "--status" };
}

SignIn signInFrom (AgentApp app, int exitCode, const std::string& output)
{
    if (app == AgentApp::antigravity)
        return exitCode == 0                                 ? SignIn::yes
            : exitCode == 1 && has (output, "not signed in") ? SignIn::no
                                                             : SignIn::unknown;
    if (app == AgentApp::codex)
        return exitCode == 0                                 ? SignIn::yes
            : exitCode == 1 && has (output, "Not logged in") ? SignIn::no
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
    return namesOf (app).page;
}

bool isSetUp (AgentApp app, int exitCode, const std::string& output, const std::string& url, bool isOn,
              const std::string& token)
{
    if (exitCode != 0)
        return false;
    if (app == AgentApp::claudeCode) // "Connected" is its own check, made with the token it has
        return has (output, "User config") && has (output, url) && (! isOn || has (output, "Connected"));
    if (app == AgentApp::codex) // it does not say whether it gets through
        return has (output, "enabled: true")
            && has (output, token.empty() ? url + "?token=" : net::addressWith (url, token, namesOf (app).label));

    std::istringstream lines (output);
    for (std::string one; std::getline (lines, one);)
        if (has (one, serverName) && has (one, url))
            return true;
    return false;
}

std::string lineToCopy (AgentApp app, const std::string& program, Platform platform, const std::string& url,
                        const std::string& token)
{
    const auto run = ! program.empty() ? program : std::string (namesOf (app).command);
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
    if (name.starts_with ("codex")) // in `initialize` it is codex-mcp-client
        return AgentApp::codex;
    return std::nullopt;
}

} // namespace synombie::engine
