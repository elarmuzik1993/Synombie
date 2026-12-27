// Edits while a note sounds, none of which may click: a chat turn and its Reject (AUDIO-THREAD.md
// R94) and every stepped parameter through all its values (R95).
//
// A click is a sample step larger than any in the same note played plainly, before or after the
// edit. The sounds are smooth ones, sines through a low filter, whose own steps are small.
#include "support/OfflineRenderer.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

using namespace synombie;
using namespace synombie::test;
using Edits = std::vector<patch::ParamEdit>;

namespace
{
constexpr int second = 48000;

/** One held note; `atBlock` edits the patch before each block, on the message thread. */
RenderResult play (engine::SynthProcessor& p, int samples, std::function<void (int)> atBlock = {})
{
    RenderSettings settings;
    settings.blockSizes = { 128 };
    // The wheel a little up, so voice.bend_range_st is heard.
    settings.midi = { { 0, juce::MidiMessage::pitchWheel (1, 9000) }, { 0, juce::MidiMessage::noteOn (1, 45, 0.8f) } };
    settings.beforeBlock = std::move (atBlock);
    return renderOffline (p, silence (samples), settings);
}

void set (engine::SynthProcessor& p, const Edits& edits)
{
    const auto result = p.getPatchBinding().edit ([&] (patch::Patch& model) { return model.setParams (edits); });
    INFO (result.error);
    REQUIRE (result.ok());
    REQUIRE (result.warnings.empty());
}

float largestStep (const juce::AudioBuffer<float>& x, int from, int to)
{
    float step = 0.0f;
    for (int channel = 0; channel < x.getNumChannels(); ++channel)
        for (int i = std::max (from, 1); i < to; ++i)
            step = std::max (step, std::abs (x.getSample (channel, i) - x.getSample (channel, i - 1)));
    return step;
}

bool allFinite (const juce::AudioBuffer<float>& x)
{
    for (int channel = 0; channel < x.getNumChannels(); ++channel)
        for (int i = 0; i < x.getNumSamples(); ++i)
            if (! std::isfinite (x.getSample (channel, i)))
                return false;
    return true;
}
} // namespace

TEST_CASE ("a chat turn and its Reject change a sounding note without a click (R94)", "[audio][realtime][mid-note]")
{
    const Edits base {
        { "osc1.wt_pos", 0.1 }, { "filter.cutoff_hz", 900 }, { "env1.sustain", 1 }, { "master.volume_db", -18 }
    }; // clear of the output limiter
    const Edits turn { { "filter.cutoff_hz", 400 },
                       { "filter.resonance", 0.5 },
                       { "osc1.level", 0.4 },
                       { "osc1.wt_pos", 0.3 },
                       { "lfo1.rate_hz", 3 } };
    const auto route = [] (engine::SynthProcessor& p)
    { REQUIRE (p.getPatchBinding().addModulation ("lfo1", "filter.cutoff_hz", 0.15).ok()); };
    const Edits table { { "osc1.wavetable", "formant" } };

    // The plain renders: the patch as it stands before the turn and after each of its calls.
    float limit = 0.0f;
    juce::AudioBuffer<float> untouched;
    for (int calls = 0; calls <= 3; ++calls)
    {
        engine::SynthProcessor p;
        set (p, base);
        if (calls > 0)
            set (p, turn);
        if (calls > 1)
            route (p);
        if (calls > 2)
            set (p, table);
        const auto plain = play (p, 2 * second).output;
        limit = std::max (limit, largestStep (plain, 0, plain.getNumSamples()));
        if (calls == 0)
            untouched = plain;
    }

    // The same turn at several moments of the wave.
    const int start = 40 + GENERATE (0, 1, 2, 3, 5, 8, 13, 21);
    CAPTURE (start);
    engine::SynthProcessor p;
    set (p, base);
    auto& binding = p.getPatchBinding();
    const auto result = play (p, 2 * second,
                              [&, block = 0] (int) mutable
                              {
                                  if (block == start)
                                  {
                                      binding.edit ([] (patch::Patch& model) { return model.begin ("turn"), 0; });
                                      set (p, turn);
                                  }
                                  if (block == start + 60)
                                      route (p);
                                  if (block == start + 120)
                                      set (p, table);
                                  if (block == start + 250)
                                      binding.edit ([] (patch::Patch& model) { return model.reject(), 0; });
                                  ++block;
                              });

    CHECK (result.allocationsInProcessBlock == 0);
    CHECK (allFinite (result.output));
    CHECK (largestStep (result.output, 0, 2 * second) <= limit * 1.001f);

    // It did something, and Reject took back all of it: the note ends as if never touched.
    const auto difference = [&] (int from, int to)
    {
        float d = 0.0f;
        for (int i = from; i < to; ++i)
            d = std::max (d, std::abs (result.output.getSample (0, i) - untouched.getSample (0, i)));
        return d;
    };
    CHECK (difference (0, start * 128) <= 0.0f);
    CHECK (difference (start * 128, second) > 0.02f);
    CHECK (difference (2 * second - 9600, 2 * second) < 1.0e-4f);
}

TEST_CASE ("drawing an LFO's shape while a note sounds does not click or allocate (ENG-20)",
           "[audio][realtime][mid-note]")
{
    const std::vector<const char*> drawings { "[[0, -1], [0.5, 1], [1, -1]]", "[[0, 1, 0.8], [1, -1]]",
                                              "[[0, -1], [0.25, -1], [0.25, 1], [0.5, 1], [0.5, 0], [1, 0]]",
                                              "[[0, 0.2], [1, 0.2]]" };
    const auto draw = [] (engine::SynthProcessor& p, const char* points)
    {
        REQUIRE (p.getPatchBinding()
                     .edit ([&] (patch::Patch& model)
                            { return model.setLfoPoints ("lfo1", nlohmann::json::parse (points)); })
                     .ok());
    };
    const auto prepare = [&] (engine::SynthProcessor& p)
    {
        set (
            p,
            { { "filter.cutoff_hz", 900 }, { "env1.sustain", 1 }, { "lfo1.rate_hz", 7 }, { "master.volume_db", -12 } });
        REQUIRE (p.getPatchBinding().addModulation ("lfo1", "osc1.level", 0.3).ok());
        REQUIRE (p.getPatchBinding().addModulation ("lfo1", "filter.cutoff_hz", 0.1).ok());
    };

    float limit = 0.0f;
    for (const auto* points : drawings)
    {
        engine::SynthProcessor p;
        prepare (p);
        draw (p, points);
        limit = std::max (limit, largestStep (play (p, 2 * second).output, 0, 2 * second));
    }

    engine::SynthProcessor p;
    prepare (p);
    draw (p, drawings[0]);
    const auto result = play (p, 2 * second,
                              [&, block = 0] (int) mutable
                              {
                                  if (++block % 11 == 0) // every 29 ms, at every place in the cycle
                                      draw (p, drawings[static_cast<std::size_t> (block / 11) % drawings.size()]);
                              });
    CHECK (result.allocationsInProcessBlock == 0);
    CHECK (allFinite (result.output));
    CHECK (largestStep (result.output, 0, 2 * second) <= limit * 1.1f);
}

TEST_CASE ("no stepped parameter clicks, whatever it changes to mid-note (R95)", "[audio][realtime][mid-note]")
{
    // Every whole-number, on/off and choice row of the schema, so a new one is tested when it is added.
    for (const auto& spec : schema::parameters())
    {
        if (spec.kind == schema::Kind::floating)
            continue;

        std::vector<double> values;
        if (spec.kind == schema::Kind::integer)
            values = { spec.minimum, spec.maximum, spec.defaultValue,
                       std::round (0.3 * spec.minimum + 0.7 * spec.maximum) };
        else
            for (double v = 0; v <= spec.maximum; ++v)
                values.push_back (v);
        INFO (spec.id);

        // Both oscillators and LFOs at work, so every row is heard; the LFOs fast, so a plain square's
        // jumps meet the wave everywhere.
        const auto prepare = [&] (engine::SynthProcessor& p)
        {
            set (p,
                 { { "osc2.enabled", true },
                   { "osc2.level", 0.4 },
                   { "osc2.semitones", 7 },
                   { "osc1.unison_detune", 15 },
                   { "filter.cutoff_hz", 1200 },
                   { "env1.sustain", 1 },
                   { "lfo1.rate_hz", 17 },
                   { "lfo2.rate_hz", 23 } });
            REQUIRE (p.getPatchBinding().addModulation ("lfo1", "filter.cutoff_hz", 0.1).ok());
            REQUIRE (p.getPatchBinding().addModulation ("lfo2", "osc1.level", 0.1).ok());
        };
        const auto parameter = [&] (engine::SynthProcessor& p)
        { return p.getState().getParameter (engine::params::idFor (spec.id).getParamID()); };
        const auto to = [&] (engine::SynthProcessor& p, double value)
        {
            auto* knob = parameter (p);
            REQUIRE (knob != nullptr);
            knob->setValueNotifyingHost (knob->convertTo0to1 (static_cast<float> (value)));
        };

        float limit = 0.0f;
        for (const auto value : values)
        {
            engine::SynthProcessor p;
            prepare (p);
            to (p, value);
            const auto plain = play (p, 2 * second).output;
            limit = std::max (limit, largestStep (plain, 0, plain.getNumSamples()));
        }

        // A change every 24 blocks (64 ms), then every 1 to 5, some of them during a fade.
        engine::SynthProcessor p;
        prepare (p);
        const auto result = play (p, 2 * second,
                                  [&, block = 0, next = 30, change = std::size_t (0)] (int) mutable
                                  {
                                      if (block++ < next)
                                          return;
                                      // Each value to each other: strides of 1, 2, ... through the list.
                                      change +=
                                          1 + (change / values.size()) % std::max<std::size_t> (1, values.size() - 1);
                                      to (p, values[change % values.size()]);
                                      next += block < 400 ? 24 : 1 + static_cast<int> (change % 5);
                                  });
        CHECK (result.allocationsInProcessBlock == 0);
        CHECK (allFinite (result.output));
        const auto step = largestStep (result.output, 0, 2 * second);
        INFO (step << " against " << limit);
        CHECK (step <= limit * 1.1f); // unison voices beat, so a plain note may miss its own largest step
    }
}
