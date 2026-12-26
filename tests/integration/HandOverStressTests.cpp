// The engine under a player and an agent at once (AUDIO-THREAD.md R92, NFR-01, NFR-02): the audio
// callback paced in real time on its own thread while the message thread moves knobs and swaps the
// mod routes. The prototype's version, reference/rt/rt_handoff.cpp, still covers wavetable swaps.
#include "support/AllocationTracker.h"
#include "support/OfflineRenderer.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>

using namespace synombie;
using namespace synombie::test;
using Clock = std::chrono::steady_clock;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int block = 128;
constexpr int blocks = static_cast<int> (10 * sampleRate) / block; // 10 s

/** The audio thread: processBlock at the pace a device calls it, counting what must not happen. */
class Player : public juce::Thread
{
public:
    explicit Player (engine::SynthProcessor& p)
        : juce::Thread ("stress audio"),
          processor (p)
    {
    }

    void run() override
    {
        const auto period = std::chrono::duration<double> (block / sampleRate);
        juce::AudioBuffer<float> audio (2, block);
        juce::MidiBuffer midi;
        midi.ensureSize (256);
        const auto began = Clock::now();
        for (int n = 0; n < blocks; ++n)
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
            const auto took = std::chrono::duration<double> (Clock::now() - start);
            slowest = std::max (slowest, took.count() / period.count());
            missed += took > period ? 1 : 0;

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < block; ++i)
                    finite = finite && std::isfinite (audio.getSample (channel, i));

            // Waits without sleeping. Asleep between blocks this light, an M1 core slows its clock, and the
            // same block then takes ten times as long: that would time the power saving, not the engine.
            const auto next = began + std::chrono::duration_cast<Clock::duration> (period * (n + 1));
            while (Clock::now() < next)
            {
            }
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
    REQUIRE (player.startThread (juce::Thread::Priority::highest));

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
        }
        std::this_thread::sleep_for (std::chrono::microseconds (random() % 2000));
    }
    REQUIRE (player.stopThread (5000));

    std::printf (
        "stress: %d knob moves and %d route changes in 10 s; slowest block %.0f%% of its deadline, %d missed\n", knobs,
        swaps, 100.0 * player.slowest, player.missed);
    CHECK (knobs > 1000);
    CHECK (swaps > 1000);
    CHECK (player.heapCalls == 0);
    CHECK (player.finite);
#if JUCE_MAC && JUCE_ARM && defined(NDEBUG) && ! defined(SYNOMBIE_SANITIZED)
    // TEST-PLAN "realtime": zero on the M1 Mac, reported elsewhere. GitHub's Macs are virtual machines
    // that share a host, which can take the core away for longer than a block.
    if (juce::SystemStats::getEnvironmentVariable ("GITHUB_ACTIONS", {}).isEmpty())
        CHECK (player.missed == 0);
#endif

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
    fresh.getPatchBinding().edit (
        [&] (patch::Patch& model)
        {
            for (const auto& route : routes)
                REQUIRE (model.addModulation (route.source, route.target, route.amount).ok());
            return 0;
        });

    const auto stressed = playOneNote (p), expected = playOneNote (fresh);
    CHECK (expected.getMagnitude (0, expected.getNumSamples()) > 0.01f);
    for (int channel = 0; channel < 2; ++channel)
        CHECK (std::memcmp (stressed.getReadPointer (channel), expected.getReadPointer (channel),
                            sizeof (float) * static_cast<std::size_t> (expected.getNumSamples()))
               == 0);
}
