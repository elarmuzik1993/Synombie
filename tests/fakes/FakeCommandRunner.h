#pragma once

#include "synombie/engine/ICommandRunner.h"

#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace synombie::test
{

/** An ICommandRunner that runs nothing. What it answers and was asked is shared, so a test can set and read it while
    the code under test owns the runner. */
class FakeCommandRunner final : public engine::ICommandRunner
{
public:
    struct State
    {
        std::mutex mutex;
        bool hasClaude = true, hasAntigravity = true;
        std::deque<Result> answers; // one per run; when they are used up, it ends well and says nothing
        std::vector<engine::Command> ran;
        std::atomic<bool> hangs { false }; // run() waits while this is set, until `stop`

        // Signing in, and asking whether anyone is, takes no answer from the queue and is not in `ran`.
        engine::SignIn claudeSignIn = engine::SignIn::yes, antigravitySignIn = engine::SignIn::yes;
        engine::SignIn signInEndsAs = engine::SignIn::yes; // what signing in comes to, unless it is stopped
        std::atomic<bool> signInHangs { false };           // as a browser page nobody has answered
        std::vector<engine::Command> signedIn;             // each sign-in that was begun

        std::vector<engine::Command> commands()
        {
            const std::scoped_lock lock (mutex);
            return ran;
        }

        std::vector<engine::Command> signInCommands()
        {
            const std::scoped_lock lock (mutex);
            return signedIn;
        }
    };

    /** In every answer of a signed-in app, as a real one: it may appear nowhere in the plugin. */
    static constexpr auto email = "someone@example.com";

    explicit FakeCommandRunner (std::shared_ptr<State> shared)
        : state (std::move (shared))
    {
    }

    std::string find (const std::vector<std::string>& programs) override
    {
        const std::scoped_lock lock (state->mutex);
        const bool isClaude = programs.front().find ("claude") != std::string::npos;
        if (isClaude)
            return state->hasClaude ? "/fake/claude" : "";
        return state->hasAntigravity ? "/fake/agy" : "";
    }

    Result run (const engine::Command& command, int, const std::atomic<bool>& stop) override
    {
        for (const auto app : engine::agentApps)
        {
            if (command == engine::signInCheckCommand (app, command.front()))
                return signInAnswer (app);
            if (command == engine::signInCommand (app, command.front()))
                return signIn (app, command, stop);
        }
        {
            const std::scoped_lock lock (state->mutex);
            state->ran.push_back (command);
        }
        while (state->hangs && ! stop)
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        const std::scoped_lock lock (state->mutex);
        if (state->answers.empty())
            return { true, false, 0, {} };
        auto answer = std::move (state->answers.front());
        state->answers.pop_front();
        return answer;
    }

private:
    engine::SignIn& signInOf (engine::AgentApp app) const
    {
        return app == engine::AgentApp::claudeCode ? state->claudeSignIn : state->antigravitySignIn;
    }

    Result signInAnswer (engine::AgentApp app) const
    {
        const std::scoped_lock lock (state->mutex);
        const auto is = signInOf (app);
        if (app == engine::AgentApp::claudeCode)
        {
            if (is == engine::SignIn::yes)
                return { true, false, 0, std::string (R"({"loggedIn": true, "email": ")") + email + "\"}" };
            return { true, false, 1, is == engine::SignIn::no ? R"({"loggedIn": false})" : "error: unknown command" };
        }
        if (is == engine::SignIn::yes)
            return { true, false, 0, std::string ("Signed in as ") + email };
        if (is == engine::SignIn::no)
            return { true, false, 1, "Error: not signed in; run 'agy login' to sign in" };
        return { true, false, 2, "Usage: agy login [flags]" };
    }

    Result signIn (engine::AgentApp app, const engine::Command& command, const std::atomic<bool>& stop) const
    {
        {
            const std::scoped_lock lock (state->mutex);
            state->signedIn.push_back (command);
        }
        while (state->signInHangs && ! stop)
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        if (stop)
            return { true, true, -1, {} };
        const std::scoped_lock lock (state->mutex);
        signInOf (app) = state->signInEndsAs;
        const bool well = state->signInEndsAs == engine::SignIn::yes;
        return { true, false, well ? 0 : 1, std::string ("Waiting for ") + email };
    }

    const std::shared_ptr<State> state;
};

} // namespace synombie::test
