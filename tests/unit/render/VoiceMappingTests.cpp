// Schema values to voice settings: every oscillator and amp envelope parameter reaches the pool.
#include "synombie/patch/Patch.h"
#include "synombie/render/VoiceMapping.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace synombie;

TEST_CASE ("the default patch maps to the default sound", "[render][voices]")
{
    const render::VoiceMapping mapping;
    const auto s = mapping.map (patch::PatchState().values);

    CHECK (s.oscillators[0].enabled);
    CHECK_FALSE (s.oscillators[1].enabled);
    CHECK (s.oscillators[0].table != nullptr);
    CHECK (s.oscillators[0].table->getNumFrames() == 64);
    CHECK (s.oscillators[0].settings.level == 0.7);
    CHECK (s.oscillators[0].settings.unisonVoices == 1);
    CHECK (s.amp.attackMs == 5.0);
    CHECK (s.amp.sustain == 0.8);
    CHECK (s.filter.enabled);
    CHECK (s.filter.type == dsp::FilterMode::lp24);
    CHECK (s.filter.cutoffHz == 8000.0);
}

TEST_CASE ("every oscillator and envelope knob reaches the voices", "[render][voices]")
{
    patch::Patch p;
    const std::vector<patch::ParamEdit> edits {
        { "osc2.enabled", true },    { "osc2.wavetable", "saw" },     { "osc2.wt_pos", 0.25 },
        { "osc2.level", 0.4 },       { "osc2.semitones", -12 },       { "osc2.fine", 7 },
        { "osc2.unison_voices", 5 }, { "osc2.unison_detune", 33 },    { "osc2.stereo_spread", 0.1 },
        { "env1.attack_ms", 12 },    { "env1.decay_ms", 900 },        { "env1.sustain", 0.3 },
        { "env1.release_ms", 1500 }, { "filter.enabled", false },     { "filter.type", "bp12" },
        { "filter.cutoff_hz", 640 }, { "filter.resonance", 0.9 },     { "env2.attack_ms", 21 },
        { "env2.decay_ms", 350 },    { "env2.sustain", 0.6 },         { "env2.release_ms", 80 },
        { "lfo1.shape", "saw" },     { "lfo1.rate_hz", 0.5 },         { "lfo2.shape", "square" },
        { "lfo2.rate_hz", 7 },       { "env3.attack_ms", 22 },        { "env3.decay_ms", 360 },
        { "env3.sustain", 0.7 },     { "env3.release_ms", 90 },       { "lfo3.shape", "triangle" },
        { "lfo3.rate_hz", 3 },       { "lfo4.shape", "random_step" }, { "lfo4.rate_hz", 9 },
    };
    REQUIRE (p.setParams (edits).error.empty());

    const render::VoiceMapping mapping;
    const auto s = mapping.map (p.state().values);
    const auto& o = s.oscillators[1];
    CHECK (o.enabled);
    CHECK (o.settings.position == 0.25);
    CHECK (o.settings.level == 0.4);
    CHECK (o.settings.semitones == -12);
    CHECK (o.settings.fineCents == 7.0);
    CHECK (o.settings.unisonVoices == 5);
    CHECK (o.settings.unisonDetuneCents == 33.0);
    CHECK (o.settings.stereoSpread == 0.1);
    CHECK (s.amp.attackMs == 12.0);
    CHECK (s.amp.decayMs == 900.0);
    CHECK (s.amp.sustain == 0.3);
    CHECK (s.amp.releaseMs == 1500.0);
    CHECK_FALSE (s.filter.enabled);
    CHECK (s.filter.type == dsp::FilterMode::bp12);
    CHECK (s.filter.cutoffHz == 640.0);
    CHECK (s.filter.resonance == 0.9);
    CHECK (s.env2.attackMs == 21.0);
    CHECK (s.env2.decayMs == 350.0);
    CHECK (s.env2.sustain == 0.6);
    CHECK (s.env2.releaseMs == 80.0);
    CHECK (s.env3.attackMs == 22.0);
    CHECK (s.env3.decayMs == 360.0);
    CHECK (s.env3.sustain == 0.7);
    CHECK (s.env3.releaseMs == 90.0);
    CHECK (s.lfos[2].shape == dsp::LfoShape::triangle);
    CHECK (s.lfos[2].rateHz == 3.0);
    CHECK (s.lfos[3].shape == dsp::LfoShape::randomStep);
    CHECK (s.lfos[3].rateHz == 9.0);
    CHECK (s.lfos[0].shape == dsp::LfoShape::saw);
    CHECK (s.lfos[0].rateHz == 0.5);
    CHECK (s.lfos[1].shape == dsp::LfoShape::square);
    CHECK (s.lfos[1].rateHz == 7.0);

    // The saw table is not the default basic_shapes one, and every instance shares it.
    CHECK (o.table != s.oscillators[0].table);
    CHECK (render::VoiceMapping().map (p.state().values).oscillators[1].table == o.table);
}

TEST_CASE ("every effect knob reaches the drive, delay and reverb, inside dsp's limits", "[render][effects]")
{
    patch::Patch p;
    const std::vector<patch::ParamEdit> edits { { "fx.drive", 0.3 },       { "fx.drive_mix", 0.6 },
                                                { "fx.delay_ms", 250 },    { "fx.delay_feedback", 0.5 },
                                                { "fx.delay_mix", 0.2 },   { "fx.reverb_decay_ms", 3000 },
                                                { "fx.reverb_size", 0.7 }, { "fx.reverb_damping", 0.4 },
                                                { "fx.reverb_mix", 0.1 } };
    REQUIRE (p.setParams (edits).error.empty());
    const auto e = render::VoiceMapping().mapEffects (p.state().values);
    CHECK (e.drive.amount == 0.3);
    CHECK (e.drive.mix == 0.6);
    CHECK (e.delay.timeMs == 250.0);
    CHECK (e.delay.feedback == 0.5);
    CHECK (e.delay.mix == 0.2);
    CHECK (e.reverb.decayMs == 3000.0);
    CHECK (e.reverb.size == 0.7);
    CHECK (e.reverb.damping == 0.4);
    CHECK (e.reverb.mix == 0.1);

    CHECK (schema::find ("fx.delay_ms")->maximum == dsp::maxDelayMs);
    CHECK (schema::find ("fx.delay_feedback")->maximum == dsp::maxDelayFeedback);
}

TEST_CASE ("custom plays the sine table until scripts arrive", "[render][voices]")
{
    patch::Patch sine, custom;
    const std::vector<patch::ParamEdit> toSine { { "osc1.wavetable", "sine" } };
    const std::vector<patch::ParamEdit> toCustom { { "osc1.wavetable", "custom" } };
    sine.setParams (toSine);
    custom.setParams (toCustom);
    const render::VoiceMapping mapping;
    CHECK (mapping.map (custom.state().values).oscillators[0].table
           == mapping.map (sine.state().values).oscillators[0].table);
}
