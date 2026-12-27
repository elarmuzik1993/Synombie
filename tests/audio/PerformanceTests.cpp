// CPU budget (NFR-03): one instance with every voice sounding must render in under 10% of one
// core at 48 kHz, 128 frames. The binding measurement is the profile on the reference Apple M1
// Mac (PLAN.md, M1); this test runs everywhere so a slowdown shows up in verify.sh first.
// The budget is enforced only in optimised builds without sanitizers; other builds just report.
#include "support/OfflineRenderer.h"
#include "synombie/dsp/VoicePool.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <vector>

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
constexpr int runs = enforceBudget ? 3 : 1; // a slow build that only reports needs no best of three
} // namespace

TEST_CASE ("cpu: every voice sounding stays within the CPU budget", "[audio][performance][timing]")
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
               Route { "velocity", "filter.resonance" }, Route { "env2", "fx.drive" }, Route { "env3", "osc1.level" },
               Route { "lfo3", "filter.cutoff_hz" }, Route { "lfo4", "filter.resonance" } })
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

    // Best of the runs: the least disturbed run is the closest to the processor's own cost.
    double best = 1.0e9;
    for (int run = 0; run < runs; ++run)
    {
        const auto start = std::chrono::steady_clock::now();
        const auto result = renderOffline (p, input, settings);
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
        REQUIRE (result.allocationsInProcessBlock == 0);
        best = std::min (best, elapsed.count());
    }

    const auto cpu = best / seconds;
    std::printf ("cpu: %d voices, 7-voice unison%s, 128 frames at 48 kHz: %.3f%% of one core (budget %.0f%%)%s\n",
                 VoicePool::maxVoices, modulated ? ", 8 mod routes, drive, delay, reverb" : "", 100.0 * cpu,
                 100.0 * cpuBudget, enforceBudget ? "" : ", not enforced in this build");

    if constexpr (enforceBudget)
        CHECK (cpu < cpuBudget);
}

TEST_CASE ("cpu: the heaviest patch finishes every block inside its deadline (R35)", "[audio][performance][timing]")
{
    // 16-voice unison on both oscillators, every route the matrix holds, every effect, LFOs drawn with
    // as many points as fit, and eight new
    // notes that steal every voice, so the eight stolen ones fade out beside them (R33).
    SynthProcessor p;
    const std::vector<synombie::patch::ParamEdit> heaviest {
        { "osc1.wavetable", "saw" },   { "osc1.unison_voices", 16 }, { "osc2.enabled", true },
        { "osc2.wavetable", "pwm" },   { "osc2.unison_voices", 16 }, { "env1.sustain", 1 },
        { "env1.release_ms", 20000 },  { "fx.drive", 0.5 },          { "fx.delay_mix", 0.5 },
        { "fx.delay_feedback", 0.95 }, { "fx.reverb_mix", 0.5 },     { "fx.reverb_decay_ms", 20000 }
    };
    auto& binding = p.getPatchBinding();
    REQUIRE (binding.edit ([&] (synombie::patch::Patch& model) { return model.setParams (heaviest); }).ok());
    int routes = 0;
    for (const auto& target : synombie::schema::parameters())
        for (const auto source : synombie::schema::modSources())
            if (target.modulatable && routes < synombie::schema::maxModRoutes)
                routes += binding.addModulation (source, target.id, 0.05).ok() ? 1 : 0;
    REQUIRE (routes == synombie::schema::maxModRoutes);
    auto zigzag = nlohmann::json::array();
    for (std::size_t i = 0; i < synombie::schema::maxLfoPoints; ++i)
        zigzag.push_back (nlohmann::json::array (
            { static_cast<double> (i) / (synombie::schema::maxLfoPoints - 1), i % 2 == 0 ? -1.0 : 1.0, 0.5 }));
    for (const auto* lfo : { "lfo1", "lfo2", "lfo3", "lfo4" })
        REQUIRE (binding.edit ([&] (synombie::patch::Patch& model) { return model.setLfoPoints (lfo, zigzag); }).ok());

    constexpr int block = 128, blocks = 1500; // 4 s
    RenderSettings settings;
    settings.sampleRate = sampleRate;
    settings.blockSizes = { block };
    for (int start = 0, note = 0; start < blocks * block; start += 200 * block, ++note)
        for (int v = 0; v < VoicePool::maxVoices; ++v)
            settings.midi.push_back ({ start, juce::MidiMessage::noteOn (1, 30 + (note % 4) + 5 * v, 0.8f) });

    // The same render each run: a block's own cost is its quickest, the rest is the machine's.
    std::vector<double> quickest (blocks, 1.0e9);
    for (int run = 0; run < runs; ++run)
    {
        const auto result = renderOffline (p, silence (blocks * block), settings);
        REQUIRE (result.allocationsInProcessBlock == 0);
        REQUIRE (result.blockSeconds.size() == quickest.size());
        for (std::size_t i = 0; i < quickest.size(); ++i)
            quickest[i] = std::min (quickest[i], result.blockSeconds[i]);
    }

    const auto slowest = *std::max_element (quickest.begin(), quickest.end());
    const auto deadline = block / sampleRate;
    std::printf ("cpu: the heaviest patch, slowest block %.0f%% of its deadline%s\n", 100.0 * slowest / deadline,
                 enforceBudget ? "" : ", not enforced in this build");
    if constexpr (enforceBudget)
        CHECK (slowest < deadline);
}
