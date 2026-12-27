// Variations of a patch (SND-03): the same seed gives the same ones, each valid, different and
// within its knobs' nudges, and only what is heard moves.
#include "synombie/patch/Diff.h"
#include "synombie/patch/Patch.h"
#include "synombie/render/BuiltinWavetables.h"
#include "synombie/render/Variations.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

using namespace synombie;

namespace
{
patch::PatchState patchWith (const std::vector<patch::ParamEdit>& edits,
                             const std::vector<patch::ModRoute>& routes = {})
{
    patch::Patch p;
    if (! edits.empty())
        REQUIRE (p.setParams (edits).ok());
    for (const auto& r : routes)
        REQUIRE (p.addModulation (r.source, r.target, r.amount).ok());
    return p.state();
}

/** A sound that uses every block, so that everything may move. */
patch::PatchState richPatch (const char* sync = "off")
{
    return patchWith ({ { "lfo1.sync", sync },
                        { "lfo2.sync", sync },
                        { "lfo3.sync", sync },
                        { "lfo4.sync", sync },
                        { "lfo1.fade_ms", 200 },
                        { "lfo2.fade_ms", 200 },
                        { "lfo3.fade_ms", 200 },
                        { "lfo4.fade_ms", 200 },
                        { "osc1.unison_voices", 5 },
                        { "osc2.enabled", true },
                        { "osc2.wavetable", "pwm" },
                        { "osc2.unison_voices", 3 },
                        { "env2.sustain", 0.3 },
                        { "env3.sustain", 0.3 },
                        { "lfo1.rate_hz", 4.67 },
                        { "fx.drive", 0.2 },
                        { "fx.delay_mix", 0.2 },
                        { "fx.reverb_mix", 0.2 } },
                      { { "lfo1", "filter.cutoff_hz", 0.2 },
                        { "env2", "osc1.wt_pos", -0.3 },
                        { "lfo2", "osc2.wt_pos", 0.3 },
                        { "env3", "osc2.level", 0.2 },
                        { "lfo3", "osc1.level", 0.2 },
                        { "lfo4", "filter.resonance", 0.1 } });
}

/** Every id that moved in many variations of this patch. */
std::set<std::string> movedIn (const patch::PatchState& state)
{
    std::set<std::string> ids;
    for (std::uint32_t seed = 0; seed < 200; ++seed)
        for (const auto& v : render::makeVariations (state, { 8, seed, 1.0 }))
            for (const auto& c : patch::diff (state, v))
                ids.insert (c.id);
    return ids;
}
} // namespace

TEST_CASE ("the same seed gives the same variations, another seed others", "[render][variations]")
{
    const auto state = richPatch();
    const auto first = render::makeVariations (state, { 4, 7, 0.5 });
    CHECK (first.size() == 4);
    CHECK (first == render::makeVariations (state, { 4, 7, 0.5 }));
    CHECK (first != render::makeVariations (state, { 4, 8, 0.5 }));
}

TEST_CASE ("variations are distinct, small and within each knob's nudge", "[render][variations]")
{
    const auto strength = GENERATE (0.1, 0.5, 1.0);
    const auto state = GENERATE (patch::PatchState(), richPatch());
    const auto specs = schema::parameters();

    for (std::uint32_t seed = 0; seed < 100; ++seed)
    {
        const auto made = render::makeVariations (state, { 8, seed, strength });
        REQUIRE (made.size() == 8);
        for (std::size_t v = 0; v < made.size(); ++v)
        {
            CHECK (std::find (made.begin(), made.begin() + static_cast<std::ptrdiff_t> (v), made[v])
                   == made.begin() + static_cast<std::ptrdiff_t> (v));
            const auto changes = patch::diff (state, made[v]);
            CHECK (changes.size() >= 1);
            CHECK (changes.size() <= 5);

            for (std::size_t i = 0; i < specs.size(); ++i)
            {
                const auto& spec = specs[i];
                const auto from = state.values[i], to = made[v].values[i];
                INFO (spec.id << " " << from << " to " << to);
                CHECK (! (spec.snap (to) < to || spec.snap (to) > to)); // in range, whole where it must be
                const auto slack = spec.kind == schema::Kind::integer ? 0.5 / (spec.maximum - spec.minimum) : 0.005;
                CHECK (std::abs (spec.toNormalised (to) - spec.toNormalised (from)) <= spec.nudge * strength + slack);
            }
            REQUIRE (made[v].mods.size() == state.mods.size());
            for (std::size_t r = 0; r < state.mods.size(); ++r)
                CHECK (made[v].mods[r].amount * state.mods[r].amount > 0.0); // never turned round or off
        }
    }
}

TEST_CASE ("rates and echo times keep their beat", "[render][variations]")
{
    const auto state = richPatch();
    std::set<std::string> seen;
    for (std::uint32_t seed = 0; seed < 100; ++seed)
        for (const auto& v : render::makeVariations (state, { 8, seed, 0.5 }))
            for (const auto* id : { "lfo1.rate_hz", "fx.delay_ms" })
            {
                const auto ratio = v.value (id) / state.value (id);
                if (std::abs (ratio - 1.0) < 1.0e-9)
                    continue;
                seen.insert (id);
                INFO (id << " x" << ratio);
                const auto isSimple = [ratio] (double r) { return std::abs (ratio / r - 1.0) < 0.005; };
                CHECK ((isSimple (0.5) || isSimple (2.0 / 3.0) || isSimple (0.75) || isSimple (4.0 / 3.0)
                        || isSimple (1.5) || isSimple (2.0)));
            }
    CHECK (seen.size() == 2);
}

TEST_CASE ("only what is heard moves", "[render][variations]")
{
    // The default patch: one voice of osc1, no routes, no effects.
    CHECK (movedIn (patch::PatchState())
           == std::set<std::string> { "osc1.wt_pos", "osc1.level", "filter.cutoff_hz", "filter.resonance",
                                      "env1.attack_ms", "env1.decay_ms", "env1.sustain", "env1.release_ms" });

    // A pluck keeps its silence after the decay; a saw has no position to move; the wheel is at rest.
    const auto pluck =
        movedIn (patchWith ({ { "osc1.wavetable", "saw" }, { "env1.sustain", 0 }, { "filter.enabled", false } },
                            { { "modwheel", "fx.drive", 0.3 }, { "lfo1", "filter.cutoff_hz", 0.3 } }));
    CHECK (pluck == std::set<std::string> { "osc1.level", "env1.attack_ms", "env1.decay_ms", "env1.release_ms" });

    // An LFO without depth is not heard, nor is what moves it, unless something but the wheel lifts it.
    const auto shallow = [] (const char* source)
    {
        return movedIn (patchWith ({ { "lfo1.depth", 0 }, { "env2.sustain", 0.5 } },
                                   { { "lfo1", "voice.tune_cents", 0.2 }, { source, "lfo1.depth", 0.5 } }));
    };
    CHECK_FALSE (shallow ("modwheel").contains ("lfo1.rate_hz"));
    CHECK_FALSE (shallow ("modwheel").contains ("lfo1->voice.tune_cents"));
    CHECK (shallow ("env2").contains ("lfo1.rate_hz"));
    CHECK (shallow ("env2").contains ("env2.sustain"));
    CHECK (shallow ("env2").contains ("env2->lfo1.depth"));

    // Everything on: every knob with a nudge moves, and every route.
    // An LFO moves by its rate, or by its length once it is synced.
    auto all = movedIn (richPatch());
    CHECK_FALSE (all.contains ("lfo1.sync"));
    all.merge (movedIn (richPatch ("1/8")));
    for (const auto& spec : schema::parameters())
    {
        INFO (spec.id);
        CHECK (all.contains (std::string (spec.id)) == (spec.nudge > 0.0));
    }
    CHECK (all.contains ("lfo1->filter.cutoff_hz"));

    CHECK (render::makeVariations (patchWith ({ { "osc1.enabled", false } }), {}).empty());
}

TEST_CASE ("a variation stays in tune: how far the pitch jumps or falls is left alone", "[render][variations][pitch]")
{
    const auto moved = movedIn (patchWith ({ { "voice.pitch_st", 5 },
                                             { "voice.tune_cents", 10 },
                                             { "env2.sustain", 0.5 },
                                             { "env3.sustain", 0.5 },
                                             { "lfo1.depth", 0.5 } },
                                           { { "env3", "voice.pitch_st", 0.25 },
                                             { "lfo1", "voice.pitch_st", 0.25 },
                                             { "env2", "lfo1.depth", 0.5 },
                                             { "lfo2", "voice.tune_cents", 0.15 } }));
    for (const auto* id : { "voice.pitch_st", "voice.tune_cents", "lfo1.depth", "env3->voice.pitch_st",
                            "lfo1->voice.pitch_st", "env2->lfo1.depth", "env2.sustain", "env3.sustain" })
    {
        INFO (id);
        CHECK_FALSE (moved.contains (id));
    }
    for (const auto* id : { "env3.decay_ms", "lfo1.rate_hz", "lfo2.rate_hz", "lfo2->voice.tune_cents" }) // vibrato may
    {
        INFO (id);
        CHECK (moved.contains (id));
    }
}

TEST_CASE ("a table morphs exactly when its frames differ", "[render][wavetable]")
{
    for (const auto option : schema::find ("osc1.wavetable")->options)
    {
        INFO (option);
        const auto frames = render::builtinFrames (option);
        const auto size = static_cast<std::ptrdiff_t> (dsp::Wavetable::frameSize);
        const auto same = std::equal (frames.begin(), frames.begin() + size, frames.end() - size);
        CHECK (render::builtinMorphs (option) == ! same);
    }
}

TEST_CASE ("a variation moves a synced LFO to a length in time, and leaves its unused rate alone",
           "[render][variations]")
{
    const auto base =
        patchWith ({ { "lfo1.sync", "1/8" }, { "lfo2.sync", "1/4" } }, { { "lfo1", "filter.cutoff_hz", 0.3 } });
    const auto* spec = schema::find ("lfo1.sync");
    std::set<std::string> lengths;
    for (std::uint32_t seed = 0; seed < 40; ++seed)
        for (const auto& version : render::makeVariations (base, { 4, seed, 0.5 }))
        {
            lengths.insert (std::string (spec->options[static_cast<std::size_t> (version.value ("lfo1.sync"))]));
            CHECK (version.value ("lfo1.rate_hz") == base.value ("lfo1.rate_hz"));
            CHECK (version.value ("lfo2.sync") == base.value ("lfo2.sync")); // it moves nothing
        }
    // Half, two thirds and so on of an eighth, up to an octave away; never off.
    CHECK (lengths == std::set<std::string> { "1/4", "1/8", "1/16", "1/8d", "1/4t", "1/16d", "1/8t" });
}
