// The engine under a player and an agent at once (AUDIO-THREAD.md R92, NFR-01, NFR-02): the audio
// callback paced in real time on its own thread while the message thread moves knobs and swaps the
// mod routes. The prototype's version, reference/rt/rt_handoff.cpp, still covers wavetable swaps.
#include "support/AllocationTracker.h"
#include "support/OfflineRenderer.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/patch/LfoPoints.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <thread>

using namespace synombie;
using namespace synombie::test;
using Clock = std::chrono::steady_clock;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int block = 128;
constexpr int blocks = static_cast<int> (10 * sampleRate) / block; // 10 s

#if JUCE_MAC && JUCE_ARM && defined(NDEBUG) && ! defined(SYNOMBIE_SANITIZED)
constexpr bool isFastEnough = true;
#else
constexpr bool isFastEnough = false; // a debug or sanitized build, or a machine nobody measured
#endif

/** Whether a missed deadline fails the test. TEST-PLAN "realtime": zero on the M1 Mac, reported elsewhere.
    GitHub's Macs are virtual machines that share a host, which can take the core away for longer than a block. */
bool mustKeepTime()
{
    return isFastEnough && juce::SystemStats::getEnvironmentVariable ("GITHUB_ACTIONS", {}).isEmpty();
}

/** The audio thread: processBlock as a device calls it, counting what must not happen. It has a real-time
    thread, as in a host, and sleeps until its next block. On an ordinary thread the system may take the core
    away in the middle of a block, and does on a busy machine: that would time the machine, not the engine.
    A block that waits for a lock or the disk still misses its deadline here. */
class Player : public juce::Thread
{
public:
    explicit Player (engine::SynthProcessor& p, int blocksToPlay = blocks, int blockToDelay = -1)
        : juce::Thread ("stress audio"),
          processor (p),
          length (blocksToPlay),
          delayed (blockToDelay)
    {
    }

    /** Real-time where missing a deadline fails, so nowhere that a slow build could keep a core busy with it. */
    bool start()
    {
        const auto periodMs = 1000.0 * block / sampleRate;
        return mustKeepTime() ? startRealtimeThread (RealtimeOptions()
                                                         .withPeriodMs (periodMs)
                                                         .withProcessingTimeMs (periodMs / 2)
                                                         .withMaximumProcessingTimeMs (periodMs))
                              : startThread (Priority::highest);
    }

    void run() override
    {
        const auto period = std::chrono::duration<double> (block / sampleRate);
        juce::AudioBuffer<float> audio (2, block);
        juce::MidiBuffer midi;
        midi.ensureSize (256);
        const auto began = Clock::now();
        for (int n = 0; n < length; ++n)
        {
            midi.clear();
            if (n % 40 == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 40 + (n / 40) % 12, 0.8f), n % block);
            if (n % 40 == 30)
                midi.addEvent (juce::MidiMessage::noteOff (1, 40 + (n / 40) % 12), n % block);

            const auto start = Clock::now();
            {
                ScopedAllocationCounter allocations;
                processor.processBlock (audio, midi);
                heapCalls += allocations.count() + allocations.frees();
            }
            if (n == delayed)
                std::this_thread::sleep_for (2 * period); // as waiting for a lock would
            const auto took = std::chrono::duration<double> (Clock::now() - start);
            slowest = std::max (slowest, took.count() / period.count());
            missed += took > period ? 1 : 0;

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < block; ++i)
                    finite = finite && std::isfinite (audio.getSample (channel, i));

            std::this_thread::sleep_until (began + std::chrono::duration_cast<Clock::duration> (period * (n + 1)));
        }
        done = true;
    }

    // Written by the audio thread, read once it has been joined.
    std::size_t heapCalls = 0;
    double slowest = 0.0; // the longest block, as a part of its deadline
    int missed = 0;
    bool finite = true;
    std::atomic<bool> done { false };

private:
    engine::SynthProcessor& processor;
    const int length, delayed;
};

juce::AudioBuffer<float> playOneNote (engine::SynthProcessor& p)
{
    RenderSettings settings;
    settings.blockSizes = { block };
    settings.midi = { { 0, juce::MidiMessage::noteOn (1, 48, 0.8f) } };
    return renderOffline (p, silence (24000), settings).output;
}
} // namespace

TEST_CASE ("stress: knobs and routes change for 10 s while the engine plays (R92)", "[engine][handover][timing]")
{
    engine::SynthProcessor p;
    p.setRateAndBufferSizeDetails (sampleRate, block);
    p.prepareToPlay (sampleRate, block);
    auto& binding = p.getPatchBinding();

    Player player (p);
    REQUIRE (player.start());

    std::mt19937 random (92);
    const auto parameters = schema::parameters();
    std::vector<std::string_view> targets;
    for (const auto& spec : parameters)
        if (spec.modulatable)
            targets.push_back (spec.id);

    int knobs = 0, swaps = 0;
    while (! player.done)
    {
        // A burst of edits, as a chat turn makes, then a pause of up to 2 ms. More than the ring holds
        // may be published between two blocks, so a full ring is met too (R27).
        for (auto burst = random() % 12; burst > 0; --burst)
        {
            const auto& spec = parameters[random() % parameters.size()];
            auto* knob = p.getState().getParameter (engine::params::idFor (spec.id).getParamID());
            knob->setValueNotifyingHost (static_cast<float> (random() % 1001) / 1000.0f);
            ++knobs;

            const auto source = schema::modSources()[random() % schema::modSources().size()];
            const auto target = targets[random() % targets.size()];
            if (! binding.removeModulation (source, target).ok())
                (void) binding.addModulation (source, target, static_cast<double> (random() % 201) / 100.0 - 1.0);
            ++swaps;

            // And a drawn LFO shape, which travels with the routes (ENG-20).
            auto points = nlohmann::json::array();
            const auto last = 1 + random() % (schema::maxLfoPoints - 1);
            for (std::size_t point = 0; point <= last; ++point)
                points.push_back (nlohmann::json::array ({ static_cast<double> (point) / static_cast<double> (last),
                                                           static_cast<double> (random() % 201) / 100.0 - 1.0,
                                                           static_cast<double> (random() % 201) / 100.0 - 1.0 }));
            const auto lfo = "lfo" + std::to_string (1 + random() % 4);
            binding.edit ([&] (patch::Patch& model) { return model.setLfoPoints (lfo, points); });
        }
        std::this_thread::sleep_for (std::chrono::microseconds (random() % 2000));
    }
    REQUIRE (player.stopThread (5000));

    std::printf ("stress: %d knob moves and %d route and shape changes in 10 s; slowest block %.0f%% of its deadline, "
                 "%d missed\n",
                 knobs, swaps, 100.0 * player.slowest, player.missed);
    CHECK (knobs > 1000);
    CHECK (swaps > 1000);
    CHECK (player.heapCalls == 0);
    CHECK (player.finite);
    if (mustKeepTime())
        CHECK (player.missed == 0);

    // Nothing was lost, and the last edit won: it plays exactly as a new instance given its patch. A few
    // knobs are set first, so that the random patch is one that is heard.
    juce::AudioBuffer<float> audio (2, block);
    juce::MidiBuffer none;
    p.processBlock (audio, none); // takes what is waiting, so the next edit finds room (R27)
    const std::vector<patch::ParamEdit> audible { { "osc1.enabled", true },    { "osc1.level", 0.8 },
                                                  { "filter.enabled", false }, { "env1.attack_ms", 5 },
                                                  { "env1.sustain", 1 },       { "master.volume_db", 0 } };
    REQUIRE (binding
                 .edit (
                     [&] (patch::Patch& model)
                     {
                         // Velocity or an envelope routed to the level could still turn the note down to nothing.
                         for (const auto source : schema::modSources())
                             (void) model.removeModulation (source, "osc1.level");
                         return model.setParams (audible);
                     })
                 .ok());

    engine::SynthProcessor fresh;
    for (int i = 0; i < p.getParameters().size(); ++i)
        fresh.getParameters()[i]->setValueNotifyingHost (p.getParameters()[i]->getValue());
    const auto routes = binding.patch().state().mods;
    REQUIRE_FALSE (routes.empty());
    const auto shapes = binding.patch().state().lfoPoints;
    REQUIRE (shapes.size() == 4);
    fresh.getPatchBinding().edit (
        [&] (patch::Patch& model)
        {
            for (const auto& route : routes)
                REQUIRE (model.addModulation (route.source, route.target, route.amount).ok());
            for (const auto& [lfo, points] : shapes)
            {
                const auto id = lfo + ".shape";
                const auto index = *patch::indexOf (id);
                const auto shape = patch::toJsonValue (parameters[index], model.state().values[index]);
                REQUIRE (model.setLfoPoints (lfo, patch::toJson (points)).ok());
                const std::vector<patch::ParamEdit> asItWas { { id, shape } }; // drawing switches to `drawn`
                REQUIRE (model.setParams (asItWas).ok());
            }
            return 0;
        });

    const auto stressed = playOneNote (p), expected = playOneNote (fresh);
    CHECK (expected.getMagnitude (0, expected.getNumSamples()) > 0.01f);
    for (int channel = 0; channel < 2; ++channel)
        CHECK (std::memcmp (stressed.getReadPointer (channel), expected.getReadPointer (channel),
                            sizeof (float) * static_cast<std::size_t> (expected.getNumSamples()))
               == 0);
}

TEST_CASE ("the stress test's player notices a block that comes late (R92)", "[engine][handover][timing]")
{
    engine::SynthProcessor p;
    p.setRateAndBufferSizeDetails (sampleRate, block);
    p.prepareToPlay (sampleRate, block);
    Player player (p, 100, 50);
    REQUIRE (player.start());
    while (! player.done)
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
    REQUIRE (player.stopThread (5000));
    CHECK (player.missed >= 1);
    CHECK (player.slowest >= 2.0);
}
