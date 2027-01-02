#include "synombie/engine/AgentApps.h"

#include <juce_core/juce_core.h>

#include <utility>

namespace synombie::engine
{

namespace
{
using State = AgentApps::Status::State;

constexpr int timeoutMs = 20000;
constexpr int signInTimeoutMs = 5 * 60 * 1000; // a person types a password, maybe a second code

std::size_t indexOf (AgentApp app)
{
    return static_cast<std::size_t> (app);
}
} // namespace

AgentApps::AgentApps (std::unique_ptr<ICommandRunner> commandRunner)
    : runner (std::move (commandRunner))
{
}

AgentApps::~AgentApps()
{
    stop = true; // the workers, destroyed next, skip what is left
    stopSignIn = true;
}

AgentApps::Status AgentApps::status (AgentApp app) const
{
    const std::scoped_lock lock (mutex);
    return apps[indexOf (app)].status;
}

std::string AgentApps::programOf (AgentApp app) const
{
    const std::scoped_lock lock (mutex);
    return apps[indexOf (app)].program;
}

void AgentApps::change (AgentApp app, const Change& how)
{
    const std::scoped_lock lock (mutex);
    how (apps[indexOf (app)]);
}

SignIn AgentApps::askSignIn (AgentApp app, const std::string& program)
{
    const auto answer = runner->run (signInCheckCommand (app, program), timeoutMs, stop);
    return answer.started && ! answer.timedOut ? signInFrom (app, answer.exitCode, answer.output) : SignIn::unknown;
}

void AgentApps::look (const std::string& url, bool isOn, const std::string& token)
{
    if (runner == nullptr)
        return;
    for (const auto app : agentApps)
    {
        change (app,
                [] (App& a)
                {
                    if (a.status.state == State::notFound || a.status.state == State::found)
                        a.status.state = State::looking;
                });
        worker.post (
            [this, app, url, isOn, token]
            {
                if (stop)
                    return;
                const auto program = runner->find (programsFor (app, thisPlatform));
                int signInsBefore = 0;
                change (app, [&signInsBefore] (App& a) { signInsBefore = a.signIns; });
                const auto signedIn = program.empty() ? SignIn::unknown : askSignIn (app, program);
                bool has = false;
                if (! program.empty() && ! url.empty())
                {
                    const auto answer = runner->run (lookCommand (app, program), timeoutMs, stop);
                    has = answer.started && ! answer.timedOut
                        && isSetUp (app, answer.exitCode, answer.output, url, isOn, token);
                }
                change (app,
                        [&] (App& a)
                        {
                            a.program = program;
                            if (a.signIns == signInsBefore)
                            {
                                a.status.signIn = signedIn;
                                if (signedIn != SignIn::no)
                                    a.status.signInProblem.clear();
                            }
                            auto& state = a.status.state;
                            if (state == State::working || state == State::connected)
                                return;
                            if (program.empty())
                                state = State::notFound;
                            else if (has && ! a.outdated) // it may list the address with the old token
                            {
                                state = State::setUp;
                                a.status.problem.clear();
                            }
                            else if (state != State::setUp || ! url.empty())
                                state = State::found;
                        });
            });
    }
}

AgentApps::Status AgentApps::outcomeOf (AgentApp app, const std::string& program, const std::string& url,
                                        const std::string& token)
{
    const std::string name (nameOf (app));
    const auto add = addCommand (app, program, url, token);
    auto answer = runner->run (add, timeoutMs, stop);
    bool removed = false;
    if (answer.started && ! answer.timedOut && answer.exitCode != 0
        && answer.output.find ("already exists") != std::string::npos)
        if (const auto remove = removeCommand (app, program))
        {
            const auto gone = runner->run (*remove, timeoutMs, stop);
            removed = gone.started && ! gone.timedOut && gone.exitCode == 0;
            if (removed)
                answer = runner->run (add, timeoutMs, stop);
        }

    if (answer.started && ! answer.timedOut && answer.exitCode == 0)
        return { State::setUp, {} };
    if (removed)
        return { State::found,
                 name + " is no longer connected: the old connection was removed, and the new one failed. Try again." };
    if (! answer.started)
        return { State::found,
                 "SYNOMBIE could not start " + name
                     + "'s setup. Copy its line from the Connect panel into a terminal instead." };
    if (answer.timedOut)
        return { State::found,
                 name + " did not answer within " + std::to_string (timeoutMs / 1000)
                     + " s. Try again, or copy its line from the Connect panel." };
    return { State::found,
             name + " refused the connection. Copy its line from the Connect panel into a terminal to see why." };
}

void AgentApps::connect (AgentApp app, const std::string& url, const std::string& token)
{
    std::string program;
    change (app,
            [&program, app] (App& a)
            {
                const auto state = a.status.state;
                if (a.program.empty() && state == State::connected) // from where SYNOMBIE does not look
                    a.status.problem = "SYNOMBIE cannot find " + std::string (nameOf (app))
                        + "'s command. Copy its line from the Connect panel into a terminal instead.";
                if (a.program.empty() || state == State::working)
                    return; // one being looked for again is taken: that look leaves it alone from here on
                program = a.program;
                a.status.state = State::working;
                a.status.problem.clear();
                a.status.signInProblem.clear();
                a.status.expired = a.heard = a.outdated = false;
            });
    if (program.empty() || runner == nullptr)
        return;
    worker.post (
        [this, app, program, url, token]
        {
            if (stop)
                return;
            auto outcome = outcomeOf (app, program, url, token);
            change (app,
                    [&outcome] (App& a)
                    {
                        a.status.state = outcome.state;
                        a.status.problem = std::move (outcome.problem);
                        if (a.status.state == State::setUp && a.outdated)
                        {
                            a.status.state = State::found;
                            a.status.expired = true;
                        }
                        else if (a.status.state == State::setUp && a.heard)
                            a.status.state = State::connected;
                    });
        });
}

void AgentApps::signIn (AgentApp app)
{
    if (runner == nullptr)
        return;
    std::string program;
    {
        const std::scoped_lock lock (mutex);
        for (const auto& one : apps)
            if (one.status.signingIn)
                return;
        auto& a = apps[indexOf (app)];
        if (a.program.empty() || a.status.state == State::working)
            return;
        program = a.program;
        a.status.signingIn = true;
        a.status.problem.clear();
        a.status.signInProblem.clear();
        ++a.signIns;
        stopSignIn = false; // no other sign-in is there to miss it
    }
    signInWorker.post (
        [this, app, program]
        {
            if (stop)
                return;
            runner->run (signInCommand (app, program), signInTimeoutMs, stopSignIn);
            if (stop)
                return;
            const auto now = askSignIn (app, program); // however it ended: the app knows
            change (app,
                    [&] (App& a)
                    {
                        a.status.signingIn = false;
                        a.status.signIn = now;
                        ++a.signIns;
                        if (now == SignIn::no && ! stopSignIn && a.status.state != State::connected)
                            a.status.signInProblem = "Sign-in did not finish. Try again, or sign in inside "
                                + std::string (nameOf (app)) + ".";
                    });
        });
}

void AgentApps::cancelSignIn()
{
    stopSignIn = true;
}

void AgentApps::heardFrom (std::string_view clientName)
{
    if (const auto app = appCalled (clientName))
        change (*app,
                [] (App& a)
                {
                    a.heard = true;
                    a.outdated = false;
                    a.status.expired = false;
                    if (a.status.state == State::working)
                        return;
                    a.status.state = State::connected;
                    a.status.problem.clear();
                    a.status.signInProblem.clear();
                });
}

void AgentApps::test (std::function<std::string()> check)
{
    {
        const std::scoped_lock lock (mutex);
        tested = "Testing...";
    }
    worker.post (
        [this, asked = std::move (check)]
        {
            if (stop)
                return;
            auto answer = asked();
            const std::scoped_lock lock (mutex);
            tested = std::move (answer);
        });
}

std::string AgentApps::testResult() const
{
    const std::scoped_lock lock (mutex);
    return tested;
}

void AgentApps::forget()
{
    for (const auto app : agentApps)
        change (app,
                [] (App& a)
                {
                    a.outdated = true;
                    if (a.status.state == State::setUp || a.status.state == State::connected)
                    {
                        a.status.state = a.program.empty() ? State::notFound : State::found;
                        a.status.expired = true;
                    }
                });
}

} // namespace synombie::engine
