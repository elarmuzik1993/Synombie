// Connecting an AI app with its own setup command (MCP-05). No test here runs a real claude, agy or codex.
#include "fakes/FakeCommandRunner.h"
#include "synombie/engine/AgentApps.h"
#include "synombie/engine/AgentCommands.h"
#include "synombie/engine/SystemCommandRunner.h"

#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <utility>

using namespace synombie::engine;
using Catch::Matchers::StartsWith;

namespace
{
const std::string url = "http://127.0.0.1:47800/mcp";
const std::string token = "made-up-token";
const auto codexAddress = url + "?token=T&app=codex"; // it can store no header

using State = AgentApps::Status::State;
using Runner = synombie::test::FakeCommandRunner;
using Result = ICommandRunner::Result;

/** Waits for the worker to be done with the app. */
AgentApps::Status settled (const AgentApps& apps, AgentApp app)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    auto now = apps.status (app);
    while ((now.state == State::looking || now.state == State::working || now.signingIn)
           && std::chrono::steady_clock::now() < until)
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
        now = apps.status (app);
    }
    return now;
}

/** The apps on a fake runner, already looked for. */
struct Connecting
{
    Connecting()
    {
        apps.look ({}, false);
        settled (apps, AgentApp::claudeCode);
        settled (apps, AgentApp::antigravity);
        settled (apps, AgentApp::codex);
    }

    AgentApps::Status connect (AgentApp app)
    {
        apps.connect (app, url, token);
        return settled (apps, app);
    }

    std::shared_ptr<Runner::State> runner = std::make_shared<Runner::State>();
    AgentApps apps { std::make_unique<Runner> (runner) };
};

const Result ended { true, false, 0, {} };
const Result hasItAlready { true, false, 1, "MCP server synombie already exists in user config" };
} // namespace

TEST_CASE ("each app is connected with its own command (MCP-05)", "[agents]")
{
    CHECK (addCommand (AgentApp::claudeCode, "/c", url, "T")
           == Command { "/c", "mcp", "add", "--scope", "user", "--transport", "http", "synombie", url, "--header",
                        "Authorization: Bearer T", "--header", "X-Synombie-App: claude-code" });
    CHECK (addCommand (AgentApp::antigravity, "/a", url, "T")
           == Command { "/a", "mcp", "add", "--header", "Authorization: Bearer T", "--header",
                        "X-Synombie-App: antigravity", "synombie", url });
    CHECK (removeCommand (AgentApp::claudeCode, "/c")
           == Command { "/c", "mcp", "remove", "--scope", "user", "synombie" });
    CHECK_FALSE (removeCommand (AgentApp::antigravity, "/a").has_value()); // adding replaces the old one
    CHECK (lookCommand (AgentApp::claudeCode, "/c") == Command { "/c", "mcp", "get", "synombie" });
    CHECK (lookCommand (AgentApp::antigravity, "/a") == Command { "/a", "mcp", "list" });

    CHECK (addCommand (AgentApp::codex, "/x", url, "T")
           == Command { "/x", "mcp", "add", "synombie", "--url", codexAddress });
    CHECK_FALSE (removeCommand (AgentApp::codex, "/x").has_value()); // adding replaces the old one
    CHECK (lookCommand (AgentApp::codex, "/x") == Command { "/x", "mcp", "get", "synombie" });
}

TEST_CASE ("an app counts as set up only for this address, in every folder (MCP-05)", "[agents]")
{
    const auto claude = [] (const std::string& scope, const std::string& status)
    { return "synombie:\n  Scope: " + scope + "\n  Status: " + status + "\n  URL: " + url + "\n"; };
    CHECK (isSetUp (AgentApp::claudeCode, 0, claude ("User config", "Connected"), url, true));
    CHECK_FALSE (isSetUp (AgentApp::claudeCode, 0, claude ("Local config", "Connected"), url, true));
    CHECK_FALSE (isSetUp (AgentApp::claudeCode, 0, claude ("User config", "Failed to connect"), url, true));
    CHECK_FALSE (isSetUp (AgentApp::claudeCode, 1, claude ("User config", "Connected"), url, true));
    // With the endpoint off it cannot connect: having the address is enough
    CHECK (isSetUp (AgentApp::claudeCode, 0, claude ("User config", "Failed to connect"), url, false));
    CHECK_FALSE (isSetUp (AgentApp::claudeCode, 0, claude ("Local config", "Failed to connect"), url, false));

    CHECK (isSetUp (AgentApp::antigravity, 0, "NAME TYPE\nsynombie  http  enabled  " + url, url, true));
    CHECK_FALSE (isSetUp (AgentApp::antigravity, 0, "synombie  http  enabled  http://127.0.0.1:47801/mcp", url, true));
    CHECK_FALSE (
        isSetUp (AgentApp::antigravity, 0, "synombie  http  enabled  x\nother  http  enabled  " + url, url, true));

    const auto codex = [] (const std::string& at, const std::string& on)
    { return "synombie\n  enabled: " + on + "\n  transport: streamable_http\n  url: " + at + "\n"; };
    CHECK (isSetUp (AgentApp::codex, 0, codex (codexAddress, "true"), url, true));
    CHECK (isSetUp (AgentApp::codex, 0, codex (codexAddress, "true"), url, false));
    CHECK_FALSE (isSetUp (AgentApp::codex, 0, codex (codexAddress, "false"), url, true));
    CHECK_FALSE (isSetUp (AgentApp::codex, 0, "synombie (disabled)\n", url, true));
    CHECK_FALSE (
        isSetUp (AgentApp::codex, 0, codex ("http://127.0.0.1:47801/mcp?token=T&app=codex", "true"), url, true));
    CHECK_FALSE (isSetUp (AgentApp::codex, 0, codex (url, "true"), url, true)); // by hand, with no token in it
    CHECK (isSetUp (AgentApp::codex, 0, codex (codexAddress, "true"), url, true, "T"));
    CHECK_FALSE (isSetUp (AgentApp::codex, 0, codex (codexAddress, "true"), url, true, "T2")); // it has an old one
    CHECK_FALSE (isSetUp (AgentApp::codex, 0, codex (url + "?token=T2&app=codex", "true"), url, true, "T"));
    CHECK_FALSE (isSetUp (AgentApp::codex, 1, "Error: No MCP server named 'synombie' found.", url, true));
}

TEST_CASE ("each app is asked for its sign-in, and signed in, by its own command (MCP-05)", "[agents]")
{
    CHECK (signInCheckCommand (AgentApp::claudeCode, "/c") == Command { "/c", "auth", "status" });
    CHECK (signInCheckCommand (AgentApp::antigravity, "/a") == Command { "/a", "login", "--status" });
    CHECK (signInCommand (AgentApp::claudeCode, "/c") == Command { "/c", "auth", "login" });
    CHECK (signInCommand (AgentApp::antigravity, "/a") == Command { "/a", "login" });
    CHECK (signInCheckCommand (AgentApp::codex, "/x") == Command { "/x", "login", "status" });
    CHECK (signInCommand (AgentApp::codex, "/x") == Command { "/x", "login" });
    for (const auto app : agentApps)
        CHECK_THAT (std::string (pageOf (app)), StartsWith ("https://"));
}

TEST_CASE ("signed in or out only when the app says so (MCP-05)", "[agents]")
{
    constexpr auto claude = AgentApp::claudeCode;
    CHECK (signInFrom (claude, 0, R"({"loggedIn": true, "email": "someone@example.com"})") == SignIn::yes);
    CHECK (signInFrom (claude, 1, R"({"loggedIn": false, "authMethod": "none"})") == SignIn::no);
    CHECK (signInFrom (claude, 0, "a warning\n{\"loggedIn\": true}\n") == SignIn::yes);
    CHECK (signInFrom (claude, 1, "error: unknown command 'auth'") == SignIn::unknown);
    CHECK (signInFrom (claude, 0, R"({"loggedIn": "true"})") == SignIn::unknown);
    CHECK (signInFrom (claude, 0, R"({"loggedIn": tr)") == SignIn::unknown);
    CHECK (signInFrom (claude, 0, "} {") == SignIn::unknown);
    CHECK (signInFrom (claude, 0, "") == SignIn::unknown);

    constexpr auto agy = AgentApp::antigravity;
    CHECK (signInFrom (agy, 0, "anything") == SignIn::yes);
    CHECK (signInFrom (agy, 1, "Error: not signed in; run 'agy login' to sign in") == SignIn::no);
    CHECK (signInFrom (agy, 1, "Error: no network") == SignIn::unknown);
    CHECK (signInFrom (agy, 2, "Usage: agy login [flags]") == SignIn::unknown);

    constexpr auto codex = AgentApp::codex;
    CHECK (signInFrom (codex, 0, "Logged in using ChatGPT") == SignIn::yes);
    CHECK (signInFrom (codex, 1, "Not logged in") == SignIn::no);
    CHECK (signInFrom (codex, 1, "Error: failed to load bootstrap configuration") == SignIn::unknown);
    CHECK (signInFrom (codex, 2, "error: unrecognized subcommand 'status'") == SignIn::unknown);
}

TEST_CASE ("the line to copy works as pasted (MCP-05)", "[agents]")
{
    CHECK (lineToCopy (AgentApp::antigravity, "/Users/A B/.gemini/bin/agy", Platform::macOS, url, "T")
           == "\"/Users/A B/.gemini/bin/agy\" mcp add --header \"Authorization: Bearer T\" "
              "--header \"X-Synombie-App: antigravity\" synombie "
               + url);
    CHECK (lineToCopy (AgentApp::claudeCode, "/c", Platform::macOS, url, "T")
           == "/c mcp remove --scope user synombie; /c mcp add --scope user --transport http synombie " + url
               + " --header \"Authorization: Bearer T\" --header \"X-Synombie-App: claude-code\"");
    CHECK_THAT (lineToCopy (AgentApp::claudeCode, {}, Platform::macOS, url, "T"), StartsWith ("claude mcp remove"));
    CHECK_THAT (lineToCopy (AgentApp::antigravity, {}, Platform::other, url, "T"), StartsWith ("agy mcp add"));
    CHECK_THAT (lineToCopy (AgentApp::antigravity, "C:\\A B\\agy.exe", Platform::windows, url, "T"),
                StartsWith ("& \"C:\\A B\\agy.exe\" mcp add")); // PowerShell runs a quoted program only so
    CHECK (lineToCopy (AgentApp::codex, "/x", Platform::macOS, url, "T")
           == "/x mcp add synombie --url \"" + codexAddress + "\""); // a shell would act on ? and &
    CHECK_THAT (lineToCopy (AgentApp::codex, {}, Platform::other, url, "T"), StartsWith ("codex mcp add"));
}

TEST_CASE ("an app is known by the name it gives the server (MCP-05)", "[agents]")
{
    CHECK (appCalled ("claude-code") == AgentApp::claudeCode);
    CHECK (appCalled ("Antigravity-client") == AgentApp::antigravity);
    CHECK (appCalled ("codex") == AgentApp::codex);
    CHECK (appCalled ("codex-mcp-client") == AgentApp::codex);
    CHECK_FALSE (appCalled ("cursor").has_value());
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
    // The one that needs no node on the PATH, which a DAW does not have
    CHECK (programsFor (AgentApp::codex, Platform::macOS).front()
           == "/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex");
}

TEST_CASE ("without a runner no app is found and nothing is run (MCP-05)", "[agents]")
{
    AgentApps apps;
    apps.look (url, true);
    apps.connect (AgentApp::claudeCode, url, token);
    for (const auto app : agentApps)
        CHECK (settled (apps, app) == AgentApps::Status { State::notFound, {} });
}

TEST_CASE ("an app that is being looked for again can be connected (MCP-05)", "[agents]")
{
    Connecting c;
    c.runner->hangs = true;
    c.apps.look (url, false); // as when a second window opens
    REQUIRE (c.apps.status (AgentApp::codex).state == State::looking);
    c.apps.connect (AgentApp::codex, url, token);
    CHECK (c.apps.status (AgentApp::codex).state == State::working);
    c.runner->hangs = false;
    CHECK (settled (c.apps, AgentApp::codex).state == State::setUp);
    const auto ran = c.runner->commands();
    CHECK (std::count (ran.begin(), ran.end(), addCommand (AgentApp::codex, "/fake/codex", url, token)) == 1);
}

TEST_CASE ("looking for the apps changes nothing in them (MCP-05)", "[agents]")
{
    Connecting c;
    CHECK (c.apps.status (AgentApp::claudeCode).state == State::found);
    CHECK (c.apps.programOf (AgentApp::antigravity) == "/fake/agy");
    CHECK (c.runner->commands().empty()); // the server is off: nothing to ask either

    c.runner->answers = { { true, false, 1, "No MCP server" }, { true, false, 0, "synombie  http  enabled  " + url } };
    c.apps.look (url, true);
    CHECK (settled (c.apps, AgentApp::claudeCode).state == State::found);
    CHECK (settled (c.apps, AgentApp::antigravity).state == State::setUp);
    CHECK (settled (c.apps, AgentApp::codex).state == State::found);
    CHECK (c.runner->commands()
           == std::vector<Command> { lookCommand (AgentApp::claudeCode, "/fake/claude"),
                                     lookCommand (AgentApp::antigravity, "/fake/agy"),
                                     lookCommand (AgentApp::codex, "/fake/codex") });
}

TEST_CASE ("an app that is gone is no longer shown as found (MCP-05)", "[agents]")
{
    Connecting c;
    {
        const std::scoped_lock lock (c.runner->mutex);
        c.runner->hasAntigravity = false;
    }
    c.apps.look ({}, false);
    CHECK (settled (c.apps, AgentApp::antigravity).state == State::notFound);
}

TEST_CASE ("connecting runs the app's own command once (MCP-05)", "[agents]")
{
    Connecting c;
    CHECK (c.connect (AgentApp::antigravity) == AgentApps::Status { State::setUp, {}, SignIn::yes });
    CHECK (c.runner->commands()
           == std::vector<Command> { addCommand (AgentApp::antigravity, "/fake/agy", url, token) });
}

TEST_CASE ("connecting again replaces what Claude Code has already (MCP-05)", "[agents]")
{
    Connecting c;
    c.runner->answers = { hasItAlready, ended, ended };
    CHECK (c.connect (AgentApp::claudeCode) == AgentApps::Status { State::setUp, {}, SignIn::yes });
    const auto add = addCommand (AgentApp::claudeCode, "/fake/claude", url, token);
    CHECK (c.runner->commands()
           == std::vector<Command> { add, *removeCommand (AgentApp::claudeCode, "/fake/claude"), add });
}

TEST_CASE ("each way connecting can fail is told in one sentence (MCP-05)", "[agents]")
{
    Connecting c;
    std::size_t commands = 1;
    std::string sentence;
    SECTION ("refused: the old connection is left alone")
    {
        c.runner->answers = { { true, false, 1, "settings are damaged, " + token } };
        sentence =
            "Claude Code refused the connection. Copy its line from the Connect panel into a terminal to see why.";
    }
    SECTION ("removed, but not added again")
    {
        c.runner->answers = { hasItAlready, ended, { true, false, 1, {} } };
        commands = 3;
        sentence =
            "Claude Code is no longer connected: the old connection was removed, and the new one failed. Try again.";
    }
    SECTION ("the old one could not be removed")
    {
        c.runner->answers = { hasItAlready, { true, false, 1, {} } };
        commands = 2;
        sentence =
            "Claude Code refused the connection. Copy its line from the Connect panel into a terminal to see why.";
    }
    SECTION ("no answer")
    {
        c.runner->answers = { { true, true, -1, {} } };
        sentence = "Claude Code did not answer within 20 s. Try again, or copy its line from the Connect panel.";
    }
    SECTION ("not started")
    {
        c.runner->answers = { { false, false, -1, {} } };
        sentence = "SYNOMBIE could not start Claude Code's setup. Copy its line from the Connect panel into a terminal "
                   "instead.";
    }
    CHECK (c.connect (AgentApp::claudeCode) == AgentApps::Status { State::found, sentence, SignIn::yes });
    CHECK (c.runner->commands().size() == commands);
}

TEST_CASE ("an app that reaches SYNOMBIE is connected, until a new token (MCP-05, NFR-07)", "[agents]")
{
    Connecting c;
    c.apps.heardFrom ("cursor"); // not one of these
    CHECK (c.apps.status (AgentApp::claudeCode).state == State::found);
    c.apps.heardFrom ("claude-code");
    CHECK (c.apps.status (AgentApp::claudeCode).state == State::connected);
    CHECK (c.apps.status (AgentApp::antigravity).state == State::found);

    c.apps.look ({}, false);
    CHECK (settled (c.apps, AgentApp::claudeCode).state == State::connected); // looking does not take it back

    c.connect (AgentApp::antigravity);
    c.apps.forget();
    CHECK (c.apps.status (AgentApp::claudeCode).state == State::found);
    CHECK (c.apps.status (AgentApp::antigravity).state == State::found);
}

TEST_CASE ("an app that answers while it is set up ends as connected (MCP-05)", "[agents]")
{
    Connecting c;
    c.runner->hangs = true;
    c.apps.connect (AgentApp::claudeCode, url, token);
    CHECK (c.apps.status (AgentApp::claudeCode).state == State::working);
    c.apps.heardFrom ("claude-code");
    CHECK (c.apps.status (AgentApp::claudeCode).state == State::working);
    c.runner->hangs = false;
    CHECK (settled (c.apps, AgentApp::claudeCode).state == State::connected);
}

TEST_CASE ("closing the plugin does not wait for a command (MCP-05)", "[agents]")
{
    auto c = std::make_unique<Connecting>();
    c->runner->hangs = true;
    c->apps.connect (AgentApp::claudeCode, url, token);
    c->apps.connect (AgentApp::antigravity, url, token); // still in the queue
    while (c->runner->commands().empty())
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    const auto runner = c->runner;
    const auto started = std::chrono::steady_clock::now();
    c.reset();
    CHECK (std::chrono::steady_clock::now() - started < std::chrono::seconds (1));
    CHECK (runner->commands().size() == 1); // what was queued is not begun any more
}

TEST_CASE ("looking finds out whether anyone is signed in, and keeps nothing else (MCP-05)", "[agents]")
{
    Connecting c;
    for (const auto is : { SignIn::no, SignIn::unknown, SignIn::yes })
    {
        {
            const std::scoped_lock lock (c.runner->mutex);
            c.runner->claudeSignIn = c.runner->antigravitySignIn = c.runner->codexSignIn = is;
        }
        c.apps.look ({}, false);
        for (const auto app : agentApps)
        {
            const auto now = settled (c.apps, app);
            CHECK (now.signIn == is);
            CHECK (now.problem.empty());
        }
    }
    CHECK (c.runner->signInCommands().empty());
    CHECK (c.runner->commands().empty());
}

TEST_CASE ("an app set up before is known with the endpoint off (MCP-05)", "[agents]")
{
    Connecting c;
    c.runner->answers = { { true, false, 0, "Scope: User config\nStatus: Failed to connect\nURL: " + url },
                          { true, false, 0, "synombie  http  enabled  " + url } };
    c.apps.look (url, false);
    CHECK (settled (c.apps, AgentApp::claudeCode).state == State::setUp);
    CHECK (settled (c.apps, AgentApp::antigravity).state == State::setUp);
}

TEST_CASE ("signing in runs the app's own command, then asks the app (MCP-05)", "[agents]")
{
    Connecting c;
    const auto app = GENERATE (AgentApp::claudeCode, AgentApp::antigravity);
    const std::string program (app == AgentApp::claudeCode ? "/fake/claude" : "/fake/agy");
    c.runner->claudeSignIn = c.runner->antigravitySignIn = SignIn::no;
    c.apps.look ({}, false);
    settled (c.apps, AgentApp::antigravity);
    REQUIRE (settled (c.apps, app).signIn == SignIn::no);

    c.runner->signInEndsAs = SignIn::no; // the browser was closed
    c.runner->signInHangs = true;
    c.apps.signIn (app);
    CHECK (c.apps.status (app).signingIn);
    c.apps.signIn (app); // one at a time
    c.runner->signInHangs = false;
    auto now = settled (c.apps, app);
    CHECK (now.signIn == SignIn::no);
    CHECK (now.signInProblem
           == "Sign-in did not finish. Try again, or sign in inside " + std::string (nameOf (app)) + ".");
    CHECK (c.runner->signInCommands() == std::vector<Command> { signInCommand (app, program) });

    c.runner->signInEndsAs = SignIn::yes;
    c.apps.signIn (app);
    now = settled (c.apps, app);
    CHECK (now == AgentApps::Status { State::found, {}, SignIn::yes });
    CHECK (c.runner->signInCommands().size() == 2);
    CHECK (c.runner->commands().empty()); // nothing in its settings has changed
}

TEST_CASE ("a sign-in that did not finish is forgotten once the app says otherwise (MCP-05)", "[agents]")
{
    Connecting c;
    c.runner->claudeSignIn = c.runner->signInEndsAs = SignIn::no;
    c.apps.signIn (AgentApp::claudeCode);
    REQUIRE_FALSE (settled (c.apps, AgentApp::claudeCode).signInProblem.empty());
    const auto later = GENERATE (SignIn::yes, SignIn::unknown); // signed in inside the app, as told
    {
        const std::scoped_lock lock (c.runner->mutex);
        c.runner->claudeSignIn = later;
    }
    c.apps.look ({}, false);
    CHECK (settled (c.apps, AgentApp::claudeCode) == AgentApps::Status { State::found, {}, later });
}

TEST_CASE ("after signing in, no clear answer is not taken for signed out (MCP-05)", "[agents]")
{
    Connecting c;
    c.runner->signInEndsAs = SignIn::unknown;
    c.apps.signIn (AgentApp::antigravity);
    CHECK (settled (c.apps, AgentApp::antigravity) == AgentApps::Status { State::found, {}, SignIn::unknown });
}

TEST_CASE ("an app that reached SYNOMBIE from an unusual place stays connected (MCP-05)", "[agents]")
{
    Connecting c;
    {
        const std::scoped_lock lock (c.runner->mutex);
        c.runner->hasClaude = false;
    }
    c.apps.heardFrom ("claude-code");
    c.apps.look ({}, false);
    settled (c.apps, AgentApp::antigravity);
    CHECK (c.apps.status (AgentApp::claudeCode).state == State::connected);
    c.apps.connect (AgentApp::claudeCode, url, token);
    const auto now = c.apps.status (AgentApp::claudeCode);
    CHECK (now.state == State::connected);
    CHECK (
        now.problem
        == "SYNOMBIE cannot find Claude Code's command. Copy its line from the Connect panel into a terminal instead.");
    CHECK (c.runner->commands().empty());
}

TEST_CASE ("a sign-in can be given up, and begun again (MCP-05)", "[agents]")
{
    Connecting c;
    c.runner->claudeSignIn = SignIn::no;
    c.runner->signInHangs = true;
    c.apps.signIn (AgentApp::claudeCode);
    while (c.runner->signInCommands().empty())
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    const auto started = std::chrono::steady_clock::now();
    c.apps.cancelSignIn();
    CHECK (settled (c.apps, AgentApp::claudeCode) == AgentApps::Status { State::found, {}, SignIn::no });
    CHECK (std::chrono::steady_clock::now() - started < std::chrono::seconds (1));

    c.runner->signInHangs = false;
    c.apps.signIn (AgentApp::claudeCode);
    CHECK (settled (c.apps, AgentApp::claudeCode).signIn == SignIn::yes);
}

TEST_CASE ("a sign-in holds up neither the other app nor closing the plugin (MCP-05)", "[agents]")
{
    auto c = std::make_unique<Connecting>();
    c->runner->signInHangs = true;
    c->apps.signIn (AgentApp::claudeCode);
    CHECK (c->connect (AgentApp::antigravity).state == State::setUp);
    c->apps.test ([] { return std::string ("Works"); });
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    while (c->apps.testResult() != "Works" && std::chrono::steady_clock::now() < until)
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    CHECK (c->apps.testResult() == "Works");
    CHECK (c->apps.status (AgentApp::claudeCode).signingIn);
    while (c->runner->signInCommands().empty() && std::chrono::steady_clock::now() < until)
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    REQUIRE (c->runner->signInCommands().size() == 1); // it does run while the plugin closes

    const auto started = std::chrono::steady_clock::now();
    c.reset();
    CHECK (std::chrono::steady_clock::now() - started < std::chrono::seconds (1));
}

TEST_CASE ("an app that answers during its sign-in ends as connected (MCP-05)", "[agents]")
{
    Connecting c;
    c.runner->signInHangs = true;
    c.runner->signInEndsAs = SignIn::no;
    c.apps.signIn (AgentApp::antigravity);
    c.apps.heardFrom ("antigravity");
    c.runner->signInHangs = false;
    const auto now = settled (c.apps, AgentApp::antigravity);
    CHECK (now.state == State::connected);
    CHECK (now.problem.empty());
}

TEST_CASE ("a new token expires only what was set up (NFR-07)", "[agents]")
{
    Connecting c;
    c.connect (AgentApp::claudeCode);
    c.apps.forget();
    CHECK (c.apps.status (AgentApp::claudeCode).expired);
    CHECK_FALSE (c.apps.status (AgentApp::antigravity).expired);
    c.connect (AgentApp::claudeCode);
    CHECK_FALSE (c.apps.status (AgentApp::claudeCode).expired);

    c.runner->hangs = true;
    c.apps.connect (AgentApp::antigravity, url, token);
    c.apps.forget(); // it is being given the old one
    c.runner->hangs = false;
    const auto now = settled (c.apps, AgentApp::antigravity);
    CHECK (now.state == State::found);
    CHECK (now.expired);
    c.apps.heardFrom ("antigravity");
    CHECK_FALSE (c.apps.status (AgentApp::antigravity).expired);
}

#if ! JUCE_WINDOWS
TEST_CASE ("a real program is found, run and ended in time (MCP-05)", "[agents][process]")
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getNonexistentChildFile (juce::String::fromUTF8 ("synombie a b \xc3\xa9"), {});
    const auto script = folder.getChildFile ("1.0/run me");
    REQUIRE (script.create());
    REQUIRE (script.replaceWithText ("#!/bin/sh\n[ \"$1\" = wait ] && exec sleep 30\n"
                                     "echo \"got:$1\"\necho problem >&2\nexit 3\n",
                                     false, false, "\n"));
    REQUIRE (script.setExecutePermission (true));
    const auto path = script.getFullPathName().toStdString();

    SystemCommandRunner runner;
    const std::atomic<bool> stop { false };
    CHECK (runner.find ({ "/nowhere/claude", path }) == path);
    CHECK (runner.find ({ folder.getFullPathName().toStdString() + "/*/run me" }) == path);
    CHECK (runner.find ({ "/nowhere/claude", folder.getFullPathName().toStdString() }).empty()); // a folder is none
    CHECK (runner.find ({ "~/no such/*/program" }).empty());

    const auto result = runner.run ({ path, "a \"b\" $HOME;" }, 5000, stop);
    CHECK (result.started);
    CHECK_FALSE (result.timedOut);
    CHECK (result.exitCode == 3);
    CHECK_THAT (result.output, Catch::Matchers::ContainsSubstring ("got:a \"b\" $HOME;\n")); // no shell read it
    CHECK_THAT (result.output, Catch::Matchers::ContainsSubstring ("problem"));

    auto started = std::chrono::steady_clock::now();
    CHECK (runner.run ({ path, "wait" }, 200, stop).timedOut);
    CHECK (std::chrono::steady_clock::now() - started < std::chrono::milliseconds (1200));

    // One that is writing its settings may finish that.
    const auto saved = folder.getChildFile ("saved");
    const auto tidy = folder.getChildFile ("tidy");
    REQUIRE (tidy.replaceWithText ("#!/bin/sh\ntrap 'echo done > \"$1\"; exit 0' TERM\nwhile :; do sleep 0.02; done\n",
                                   false, false, "\n"));
    REQUIRE (tidy.setExecutePermission (true));
    CHECK (runner.run ({ tidy.getFullPathName().toStdString(), saved.getFullPathName().toStdString() }, 200, stop)
               .timedOut);
    CHECK (saved.existsAsFile());

    const std::atomic<bool> stopped { true };
    started = std::chrono::steady_clock::now();
    runner.run ({ path, "wait" }, 20000, stopped);
    CHECK (std::chrono::steady_clock::now() - started < std::chrono::seconds (1));

    CHECK_FALSE (runner.run ({ "/nowhere/claude" }, 1000, stop).started);
    folder.deleteRecursively();
}
#endif
