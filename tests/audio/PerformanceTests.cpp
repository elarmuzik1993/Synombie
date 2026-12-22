// CPU budget (NFR-03): one instance with every voice sounding must render in under 10% of one
// core at 48 kHz, 128 frames. The binding measurement is the profile on the reference Apple M1
// Mac (PLAN.md, M1); this test runs everywhere so a slowdown shows up in verify.sh first.
// The budget is enforced only in optimised builds without sanitizers; other builds just report.
#include "support/OfflineRenderer.h"
#include "synombie/dsp/VoicePool.h"
#include "synombie/engine/SynthProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <chrono>
#include <cstdio>

using synombie::dsp::VoicePool;
using synombie::engine::SynthProcessor;
namespace params = synombie::engine::params;
using namespace synombie::test;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr double seconds = 10.0;
constexpr double cpuBudget = 0.10; // fraction of one core (NFR-03)

#if defined(NDEBUG) && ! defined(SYNOMBIE_SANITIZED)
constexpr bool enforceBudget = true;
#else
constexpr bool enforceBudget = false;
#endif
} // namespace

TEST_CASE ("cpu: every voice sounding stays within the CPU budget", "[audio][performance]")
{
    SynthProcessor p;
    auto* unison = p.getState().getParameter (params::idFor ("osc1.unison_voices").getParamID());
    REQUIRE (unison != nullptr);
    unison->setValueNotifyingHost (unison->convertTo0to1 (7.0f)); // NFR-03: 7-voice unison

    // Without the mod matrix and effects, then with every source at work, every voice filtering on
    // its own, and drive, delay and reverb on.
    const auto modulated = GENERATE (false, true);
    if (modulated)
    {
        const std::vector<synombie::patch::ParamEdit> effects { { "fx.drive", 0.4 },
                                                                { "fx.delay_mix", 0.5 },
                                                                { "fx.reverb_mix", 0.3 } };
        REQUIRE (
            p.getPatchBinding().edit ([&] (synombie::patch::Patch& model) { return model.setParams (effects); }).ok());
        using Route = std::array<const char*, 2>;
        for (const auto& [source, target] :
             { Route { "env2", "filter.cutoff_hz" }, Route { "lfo1", "osc1.wt_pos" }, Route { "lfo2", "osc1.level" },
               Route { "velocity", "filter.resonance" }, Route { "env2", "fx.drive" } })
            REQUIRE (
                p.getPatchBinding()
                    .edit ([&] (synombie::patch::Patch& model) { return model.addModulation (source, target, 0.2); })
                    .ok());
    }

    RenderSettings settings;
    settings.sampleRate = sampleRate;
    settings.blockSizes = { 128 };
    for (int v = 0; v < VoicePool::maxVoices; ++v)
        settings.midi.push_back ({ v, juce::MidiMessage::noteOn (1, 36 + 5 * v, 0.8f) });

    const auto numSamples = static_cast<int> (sampleRate * seconds);
    const auto input = silence (numSamples);

    // Best of three: the least disturbed run is the closest to the processor's own cost.
    double best = 1.0e9;
    for (int run = 0; run < 3; ++run)
    {
        const auto start = std::chrono::steady_clock::now();
        const auto result = renderOffline (p, input, settings);
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
        REQUIRE (result.allocationsInProcessBlock == 0);
        best = std::min (best, elapsed.count());
    }

    const auto cpu = best / seconds;
    std::printf ("cpu: %d voices, 7-voice unison%s, 128 frames at 48 kHz: %.3f%% of one core (budget %.0f%%)%s\n",
                 VoicePool::maxVoices, modulated ? ", 5 mod routes, drive, delay, reverb" : "", 100.0 * cpu,
                 100.0 * cpuBudget, enforceBudget ? "" : ", not enforced in this build");

    if constexpr (enforceBudget)
        CHECK (cpu < cpuBudget);
}
