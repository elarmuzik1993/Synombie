// Drive and delay through the whole engine (ENG-06): the knobs are heard, echoes outlive the notes
// and the host is told, in stereo and mono, with no allocation in processBlock.
#include "support/OfflineRenderer.h"
#include "synombie/engine/SynthProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <vector>

using synombie::engine::SynthProcessor;
namespace patch = synombie::patch;
using namespace synombie::test;
using Catch::Matchers::WithinRel;

namespace
{
void set (SynthProcessor& p, std::vector<patch::ParamEdit> edits)
{
    REQUIRE (p.getPatchBinding().edit ([&] (patch::Patch& model) { return model.setParams (edits); }).ok());
}

// A plain sine peaking at 0.5, silent 2 ms after its note-off.
void plainSound (SynthProcessor& p)
{
    set (p,
         { { "filter.enabled", false },
           { "env1.attack_ms", 0.5 },
           { "env1.sustain", 1.0 },
           { "env1.release_ms", 1 },
           { "osc1.level", 0.5 },
           { "master.volume_db", 0 } });
}

RenderSettings shortNote()
{
    RenderSettings settings;
    settings.blockSizes = { 128, 33 };
    settings.midi = { { 0, juce::MidiMessage::noteOn (1, 81, 1.0f) }, { 4800, juce::MidiMessage::noteOff (1, 81) } };
    return settings;
}
} // namespace

TEST_CASE ("the drive knobs are heard", "[engine][effects]")
{
    SynthProcessor p;
    plainSound (p);
    set (p, { { "fx.drive", 1.0 }, { "master.volume_db", -20 } }); // clear of the limiter
    const auto driven = renderOffline (p, silence (4800), shortNote());
    CHECK (driven.allocationsInProcessBlock == 0);
    CHECK_THAT (driven.output.getMagnitude (0, 1200, 3600), WithinRel (0.1f, 2e-3f)); // tanh (10.5) / tanh (21)

    set (p, { { "fx.drive_mix", 0 } });
    CHECK_THAT (renderOffline (p, silence (4800), shortNote()).output.getMagnitude (0, 1200, 3600),
                WithinRel (0.05f, 2e-3f));
}

TEST_CASE ("a patch that is too loud is turned down, not clipped (ENG-16)", "[engine][effects]")
{
    // Eight notes of a wide saw at the loudest settings: far over full scale without the limiter.
    SynthProcessor p;
    set (p,
         { { "osc1.wavetable", "saw" },
           { "osc1.unison_voices", 7 },
           { "osc1.level", 1.0 },
           { "filter.enabled", false },
           { "env1.sustain", 1.0 },
           { "master.volume_db", 6 } });
    RenderSettings settings;
    settings.blockSizes = { 128, 33 };
    for (const auto note : { 36, 43, 48, 52, 55, 60, 64, 67 })
        settings.midi.push_back ({ 0, juce::MidiMessage::noteOn (1, note, 1.0f) });
    const auto loud = renderOffline (p, silence (48000), settings);
    CHECK (loud.allocationsInProcessBlock == 0);
    const auto peak = loud.output.getMagnitude (0, 48000);
    CHECK (peak > 0.9f);
    CHECK (peak <= 0.967f);
}

TEST_CASE ("the delay repeats after the note, at its time and level", "[engine][effects]")
{
    SynthProcessor p;
    plainSound (p);
    set (p, { { "fx.delay_ms", 250 }, { "fx.delay_feedback", 0.5 }, { "fx.delay_mix", 1.0 } });
    const auto result = renderOffline (p, silence (48000), shortNote());
    const auto& out = result.output;
    CHECK (result.allocationsInProcessBlock == 0);
    CHECK_THAT (out.getMagnitude (0, 1200, 3500), WithinRel (0.25f, 2e-3f));         // dry, ducked by half
    CHECK (out.getMagnitude (0, 5000, 6900) < 1.0e-9f);                              // before the first repeat
    CHECK_THAT (out.getMagnitude (0, 12000 + 1200, 3500), WithinRel (0.5f, 2e-3f));  // the first
    CHECK_THAT (out.getMagnitude (0, 24000 + 1200, 3500), WithinRel (0.25f, 2e-3f)); // the second
}

TEST_CASE ("the host hears how long the echoes last", "[engine][effects]")
{
    SynthProcessor p;
    plainSound (p);
    const auto dry = p.getTailLengthSeconds();
    set (p, { { "fx.delay_ms", 500 }, { "fx.delay_feedback", 0.5 } });
    CHECK_THAT (p.getTailLengthSeconds(), WithinRel (dry, 1e-6)); // no mix, no echoes
    set (p, { { "fx.delay_mix", 0.5 } });
    // 0.5^14 is the first below -80 dB; one repeat comes before any feedback.
    CHECK_THAT (p.getTailLengthSeconds() - dry, WithinRel (15 * 0.5, 1e-3));
}

TEST_CASE ("the reverb rings after the note, on both sides differently, and the host hears how long",
           "[engine][effects]")
{
    SynthProcessor p;
    plainSound (p);
    const auto dry = p.getTailLengthSeconds();
    set (p, { { "fx.reverb_decay_ms", 3000 } });
    CHECK_THAT (p.getTailLengthSeconds(), WithinRel (dry, 1e-6)); // no mix, no room
    set (p, { { "fx.reverb_mix", 1.0 } });
    CHECK_THAT (p.getTailLengthSeconds() - dry, WithinRel (4.02, 1e-3)); // to -80 dB, after the pre-delay
    set (p, { { "fx.reverb_decay_ms", 100 }, { "fx.reverb_size", 1.0 } });
    CHECK (p.getTailLengthSeconds() - dry > 3.0); // a large room's own ring

    set (p, { { "fx.reverb_decay_ms", 3000 }, { "fx.reverb_size", 0.5 } });
    const auto result = renderOffline (p, silence (96000), shortNote());
    const auto& out = result.output;
    CHECK (result.allocationsInProcessBlock == 0);
    CHECK (out.getMagnitude (0, 24000, 4800) > 0.01f);
    CHECK (out.getMagnitude (0, 86400, 4800) < out.getMagnitude (0, 24000, 4800));
    float apart = 0.0f;
    for (int i = 24000; i < 28800; ++i)
        apart = juce::jmax (apart, std::abs (out.getSample (0, i) - out.getSample (1, i)));
    CHECK (apart > 0.01f);
}

TEST_CASE ("the effects play in mono too", "[engine][effects]")
{
    SynthProcessor p;
    plainSound (p);
    set (p, { { "fx.delay_ms", 250 }, { "fx.delay_feedback", 0 }, { "fx.delay_mix", 1.0 } });
    juce::AudioProcessor::BusesLayout mono;
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    REQUIRE (p.setBusesLayout (mono));
    p.setRateAndBufferSizeDetails (48000.0, 256);
    p.prepareToPlay (48000.0, 256);

    juce::AudioBuffer<float> buffer (1, 256);
    float echo = 0.0f;
    for (int block = 0; block < 64; ++block)
    {
        juce::MidiBuffer midi;
        if (block == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 81, 1.0f), 0);
        if (block == 19)
            midi.addEvent (juce::MidiMessage::noteOff (1, 81), 0);
        p.processBlock (buffer, midi);
        if (block >= 52 && block < 60)
            echo = juce::jmax (echo, buffer.getMagnitude (0, 0, 256));
    }
    CHECK_THAT (echo, WithinRel (0.5f, 2e-3f));
}
