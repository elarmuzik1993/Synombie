// Mod routes through the whole engine (ENG-05): from the patch model over the hand-over to the
// voices, the mod wheel from MIDI, and plugin state, with no allocation in processBlock.
#include "support/OfflineRenderer.h"
#include "synombie/engine/SynthProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cstdlib>
#include <string>
#include <vector>

using synombie::engine::SynthProcessor;
namespace patch = synombie::patch;
using namespace synombie::test;
using Catch::Matchers::WithinRel;

namespace
{
// Unfiltered, a flat envelope, osc1 at level 0.2, 0 dB: a note at full velocity peaks at 0.2.
void plainSound (SynthProcessor& p)
{
    const std::vector<patch::ParamEdit> edits { { "filter.enabled", false },
                                                { "env1.attack_ms", 0.5 },
                                                { "env1.sustain", 1.0 },
                                                { "osc1.level", 0.2 },
                                                { "master.volume_db", 0 } };
    REQUIRE (p.getPatchBinding().edit ([&] (patch::Patch& model) { return model.setParams (edits); }).ok());
}

void addRoute (SynthProcessor& p, const char* source, const char* target, double amount)
{
    REQUIRE (p.getPatchBinding()
                 .edit ([&] (patch::Patch& model) { return model.addModulation (source, target, amount); })
                 .ok());
}

void removeRoute (SynthProcessor& p, const char* source, const char* target)
{
    REQUIRE (
        p.getPatchBinding().edit ([&] (patch::Patch& model) { return model.removeModulation (source, target); }).ok());
}

RenderSettings oneNote()
{
    RenderSettings settings;
    settings.blockSizes = { 128 };
    settings.midi = { { 0, juce::MidiMessage::noteOn (1, 93, 1.0f) } };
    return settings;
}
} // namespace

TEST_CASE ("a route in the patch is heard, and removing it is too", "[engine][modulation]")
{
    SynthProcessor p;
    plainSound (p);
    addRoute (p, "velocity", "osc1.level", 0.5);

    auto settings = oneNote();
    settings.beforeBlock = [&p] (int firstSample)
    {
        if (firstSample == 128 * 100)
            removeRoute (p, "velocity", "osc1.level"); // mid-note, on the message thread
    };
    const auto result = renderOffline (p, silence (128 * 200), settings);
    CHECK (result.allocationsInProcessBlock == 0); // R01: nor a free, the object goes back (R21)
    CHECK_THAT (result.output.getMagnitude (0, 4800, 7200), WithinRel (0.7f, 3e-3f));
    CHECK_THAT (result.output.getMagnitude (0, 128 * 100 + 1200, 128 * 100 - 1200), WithinRel (0.2f, 3e-3f));
}

TEST_CASE ("the mod wheel reaches the voices on its sample's block", "[engine][modulation][midi]")
{
    SynthProcessor p;
    plainSound (p);
    addRoute (p, "modwheel", "osc1.level", 0.6);

    auto settings = oneNote();
    settings.midi.push_back ({ 9600, juce::MidiMessage::controllerEvent (1, 1, 127) });
    const auto result = renderOffline (p, silence (19200), settings);
    CHECK (result.allocationsInProcessBlock == 0);
    CHECK_THAT (result.output.getMagnitude (0, 4800, 4800), WithinRel (0.2f, 3e-3f));
    CHECK_THAT (result.output.getMagnitude (0, 9600 + 1200, 8000), WithinRel (0.8f, 3e-3f));
}

TEST_CASE ("vibrato and a pitch drop reach the voices without allocating (ENG-22)", "[engine][modulation][pitch]")
{
    // An octave down for the whole note: half as many cycles as the note has.
    SynthProcessor p;
    plainSound (p);
    addRoute (p, "velocity", "voice.pitch_st", -0.25);
    addRoute (p, "lfo2", "voice.tune_cents", 0.15);
    const auto result = renderOffline (p, silence (48000), oneNote());
    CHECK (result.allocationsInProcessBlock == 0);
    int cycles = 0;
    for (int i = 1; i < 48000; ++i)
        cycles += result.output.getSample (0, i - 1) < 0.0f && result.output.getSample (0, i) >= 0.0f ? 1 : 0;
    CHECK (std::abs (cycles - 880) <= 2); // the vibrato, a cycle a second, evens out
}

TEST_CASE ("the wheel brings in an LFO kept at depth 0, without allocating (ENG-23)", "[engine][modulation][midi]")
{
    SynthProcessor p;
    plainSound (p);
    const std::vector<patch::ParamEdit> edits { { "lfo2.shape", "square" },
                                                { "lfo2.rate_hz", 5 },
                                                { "lfo2.depth", 0 } };
    REQUIRE (p.getPatchBinding().edit ([&] (patch::Patch& model) { return model.setParams (edits); }).ok());
    addRoute (p, "lfo2", "osc1.level", 0.6);
    addRoute (p, "modwheel", "lfo2.depth", 1.0);

    auto settings = oneNote();
    settings.midi.push_back ({ 24000, juce::MidiMessage::controllerEvent (1, 1, 127) });
    const auto result = renderOffline (p, silence (48000), settings);
    CHECK (result.allocationsInProcessBlock == 0);
    CHECK_THAT (result.output.getMagnitude (0, 4800, 19200), WithinRel (0.2f, 3e-3f));
    CHECK_THAT (result.output.getMagnitude (0, 25200, 22800), WithinRel (0.8f, 3e-3f));
}

TEST_CASE ("routes come back with the plugin state", "[engine][modulation][state]")
{
    SynthProcessor saved;
    plainSound (saved);
    addRoute (saved, "velocity", "osc1.level", 0.3);
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    SynthProcessor loaded;
    loaded.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    const auto result = renderOffline (loaded, silence (9600), oneNote());
    CHECK_THAT (result.output.getMagnitude (0, 4800, 4800), WithinRel (0.5f, 3e-3f));
}

TEST_CASE ("more route changes than the hand-over holds: the last one still arrives (R27)", "[engine][modulation]")
{
    SynthProcessor p;
    plainSound (p);
    for (int i = 0; i < 40; ++i) // the audio is stopped: nobody takes them
        addRoute (p, "velocity", "osc1.level", 0.01 * i);

    auto settings = oneNote();
    settings.beforeBlock = [&p] (int firstSample)
    {
        if (firstSample == 128 * 10) // the ring has room again; any edit, like the timer's tick, retries
            p.getPatchBinding().edit ([] (patch::Patch&) { return true; });
    };
    const auto result = renderOffline (p, silence (128 * 100), settings);
    CHECK (result.allocationsInProcessBlock == 0);
    CHECK_THAT (result.output.getMagnitude (0, 4800, 7200), WithinRel (0.59f, 3e-3f));
}
