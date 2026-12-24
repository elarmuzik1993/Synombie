// A host whose main thread is not JUCE's message thread. On Linux a VST3 with no editor open runs its
// timers on a message thread of its own, so the host saves, loads and deletes the instance beside
// them. Here the test's main thread is the message thread and a std::thread plays the host.
#include "synombie/engine/SynthProcessor.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using synombie::engine::SynthProcessor;
using namespace std::chrono_literals;

namespace
{
const std::string preset = R"({"format": "aisynth-preset", "version": 1, "values": {"filter.cutoff_hz": 900},
                               "mods": [{"source": "lfo1", "target": "filter.cutoff_hz", "amount": 0.3}]})";

void load (SynthProcessor& p)
{
    p.setStateInformation (preset.data(), static_cast<int> (preset.size()));
}

/** Whether `job`, on a host thread, waits for the message thread: not done while that is busy, done
    once it runs its loop. */
bool waitsForMessageThread (std::function<void()> job)
{
    std::atomic<bool> done { false };
    std::thread host (
        [&]
        {
            job();
            done = true;
        });
    std::this_thread::sleep_for (150ms); // the message thread is busy here
    const auto waited = ! done.load();

    const auto until = std::chrono::steady_clock::now() + 5s;
    while (! done && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    host.join();
    return waited;
}
} // namespace

TEST_CASE ("a host thread loads, saves and deletes only between message callbacks", "[engine][threads]")
{
    auto p = std::make_unique<SynthProcessor>();
    juce::MemoryBlock saved;

    CHECK (waitsForMessageThread ([&] { load (*p); }));
    CHECK (waitsForMessageThread ([&] { p->getStateInformation (saved); }));
    CHECK (saved.toString().contains ("lfo1"));
    CHECK (waitsForMessageThread ([&] { p.reset(); }));
}

TEST_CASE ("a host thread loads, saves and deletes while the timers run", "[engine][threads]")
{
    std::atomic<bool> done { false };
    std::thread host (
        [&]
        {
            const auto until = std::chrono::steady_clock::now() + 2s;
            while (std::chrono::steady_clock::now() < until)
            {
                std::vector<std::unique_ptr<SynthProcessor>> instances;
                for (int i = 0; i < 8; ++i)
                    instances.push_back (std::make_unique<SynthProcessor>());
                for (int round = 0; round < 20; ++round)
                    for (auto& p : instances)
                    {
                        load (*p);
                        juce::MemoryBlock saved;
                        p->getStateInformation (saved);
                    }
            }
            done = true;
        });
    while (! done)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    host.join();
    SUCCEED ("no crash; the tsan and asan presets check the rest");
}
