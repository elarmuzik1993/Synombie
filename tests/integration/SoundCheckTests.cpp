// render_and_analyze (RDD EAR-01 to EAR-04): what the engine's own sound measures as the knobs
// move (the sweeps of reference/tests/test_ears.py), the tool an agent calls, and the live audio
// undisturbed while it runs (AUDIO-THREAD.md R97).
#include "support/OfflineRenderer.h"
#include "synombie/engine/McpTools.h"
#include "synombie/engine/SoundCheck.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/tools/SoundGuide.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <atomic>
#include <chrono>
#include <limits>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace synombie;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using json = nlohmann::json;

namespace
{
/** A saw-like sound, harmonically rich, with these edits on top. */
patch::PatchState patchWith (std::vector<patch::ParamEdit> edits, const std::vector<patch::ModRoute>& routes = {})
{
    patch::Patch p;
    edits.insert (edits.begin(), { "osc1.wt_pos", 0.66 });
    REQUIRE (p.setParams (edits).ok());
    for (const auto& r : routes)
        REQUIRE (p.addModulation (r.source, r.target, r.amount).ok());
    return p.state();
}

json check (const patch::PatchState& state, double hold = 1.0, int midiNote = 48, double bpm = 120.0)
{
    render::Note note;
    note.midiNote = midiNote;
    note.holdSeconds = hold;
    note.tempo.bpm = bpm;
    return json::parse (engine::renderAndAnalyze (state, note));
}
} // namespace

TEST_CASE ("the ears follow the cutoff, the attack, the unison and the note", "[ears][engine]")
{
    const auto brightness = [] (double cutoff)
    { return check (patchWith ({ { "filter.cutoff_hz", cutoff } }))["centroid_hz"].get<double>(); };
    CHECK (brightness (250) < brightness (1000));
    CHECK (brightness (1000) < brightness (4000));

    for (const auto attack : { 50.0, 200.0, 800.0 })
        CHECK_THAT (check (patchWith ({ { "env1.attack_ms", attack } }), 1.5)["attack_ms"].get<double>(),
                    WithinRel (attack, 0.25));

    const auto mono = check (patchWith ({}));
    CHECK (mono["stereo_width"].get<double>() < 0.01);
    CHECK_THAT (mono["pitch_hz"].get<double>(), WithinRel (130.8, 0.01));
    const auto wide = check (patchWith ({ { "osc1.unison_voices", 5 }, { "osc1.unison_detune", 25 } }));
    CHECK (wide["stereo_width"].get<double>() > 0.2);

    CHECK (check (patchWith ({ { "osc1.enabled", false } }))["silent"] == true);
}

TEST_CASE ("an LFO's rate is measured, and does not read as a slow attack (EAR-02)", "[ears][engine]")
{
    const auto rate = GENERATE (0.5, 2.0, 6.0);
    const auto m = check (
        patchWith ({ { "lfo1.rate_hz", rate }, { "filter.cutoff_hz", 1500 } }, { { "lfo1", "filter.cutoff_hz", 0.3 } }),
        4.0);
    INFO (m.dump());
    CHECK_THAT (m["movement_rate_hz"].get<double>(), WithinRel (rate, 0.1));
    CHECK (m["attack_ms"].get<double>() < 20.0);
}

TEST_CASE ("the ears hear vibrato, also under a detuned pair, and none where there is none (EAR-05)", "[ears][engine]")
{
    const auto unison = GENERATE (1.0, 2.0);
    CAPTURE (unison);
    const auto patch = [unison] (const std::vector<patch::ModRoute>& routes)
    {
        return patchWith ({ { "osc1.wavetable", "saw" },
                            { "osc1.unison_voices", unison },
                            { "osc1.unison_detune", 5 },
                            { "lfo2.rate_hz", 5.5 } },
                          routes);
    };
    const auto moving = check (patch ({ { "lfo2", "voice.tune_cents", 0.15 } }), 2.0, 60);
    INFO (moving.dump());
    CHECK_THAT (moving["pitch_movement_cents"].get<double>(), WithinAbs (30.0, 3.0));
    CHECK_THAT (moving["pitch_movement_hz"].get<double>(), WithinRel (5.5, 0.05));
    CHECK (check (patch ({}), 2.0, 60)["pitch_movement_hz"].is_null());
}

TEST_CASE ("no recipe reads as vibrato, and one with vibrato never reads wrong (EAR-05)", "[ears][engine][guide]")
{
    const auto guide = json::parse (tools::soundGuide());
    int heard = 0;
    for (const auto& recipe : guide["recipes"])
    {
        INFO (recipe["name"].get<std::string>());
        std::vector<patch::ParamEdit> edits { { "lfo2.rate_hz", 5.5 } };
        for (const auto& [id, value] : recipe["knobs"].items())
            edits.push_back ({ id, value });
        patch::Patch p;
        REQUIRE (p.setParams (edits).ok());
        for (const auto& r : recipe["routes"])
            REQUIRE (p.addModulation (r[0].get<std::string>(), r[1].get<std::string>(), r[2]).ok());
        const int note = recipe["check"]["note"];
        CHECK (check (p.state(), 2.0, note)["pitch_movement_hz"].is_null());

        REQUIRE (p.addModulation ("lfo2", "voice.tune_cents", 0.15).ok());
        const auto moving = check (p.state(), 2.0, note);
        INFO (moving.dump());
        CHECK (moving["pitch_movement_cents"] != 0.0); // null, it cannot tell, or right
        if (moving["pitch_movement_hz"].is_null())
            continue;
        CHECK_THAT (moving["pitch_movement_cents"].get<double>(), WithinAbs (30.0, 5.0));
        CHECK_THAT (moving["pitch_movement_hz"].get<double>(), WithinRel (5.5, 0.05));
        ++heard;
    }
    CHECK (heard >= 4); // the wide and the distorted ones hide it
}

TEST_CASE ("render_and_analyze measures the patch as it is, and refuses bad arguments", "[mcp][ears][engine]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());

    const auto first = tools.call ("render_and_analyze", "{}");
    INFO (first.text);
    REQUIRE_FALSE (first.isError);
    CHECK_THAT (json::parse (first.text)["pitch_hz"].get<double>(), WithinRel (130.8, 0.01)); // C3

    REQUIRE_FALSE (tools.call ("set_params", R"({"changes":[{"id":"osc1.semitones","value":12}]})").isError);
    const auto second = tools.call ("render_and_analyze", R"({"note":36,"velocity":1,"hold_s":0.6})");
    REQUIRE_FALSE (second.isError);
    CHECK_THAT (json::parse (second.text)["pitch_hz"].get<double>(), WithinRel (130.8, 0.01)); // C2, an octave up

    for (const auto* bad : { R"({"note":5})", R"({"note":"C3"})", R"({"note":60.5})", R"({"velocity":0})",
                             R"({"velocity":2})", R"({"hold_s":60})", R"({"hold_s":0})", "[]", "{broken" })
    {
        INFO (bad);
        CHECK (tools.call ("render_and_analyze", bad).isError);
    }
}

TEST_CASE ("a check of a heavy patch takes under a second (EAR-03)", "[ears][engine]")
{
#if ! defined(SYNOMBIE_SANITIZED) && defined(NDEBUG)
    const auto state = patchWith ({ { "osc1.unison_voices", 16 },
                                    { "osc2.enabled", true },
                                    { "osc2.unison_voices", 16 },
                                    { "fx.drive", 0.3 },
                                    { "fx.delay_mix", 0.3 } },
                                  { { "lfo1", "filter.cutoff_hz", 0.3 } });
    // The best of three: a busy machine is not a slow check.
    auto best = std::numeric_limits<double>::max();
    for (int i = 0; i < 3; ++i)
    {
        const auto start = std::chrono::steady_clock::now();
        check (state);
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
    }
    CHECK (best < 1.0);
#endif
}

TEST_CASE ("the live sound is the same while the ears work, with no allocation (R97, EAR-04)", "[ears][engine]")
{
    const auto play = []
    {
        engine::SynthProcessor p;
        REQUIRE (p.getPatchBinding().addModulation ("lfo1", "filter.cutoff_hz", 0.3).ok());
        test::RenderSettings settings;
        settings.blockSizes = { 128 };
        settings.midi = { { 0, juce::MidiMessage::noteOn (1, 48, 0.8f) } };
        return test::renderOffline (p, test::silence (48000 * 2), settings);
    };
    const auto alone = play();

    const auto state = patchWith ({ { "osc1.unison_voices", 7 } }, { { "lfo2", "osc1.wt_pos", 0.3 } });
    std::atomic<bool> stop { false };
    std::atomic<int> checks { 0 };
    std::thread worker (
        [&]
        {
            render::Note note;
            note.holdSeconds = 0.3;
            do
            {
                engine::renderAndAnalyze (state, note);
                ++checks;
            } while (! stop);
        });
    const auto together = play();
    stop = true;
    worker.join();

    CHECK (checks > 0);
    CHECK (together.allocationsInProcessBlock == 0);
    REQUIRE (together.output.getNumSamples() == alone.output.getNumSamples());
    auto difference = 0.0f;
    for (int channel = 0; channel < alone.output.getNumChannels(); ++channel)
        for (int i = 0; i < alone.output.getNumSamples(); ++i)
            difference = std::max (
                difference, std::abs (alone.output.getSample (channel, i) - together.output.getSample (channel, i)));
    CHECK (difference <= 0.0f);
}

namespace
{
/** Every target of the word is met. */
void meets (const json& m, const json& target)
{
    for (const auto& [field, range] : target.items())
    {
        INFO (field << " in " << m.dump());
        REQUIRE (m[field].is_number());
        if (range[0].is_number())
            CHECK (m[field].get<double>() >= range[0].get<double>());
        if (range[1].is_number())
            CHECK (m[field].get<double>() <= range[1].get<double>());
    }
}

/** A recipe's or technique's knobs and routes, onto the patch. */
void add (patch::Patch& p, const json& guide, const char* section, const std::string& name)
{
    for (const auto& entry : guide[section])
    {
        if (entry["name"] != name)
            continue;
        std::vector<patch::ParamEdit> edits;
        for (const auto& [id, value] : entry["knobs"].items())
            edits.push_back ({ id, value });
        REQUIRE (p.setParams (edits).ok());
        for (const auto& r : entry["routes"])
            REQUIRE (p.addModulation (r[0].get<std::string>(), r[1].get<std::string>(), r[2]).ok());
        return;
    }
    FAIL ("no " << name);
}
} // namespace

TEST_CASE ("the guide's vibrato and pitch drop measure as they should (SND-02, EAR-05)", "[mcp][ears][engine][guide]")
{
    const auto guide = json::parse (tools::soundGuide());

    SECTION ("a vibrato within its word's target, and from the wheel, silent until it moves")
    {
        patch::Patch p;
        add (p, guide, "recipes", "Mellow keys");
        const auto plain = render::renderNote (p.state());
        add (p, guide, "techniques", "Singer's vibrato");
        meets (check (p.state(), 3.0, 60), guide["targets"]["vibrato"]);

        REQUIRE (p.setParams (std::vector<patch::ParamEdit> { { "lfo2.depth", 0 } }).ok());
        REQUIRE (p.addModulation ("modwheel", "lfo2.depth", 1).ok());
        CHECK (render::renderNote (p.state()).left == plain.left);
    }
    SECTION ("a drop is over before the ears take the pitch, and leaves the sound its words")
    {
        const auto name = GENERATE (as<std::string> {}, "808 sub bass", "Pluck");
        INFO (name);
        patch::Patch p;
        add (p, guide, "recipes", name);
        add (p, guide, "techniques", "Pitch drop");
        for (const auto& recipe : guide["recipes"])
        {
            if (recipe["name"] != name)
                continue;
            const int note = recipe["check"]["note"];
            const auto m = check (p.state(), recipe["check"]["hold_s"], note);
            CHECK_THAT (m["pitch_hz"].get<double>(), WithinRel (440.0 * std::exp2 ((note - 69) / 12.0), 0.01));
            CHECK_FALSE (m["pitch_movement_hz"].is_number()); // not a vibrato
            for (const auto& word : recipe["is"])
                meets (m, guide["targets"][word.get<std::string>()]);
        }
    }
}

TEST_CASE ("the guide's word targets are reachable: every recipe meets the words it promises (SND-01)",
           "[mcp][ears][engine][guide]")
{
    const auto guide = json::parse (tools::soundGuide());
    const auto& targets = guide["targets"];
    REQUIRE (targets.size() >= 12);

    // Every target names a measure render_and_analyze returns, as a range [low, high] with null
    // for no bound, and its word has knob hints in the words section.
    const auto measured = check (patchWith ({}));
    std::string wordKeys;
    for (const auto& [key, hint] : guide["words"].items())
        wordKeys += key + ", ";
    for (const auto& [word, ranges] : targets.items())
    {
        INFO (word);
        CHECK_THAT (wordKeys, ContainsSubstring (word + ","));
        for (const auto& [field, range] : ranges.items())
        {
            INFO (field);
            CHECK (measured.contains (field));
            REQUIRE (range.size() == 2);
            CHECK ((range[0].is_number() || range[1].is_number()));
            if (range[0].is_number() && range[1].is_number())
                CHECK (range[0].get<double>() < range[1].get<double>());
        }
    }

    std::set<std::string> promised;
    for (const auto& recipe : guide["recipes"])
    {
        INFO (recipe["name"].get<std::string>());
        patch::Patch p;
        std::vector<patch::ParamEdit> edits;
        for (const auto& [id, value] : recipe["knobs"].items())
            edits.push_back ({ id, value });
        REQUIRE (p.setParams (edits).ok());
        for (const auto& r : recipe["routes"])
            REQUIRE (p.addModulation (r[0].get<std::string>(), r[1].get<std::string>(), r[2]).ok());

        const auto m = check (p.state(), recipe["check"]["hold_s"], recipe["check"]["note"]);
        INFO (m.dump());
        CHECK_FALSE (recipe["is"].empty());
        for (const auto& word : recipe["is"])
        {
            INFO (word.get<std::string>());
            promised.insert (word);
            REQUIRE (targets.contains (word));
            meets (m, targets[word]);
        }
    }

    // No target is left unproven: some recipe reaches each one, and a technique the vibrato's (above).
    promised.insert ("vibrato");
    for (const auto& [word, ranges] : targets.items())
    {
        INFO (word);
        CHECK (promised.contains (word));
    }
}

TEST_CASE ("the guide's recipes measure as their names promise", "[mcp][ears][engine][guide]")
{
    // The targets of docs/design/TEST-PLAN.md's golden prompts, where a recipe has one.
    constexpr auto any = std::numeric_limits<double>::max();
    struct Target
    {
        const char* recipe;
        int midiNote;
        double hold;
        const char* field;
        double low, high;
    };
    const std::vector<Target> targets {
        { "Reese bass", 36, 4.0, "centroid_hz", 0, 600 },
        { "Reese bass", 36, 4.0, "movement_rate_hz", 0.2, 1 },
        { "Reese bass", 36, 4.0, "stereo_width", 0.3, any },
        { "808 sub bass", 36, 1.0, "centroid_hz", 0, 250 },
        { "808 sub bass", 36, 1.0, "stereo_width", 0, 0.1 },
        { "Wobble bass", 36, 2.0, "movement_rate_hz", 4.2, 5.1 },
        { "Wobble bass", 36, 2.0, "brightness_movement", 0.2, any },
        { "Acid bass", 36, 1.0, "brightness_movement", 0.3, any },
        { "Warm pad", 60, 3.0, "attack_ms", 400, any },
        { "Warm pad", 60, 3.0, "centroid_hz", 400, 1200 },
        { "Warm pad", 60, 3.0, "stereo_width", 0.4, any },
        { "Supersaw lead", 72, 1.0, "centroid_hz", 2000, any },
        { "Supersaw lead", 72, 1.0, "stereo_width", 0.4, any },
        { "Pluck", 60, 1.0, "attack_ms", 0, 10 },
        { "Pluck", 60, 1.0, "centroid_hz", 800, 2500 },
        { "Mellow keys", 60, 1.0, "attack_ms", 0, 30 },
        { "Mellow keys", 60, 1.0, "centroid_hz", 500, 1500 },
        { "Brass stab", 60, 1.0, "release_ms", 0, 300 },
        { "Brass stab", 60, 1.0, "stereo_width", 0.3, any },
        { "Glass bell", 72, 1.0, "centroid_hz", 1500, any },
        { "Glass bell", 72, 1.0, "release_ms", 800, any },
    };

    const auto guide = json::parse (tools::soundGuide());
    for (const auto& target : targets)
    {
        patch::Patch p;
        bool found = false;
        for (const auto& recipe : guide["recipes"])
        {
            if (recipe["name"] != target.recipe)
                continue;
            found = true;
            std::vector<patch::ParamEdit> edits;
            for (const auto& [id, value] : recipe["knobs"].items())
                edits.push_back ({ id, value });
            REQUIRE (p.setParams (edits).ok());
            for (const auto& r : recipe["routes"])
                REQUIRE (p.addModulation (r[0].get<std::string>(), r[1].get<std::string>(), r[2]).ok());
        }
        REQUIRE (found);

        const auto m = check (p.state(), target.hold, target.midiNote, 140.0); // the wobble prompt's tempo
        INFO (target.recipe << " " << target.field << ": " << m.dump());
        REQUIRE (m[target.field].is_number());
        CHECK (m[target.field].get<double>() >= target.low);
        CHECK (m[target.field].get<double>() <= target.high);
    }
}

TEST_CASE ("render_and_analyze reminds of a name until there is one (SND-06)", "[mcp][ears][engine][name]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());
    auto heard = nlohmann::json::parse (tools.call ("render_and_analyze", "{}").text);
    CHECK (heard["name"].is_null());
    CHECK (heard.contains ("reminder"));
    REQUIRE_FALSE (tools.call ("name_sound", R"({"name":"Plain Saw"})").isError);
    heard = nlohmann::json::parse (tools.call ("render_and_analyze", "{}").text);
    CHECK (heard["name"] == "Plain Saw");
    CHECK_FALSE (heard.contains ("reminder"));
}
