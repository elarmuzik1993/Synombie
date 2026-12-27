// Route resolution and the modulation maths against the prototype's modded() / norm_array()
// (reference/synthproto/engine.py).
#include "synombie/dsp/Filter.h"
#include "synombie/dsp/VoicePool.h"
#include "synombie/patch/Patch.h"
#include "synombie/render/Modulation.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace synombie;
using Catch::Matchers::WithinRel;
using render::modulatedValue;

TEST_CASE ("routes resolve to source and target indices", "[render]")
{
    patch::Patch p;
    p.addModulation ("lfo1", "filter.cutoff_hz", 0.3);
    p.addModulation ("modwheel", "fx.drive", -0.5);

    const auto routes = render::resolveRoutes (p.state());
    REQUIRE (routes.size() == 2);
    CHECK (schema::modSources()[routes[0].source] == "lfo1");
    CHECK (schema::parameters()[routes[0].target].id == "filter.cutoff_hz");
    CHECK (routes[0].amount == 0.3);
    CHECK (schema::modSources()[routes[1].source] == "modwheel");
    CHECK (schema::parameters()[routes[1].target].id == "fx.drive");

    auto unknown = p.state();
    unknown.mods.push_back ({ "lfo9", "fx.drive", 0.1 });
    unknown.mods.push_back ({ "lfo1", "no.such", 0.1 });
    CHECK (render::resolveRoutes (unknown).size() == 2);
}

TEST_CASE ("the voices' routes carry each amount in its target's units", "[render]")
{
    using dsp::ModSource;
    using dsp::ModTarget;
    patch::Patch p;
    p.addModulation ("env2", "filter.cutoff_hz", 0.4);
    p.addModulation ("lfo1", "osc1.wt_pos", 0.2);
    p.addModulation ("lfo2", "osc2.level", -0.3);
    p.addModulation ("velocity", "filter.resonance", 1.0);
    p.addModulation ("modwheel", "osc1.level", 0.5);
    p.addModulation ("lfo1", "osc2.wt_pos", -1.0);
    p.addModulation ("lfo1", "fx.drive", 0.9);
    p.addModulation ("env3", "voice.pitch_st", 0.25);
    p.addModulation ("lfo2", "voice.tune_cents", 0.15);
    p.addModulation ("modwheel", "lfo2.depth", 0.8);
    p.addModulation ("env2", "lfo4.depth", -0.6);

    const auto routes = render::voiceRoutes (p.state());
    CHECK_THAT (routes.at (ModSource::lfo1, ModTarget::osc1Position), WithinRel (0.2, 1e-12));
    CHECK_THAT (routes.at (ModSource::lfo2, ModTarget::osc2Level), WithinRel (-0.3, 1e-12));
    CHECK_THAT (routes.at (ModSource::velocity, ModTarget::resonance), WithinRel (1.0, 1e-12));
    CHECK_THAT (routes.at (ModSource::modWheel, ModTarget::osc1Level), WithinRel (0.5, 1e-12));
    CHECK_THAT (routes.at (ModSource::lfo1, ModTarget::osc2Position), WithinRel (-1.0, 1e-12));
    CHECK_THAT (routes.at (ModSource::lfo1, ModTarget::drive), WithinRel (0.9, 1e-12));
    CHECK_THAT (routes.at (ModSource::env3, ModTarget::pitch), WithinRel (12.0, 1e-12));    // semitones
    CHECK_THAT (routes.at (ModSource::lfo2, ModTarget::fineTune), WithinRel (30.0, 1e-12)); // cents
    CHECK_THAT (routes.at (ModSource::modWheel, ModTarget::lfo2Depth), WithinRel (0.8, 1e-12));
    CHECK_THAT (routes.at (ModSource::env2, ModTarget::lfo4Depth), WithinRel (-0.6, 1e-12));

    // Octaves on the cutoff land where the prototype's norm_array() does.
    const auto octaves = routes.at (ModSource::env2, ModTarget::cutoff);
    const auto& cutoff = *schema::find ("filter.cutoff_hz");
    CHECK_THAT (200.0 * std::exp2 (octaves), WithinRel (modulatedValue (cutoff, 200.0, 0.4), 1e-9));

    int set = 0;
    for (const auto& source : routes.amounts)
        for (const auto amount : source)
            set += std::abs (amount) > 0.0 ? 1 : 0;
    CHECK (set == 11);
}

TEST_CASE ("the voices get the patch's drawn shapes, a triangle where there is none", "[render][lfo]")
{
    patch::Patch p;
    p.addModulation ("lfo3", "fx.drive", 0.5);
    REQUIRE (p.setLfoPoints ("lfo3", nlohmann::json::parse ("[[0, 1, 0.25], [0.5, -1], [1, 0.5]]")).ok());
    const auto modulation = render::voiceModulation (p.state());
    CHECK (modulation.routes.amounts == render::voiceRoutes (p.state()).amounts);
    CHECK (modulation.curves[0] == dsp::undrawn);
    dsp::LfoCurve drawn;
    drawn.points = { { { 0.0, 1.0, 0.25 }, { 0.5, -1.0, 0.0 }, { 1.0, 0.5, 0.0 } } };
    CHECK (modulation.curves[2] == drawn);
}

TEST_CASE ("the voices' sources and targets are the schema's", "[render]")
{
    const auto sources = schema::modSources();
    REQUIRE (sources.size() == dsp::numModSources);
    CHECK (sources[static_cast<std::size_t> (dsp::ModSource::env2)] == "env2");
    CHECK (sources[static_cast<std::size_t> (dsp::ModSource::env3)] == "env3");
    CHECK (sources[static_cast<std::size_t> (dsp::ModSource::lfo1)] == "lfo1");
    CHECK (sources[static_cast<std::size_t> (dsp::ModSource::lfo2)] == "lfo2");
    CHECK (sources[static_cast<std::size_t> (dsp::ModSource::lfo3)] == "lfo3");
    CHECK (sources[static_cast<std::size_t> (dsp::ModSource::lfo4)] == "lfo4");
    CHECK (sources[static_cast<std::size_t> (dsp::ModSource::velocity)] == "velocity");
    CHECK (sources[static_cast<std::size_t> (dsp::ModSource::modWheel)] == "modwheel");

    // Every modulatable parameter is a target, and dsp clamps the cutoff and the pitch where the knobs end.
    std::size_t modulatable = 0;
    for (const auto& spec : schema::parameters())
        modulatable += spec.modulatable ? 1 : 0;
    CHECK (modulatable == dsp::numModTargets);
    const auto& cutoff = *schema::find ("filter.cutoff_hz");
    CHECK_THAT (cutoff.minimum, WithinRel (dsp::minCutoffHz, 1e-12));
    CHECK_THAT (cutoff.maximum, WithinRel (dsp::maxCutoffHz, 1e-12));
    const auto& pitch = *schema::find ("voice.pitch_st");
    CHECK_THAT (pitch.maximum, WithinRel (dsp::VoicePool::maxPitchSemitones, 1e-12));
    CHECK_THAT (pitch.minimum, WithinRel (-dsp::VoicePool::maxPitchSemitones, 1e-12));
    const auto& fineTune = *schema::find ("voice.tune_cents");
    CHECK_THAT (fineTune.maximum, WithinRel (dsp::VoicePool::maxTuneCents, 1e-12));
    CHECK_THAT (fineTune.minimum, WithinRel (-dsp::VoicePool::maxTuneCents, 1e-12));
}

TEST_CASE ("modulation moves the knob position, log or linear", "[render]")
{
    const auto& cutoff = *schema::find ("filter.cutoff_hz"); // 20..20000 Hz, log
    const auto& drive = *schema::find ("fx.drive");          // 0..1, linear

    CHECK_THAT (modulatedValue (cutoff, 8000.0, 0.0), WithinRel (8000.0, 1e-12));
    CHECK_THAT (modulatedValue (drive, 0.25, 0.5), WithinRel (0.75, 1e-12));

    // A quarter of the travel up from 200 Hz: 200 * 1000^0.25 on a three-decade knob.
    CHECK_THAT (modulatedValue (cutoff, 200.0, 0.25), WithinRel (200.0 * std::pow (1000.0, 0.25), 1e-9));

    // Clamped at the ends of the knob, never past.
    CHECK_THAT (modulatedValue (cutoff, 8000.0, 5.0), WithinRel (20000.0, 1e-12));
    CHECK_THAT (modulatedValue (drive, 0.25, -1.0), Catch::Matchers::WithinAbs (0.0, 1e-12));
}
