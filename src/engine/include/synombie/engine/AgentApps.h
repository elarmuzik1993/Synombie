#pragma once

#include "synombie/engine/AgentCommands.h"
#include "synombie/engine/ICommandRunner.h"
#include "synombie/storage/IoWorker.h"

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace synombie::engine
{

inline constexpr Platform thisPlatform =
#if JUCE_MAC
    Platform::macOS;
#elif JUCE_WINDOWS
    Platform::windows;
#else
    Platform::other;
#endif

/** The AI apps on this computer and whether each is connected to SYNOMBIE (MCP-05). It connects one by running the
    app's own setup command, on a thread of its own, since that can take seconds. McpHub owns the one of the process.

    Any thread but the audio thread may call it; nothing waits but the destructor, which ends a command that runs. */
class AgentApps final
{
public:
    /** Without a runner no app is ever found, and nothing is run. */
    explicit AgentApps (std::unique_ptr<ICommandRunner> commandRunner = nullptr);
    ~AgentApps();

    struct Status
    {
        enum class State
        {
            looking,
            notFound,
            found,    // and not connected, as far as is known
            working,  // its setup command runs
            setUp,    // it has the address; it has not used it yet
            connected // it has reached SYNOMBIE since the plugin was loaded
        };
        State state = State::notFound;
        std::string problem; // why connecting failed, one plain sentence without the token
        SignIn signIn = SignIn::unknown;
        bool signingIn = false;       // its sign-in command runs: the browser waits for the user
        bool expired = false;         // it was set up, and there has been a new token since
        std::string signInProblem {}; // as `problem`, for signing in; gone once the app no longer says "signed out"
        bool operator== (const Status&) const = default;
    };
    Status status (AgentApp app) const;

    /** Its command, as found; may be empty. */
    std::string programOf (AgentApp app) const;

    /** Looks for each app, and asks it whether anyone is signed in and whether it has this address, if there is one.
        `isOn` says whether the endpoint runs there now, and `token` is the one it takes, empty when not known. */
    void look (const std::string& url, bool isOn, const std::string& token = {});

    /** Runs the app's own sign-in, which opens the browser, on a worker of its own: it waits for a person, and holds up
        nothing else. Does nothing for an app that is not found or is being connected, or while either signs in. */
    void signIn (AgentApp app);
    void cancelSignIn();

    /** Does nothing for an app that is not found or is being connected. */
    void connect (AgentApp app, const std::string& url, const std::string& token);

    /** An MCP client of this name has reached the endpoint. */
    void heardFrom (std::string_view clientName);

    /** There is a new token: what was connected no longer is. */
    void forget();

    /** Runs a check of the connection on the worker; testResult() is "Testing..." until its answer is there. */
    void test (std::function<std::string()> check);
    std::string testResult() const;

private:
    struct App
    {
        Status status;
        std::string program;
        bool heard = false;    // it reached us while it was being connected
        bool outdated = false; // there was a new token since it was connected
        int signIns = 0;       // begun and ended: a look that began before one of these knows less
    };
    SignIn askSignIn (AgentApp app, const std::string& program);
    using Change = std::function<void (App&)>;
    void change (AgentApp app, const Change& how);
    Status outcomeOf (AgentApp app, const std::string& program, const std::string& url, const std::string& token);

    mutable std::mutex mutex;
    std::array<App, agentApps.size()> apps; // by AgentApp, under the mutex
    std::string tested;                     // under the mutex
    const std::unique_ptr<ICommandRunner> runner;
    std::atomic<bool> stop { false };
    std::atomic<bool> stopSignIn { false };
    storage::IoWorker worker, signInWorker; // last, so that they end before what their jobs use

    AgentApps (const AgentApps&) = delete;
    AgentApps& operator= (const AgentApps&) = delete;
};

} // namespace synombie::engine
