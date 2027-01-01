#include "synombie/engine/AgentApps.h"

#include <juce_core/juce_core.h>

#include <utility>

namespace synombie::engine
{

namespace
{
using State = AgentApps::Status::State;

constexpr int timeoutMs = 20000;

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
    stop = true; // the worker, destroyed next, skips what is left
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

void AgentApps::look (const std::string& url)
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
            [this, app, url]
            {
                if (stop)
                    return;
                const auto program = runner->find (programsFor (app, thisPlatform));
                bool has = false;
                if (! program.empty() && ! url.empty())
                {
                    const auto answer = runner->run (lookCommand (app, program), timeoutMs, stop);
                    has =
                        answer.started && ! answer.timedOut && isSetUp (app, answer.exitCode, answer.output, url, true);
                }
                change (app,
                        [&] (App& a)
                        {
                            a.program = program;
                            auto& state = a.status.state;
                            if (state == State::working || (state == State::connected && ! program.empty()))
                                return;
                            if (program.empty())
                                state = State::notFound;
                            else if (has && ! a.outdated) // it may list the address with the old token
                                a.status = { State::setUp, {} };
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
                 "SYNOMBIE could not start " + name + "'s setup. Copy the line below into a terminal instead." };
    if (answer.timedOut)
        return { State::found,
                 name + " did not answer within " + std::to_string (timeoutMs / 1000)
                     + " s. Try again, or copy the line below." };
    return { State::found, name + " refused the connection. Copy the line below into a terminal to see why." };
}

void AgentApps::connect (AgentApp app, const std::string& url, const std::string& token)
{
    std::string program;
    change (app,
            [&program] (App& a)
            {
                const auto state = a.status.state;
                if (a.program.empty() || state == State::working || state == State::looking)
                    return;
                program = a.program;
                a.status = { State::working, {} };
                a.heard = a.outdated = false;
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
                        a.status = std::move (outcome);
                        if (a.status.state == State::setUp && a.outdated)
                            a.status.state = State::found;
                        else if (a.status.state == State::setUp && a.heard)
                            a.status.state = State::connected;
                    });
        });
}

void AgentApps::heardFrom (std::string_view clientName)
{
    if (const auto app = appCalled (clientName))
        change (*app,
                [] (App& a)
                {
                    a.heard = true;
                    a.outdated = false;
                    if (a.status.state != State::working)
                        a.status = { State::connected, {} };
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
                        a.status.state = a.program.empty() ? State::notFound : State::found;
                });
}

} // namespace synombie::engine
