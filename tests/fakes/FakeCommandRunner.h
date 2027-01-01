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

        std::vector<engine::Command> commands()
        {
            const std::scoped_lock lock (mutex);
            return ran;
        }
    };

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
    const std::shared_ptr<State> state;
};

} // namespace synombie::test
