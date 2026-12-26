// Synced LFOs in a host (RDD ENG-17): the tempo comes from its play head, at any block size.
#include "support/OfflineRenderer.h"
#include "synombie/engine/McpTools.h"
#include "synombie/engine/SynthProcessor.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <vector>

using namespace synombie;
using namespace synombie::test;
using Catch::Matchers::WithinRel;

namespace
{
/** A host that says what the test tells it to. */
struct Host : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    void say (double bpm, int numerator = 4, int denominator = 4)
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setTimeSignature (TimeSignature { numerator, denominator });
        position = info;
    }

    juce::Optional<PositionInfo> position;
};

/** A steady tone whose level an LFO switches between two: its edges can be counted. */
void chopped (engine::SynthProcessor& p, const char* sync, const char* shape = "square")
{
    auto& binding = p.getPatchBinding();
    REQUIRE (binding
                 .edit (
                     [&] (patch::Patch& model)
                     {
                         return model.setParams (std::vector<patch::ParamEdit> { { "osc1.wavetable", "sine" },
                                                                                 { "filter.enabled", false },
                                                                                 { "env1.sustain", 1 },
                                                                                 { "osc1.level", 0.5 },
                                                                                 { "lfo1.shape", shape },
                                                                                 { "lfo1.sync", sync } });
                     })
                 .ok());
    REQUIRE (binding.addModulation ("lfo1", "osc1.level", -0.4).ok());
}

RenderSettings held (std::vector<int> blocks)
{
    RenderSettings settings;
    settings.blockSizes = std::move (blocks);
    settings.midi = { { 0, juce::MidiMessage::noteOn (1, 84, 0.8f) } }; // 1047 Hz: a level every millisecond
    return settings;
}

/** Seconds from the first rise of the level to the last, over the cycles between them. */
double secondsPerCycle (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    constexpr int window = 96; // two cycles of the tone
    std::vector<float> levels;
    for (int start = 4800; start + window <= audio.getNumSamples(); start += window)
        levels.push_back (audio.getMagnitude (0, start, window));
    const auto middle = 0.5f * *std::max_element (levels.begin(), levels.end());
    std::vector<std::size_t> rises;
    for (std::size_t i = 1; i < levels.size(); ++i)
        if (levels[i - 1] < middle && levels[i] >= middle)
            rises.push_back (i);
    REQUIRE (rises.size() >= 2);
    return static_cast<double> ((rises.back() - rises.front()) * window) / sampleRate
        / static_cast<double> (rises.size() - 1);
}
} // namespace

TEST_CASE ("a synced LFO keeps the host's time, whatever the block size (ENG-17)", "[engine][tempo]")
{
    const auto bpm = GENERATE (60.0, 120.0, 174.0);
    const auto blocks = GENERATE (std::vector<int> { 32 }, std::vector<int> { 512 }, std::vector<int> { 1, 333, 64 });
    engine::SynthProcessor p;
    Host host;
    host.say (bpm);
    p.setPlayHead (&host);
    chopped (p, "1/8");

    const auto result = renderOffline (p, silence (6 * 48000), held (blocks));
    CHECK_THAT (secondsPerCycle (result.output, 48000.0), WithinRel (30.0 / bpm, 0.01));
    CHECK (result.allocationsInProcessBlock == 0);
}

TEST_CASE ("bars take the host's time signature", "[engine][tempo]")
{
    engine::SynthProcessor p;
    Host host;
    host.say (180.0, 6, 8);
    p.setPlayHead (&host);
    chopped (p, "1bar");
    CHECK_THAT (secondsPerCycle (renderOffline (p, silence (6 * 48000), held ({ 512 })).output, 48000.0),
                WithinRel (1.0, 0.01)); // three quarter notes
}

TEST_CASE ("without a tempo from the host it is 120, or the last one told", "[engine][tempo]")
{
    engine::SynthProcessor p;
    chopped (p, "1/4");
    Host host;
    const auto cycle = [&]
    { return secondsPerCycle (renderOffline (p, silence (4 * 48000), held ({ 512 })).output, 48000.0); };

    CHECK_THAT (cycle(), WithinRel (0.5, 0.01)); // no play head
    p.setPlayHead (&host);
    CHECK_THAT (cycle(), WithinRel (0.5, 0.01)); // one that says nothing
    host.say (90.0);
    CHECK_THAT (cycle(), WithinRel (60.0 / 90.0, 0.01));
    host.position = juce::AudioPlayHead::PositionInfo(); // stopped, and it leaves the tempo out
    CHECK_THAT (cycle(), WithinRel (60.0 / 90.0, 0.01));
    host.say (0.0, 0, 0); // nonsense
    CHECK_THAT (cycle(), WithinRel (60.0 / 90.0, 0.01));
}

TEST_CASE ("a change of tempo does not click", "[engine][tempo]")
{
    const auto largestStep = [] (bool changing)
    {
        engine::SynthProcessor p;
        Host host;
        host.say (120.0);
        p.setPlayHead (&host);
        chopped (p, "1/4", "sine");
        auto settings = held ({ 128 });
        settings.beforeBlock = [&, blocks = 0] (int) mutable
        {
            if (changing && ++blocks % 40 == 0)
                host.say (blocks % 80 == 0 ? 60.0 : 200.0);
        };
        const auto audio = renderOffline (p, silence (3 * 48000), settings).output;
        float step = 0.0f;
        for (int i = 4801; i < audio.getNumSamples(); ++i)
            step = std::max (step, std::abs (audio.getSample (0, i) - audio.getSample (0, i - 1)));
        return step;
    };
    CHECK (largestStep (true) <= 1.02f * largestStep (false));
}

TEST_CASE ("the ears hear a synced LFO at the song's tempo", "[engine][tempo][ears]")
{
    engine::SynthProcessor p;
    Host host;
    host.say (180.0);
    p.setPlayHead (&host);
    auto& binding = p.getPatchBinding();
    REQUIRE (binding
                 .edit (
                     [] (patch::Patch& model)
                     {
                         return model.setParams (std::vector<patch::ParamEdit> {
                             { "osc1.wt_pos", 0.66 }, { "filter.cutoff_hz", 1500 }, { "lfo1.sync", "1/4" } });
                     })
                 .ok());
    REQUIRE (binding.addModulation ("lfo1", "filter.cutoff_hz", 0.3).ok());
    renderOffline (p, silence (512)); // one block, as any host plays

    engine::McpTools tools (binding);
    auto answer =
        std::async (std::launch::async, [&tools] { return tools.call ("render_and_analyze", R"({"hold_s":3})").text; });
    while (answer.wait_for (std::chrono::seconds (0)) != std::future_status::ready)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    CHECK_THAT (nlohmann::json::parse (answer.get())["movement_rate_hz"].get<double>(), WithinRel (3.0, 0.1));
}
