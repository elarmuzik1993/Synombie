#pragma once

#include "synombie/agent/IKeyStore.h"

#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace synombie::test
{

/** An IKeyStore in memory. What it holds and how it behaves is shared, so a test can look and change it while
    the code under test owns the store. */
class FakeKeyStore final : public agent::IKeyStore
{
public:
    struct State
    {
        std::mutex mutex;
        std::map<std::string, std::string, std::less<>> keys;
        std::string problem;                     // what every call but has() answers, when set
        bool unavailable = false;                // with the problem
        std::atomic<bool> asksTheUser { false }; // read() waits while this is set, as for the system's question
        std::atomic<int> reads { 0 };
    };

    explicit FakeKeyStore (std::shared_ptr<State> shared)
        : state (std::move (shared))
    {
    }

    [[nodiscard]] std::string about() const override { return "Kept in the test's memory."; }

    bool has (std::string_view id) override
    {
        const std::scoped_lock lock (state->mutex);
        return state->keys.contains (id);
    }

    Read read (std::string_view id) override
    {
        ++state->reads;
        while (state->asksTheUser.load())
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        const std::scoped_lock lock (state->mutex);
        if (! state->problem.empty())
            return { {}, state->problem, state->unavailable };
        const auto found = state->keys.find (id);
        return { found == state->keys.end() ? std::string() : found->second, {} };
    }

    std::string save (std::string_view id, std::string_view key) override
    {
        const std::scoped_lock lock (state->mutex);
        if (state->problem.empty())
            state->keys[std::string (id)] = std::string (key);
        return state->problem;
    }

    std::string remove (std::string_view id) override
    {
        const std::scoped_lock lock (state->mutex);
        if (state->problem.empty())
            state->keys.erase (std::string (id));
        return state->problem;
    }

private:
    const std::shared_ptr<State> state;
};

} // namespace synombie::test
