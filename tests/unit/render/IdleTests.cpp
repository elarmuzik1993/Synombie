// Which knobs do nothing (docs/plans/2026-12-26-usability-pass.md, step 3), held against the sound:
// turning an idle one must not change a sample.
#include "synombie/patch/Idle.h"
#include "synombie/patch/Patch.h"
#include "synombie/render/NoteRender.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace synombie;

namespace
{
using Edits = std::vector<patch::ParamEdit>;

struct Route
{
    const char *source, *target;
};

patch::PatchState made (const Edits& edits, const std::vector<Route>& routes = {})
{
    patch::Patch p;
    if (! edits.empty())
        REQUIRE (p.setParams (edits).ok());
    for (const auto& r : routes)
        REQUIRE (p.addModulation (r.source, r.target, 0.3).ok());
    return p.state();
}

bool idle (const patch::PatchState& state, const char* id)
{
    return patch::isIdle (state, *schema::find (id));
}
} // namespace

TEST_CASE ("an idle knob changes no sample of the sound", "[render][patch][idle]")
{
    const std::vector<patch::PatchState> patches {
        made ({}),
        made ({ { "osc1.wavetable", "saw" }, { "filter.enabled", false }, { "fx.drive", 0.4 }, { "fx.drive_mix", 0 } }),
        made ({ { "osc2.enabled", true },
                { "osc2.unison_voices", 4 },
                { "osc2.wavetable", "pwm" },
                { "lfo1.sync", "1/8" } },
              { { "lfo1", "filter.cutoff_hz" }, { "env2", "osc2.wt_pos" } }),
        made (
            { { "osc1.enabled", false }, { "osc2.enabled", true }, { "fx.delay_mix", 0.3 }, { "fx.reverb_mix", 0.3 } },
            { { "lfo2", "osc1.level" }, { "velocity", "fx.drive" } }),
        made ({ { "lfo1.depth", 0 } }, { { "lfo1", "voice.tune_cents" } }),
    };
    render::Note note;
    note.holdSeconds = 0.3;

    int idleKnobs = 0;
    for (std::size_t p = 0; p < patches.size(); ++p)
    {
        const auto before = render::renderNote (patches[p], note);
        const auto specs = schema::parameters();
        for (std::size_t i = 0; i < specs.size(); ++i)
        {
            if (! patch::isIdle (patches[p], specs[i]))
                continue;
            ++idleKnobs;
            for (const auto to : { 0.0, 0.37, 1.0 })
            {
                auto turned = patches[p];
                turned.values[i] = specs[i].fromNormalised (to);
                const auto after = render::renderNote (turned, note);
                INFO ("patch " << p << ", " << std::string (specs[i].id) << " to " << turned.values[i]);
                // A longer release or tail is rendered for longer; what is there must be the same.
                const auto same = std::min (before.left.size(), after.left.size());
                CHECK (std::equal (before.left.begin(), before.left.begin() + static_cast<std::ptrdiff_t> (same),
                                   after.left.begin()));
                CHECK (std::equal (before.right.begin(), before.right.begin() + static_cast<std::ptrdiff_t> (same),
                                   after.right.begin()));
            }
        }
    }
    CHECK (idleKnobs > 60);
}

TEST_CASE ("what wakes a knob: its switch, its voices, its mix, its route", "[render][patch][idle]")
{
    const auto init = made ({});
    for (const auto* id : { "osc2.level", "osc1.unison_detune", "osc1.stereo_spread", "env2.attack_ms", "lfo1.shape",
                            "lfo1.sync", "fx.drive_mix", "fx.delay_ms", "fx.reverb_size" })
    {
        INFO (id);
        CHECK (idle (init, id));
    }
    for (const auto* id : { "osc1.level", "osc1.unison_voices", "osc2.enabled", "filter.enabled", "filter.cutoff_hz",
                            "env1.attack_ms", "fx.drive", "fx.delay_mix", "fx.reverb_mix", "voice.bend_range_st",
                            "voice.pitch_st", "voice.tune_cents", "master.volume_db" })
    {
        INFO (id);
        CHECK_FALSE (idle (init, id));
    }

    CHECK_FALSE (idle (made ({ { "osc2.enabled", true } }), "osc2.level"));
    CHECK_FALSE (idle (made ({ { "osc1.unison_voices", 2 } }), "osc1.unison_detune"));
    CHECK (idle (made ({ { "osc1.wavetable", "saw" } }), "osc1.wt_pos"));
    CHECK_FALSE (idle (made ({ { "osc1.wavetable", "pwm" } }), "osc1.wt_pos"));
    CHECK_FALSE (idle (made ({ { "fx.reverb_mix", 0.1 } }), "fx.reverb_size"));
    CHECK_FALSE (idle (made ({ { "fx.drive", 0.1 } }), "fx.drive_mix"));
    CHECK_FALSE (idle (made ({}, { { "velocity", "fx.drive" } }), "fx.drive_mix")); // a route lifts it
    CHECK (idle (made ({ { "filter.enabled", false } }), "filter.cutoff_hz"));

    const auto routed = made ({}, { { "lfo1", "osc1.level" } });
    CHECK_FALSE (idle (routed, "lfo1.rate_hz"));
    CHECK (idle (routed, "lfo2.rate_hz"));
    CHECK (idle (made ({ { "lfo1.sync", "1/4" } }, { { "lfo1", "osc1.level" } }), "lfo1.rate_hz"));
    CHECK_FALSE (idle (made ({ { "lfo1.sync", "1/4" } }, { { "lfo1", "osc1.level" } }), "lfo1.sync"));

    // Without depth an LFO is off, until something can lift it.
    CHECK (idle (init, "lfo1.depth"));
    const auto shallow = made ({ { "lfo1.depth", 0 } }, { { "lfo1", "osc1.level" } });
    CHECK (idle (shallow, "lfo1.rate_hz"));
    CHECK_FALSE (idle (shallow, "lfo1.depth"));
    const auto byWheel = made ({ { "lfo1.depth", 0 } }, { { "lfo1", "osc1.level" }, { "modwheel", "lfo1.depth" } });
    CHECK_FALSE (idle (byWheel, "lfo1.rate_hz"));
}
