// LFOs in time with the song (RDD ENG-17): the lengths of lfo*.sync, and the rate the voices get.
#include "synombie/patch/Patch.h"
#include "synombie/render/NoteRender.h"
#include "synombie/render/Tempo.h"
#include "synombie/render/VoiceMapping.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <map>
#include <string>

using namespace synombie;
using render::SyncLength;

TEST_CASE ("every length of lfo.sync lasts what its name says, at any tempo", "[render][tempo]")
{
    // Quarter notes a cycle, in 4/4.
    const std::map<std::string, double> beats { { "8bar", 32 },      { "4bar", 16 },      { "2bar", 8 },
                                                { "1bar", 4 },       { "1/2", 2 },        { "1/4", 1 },
                                                { "1/8", 0.5 },      { "1/16", 0.25 },    { "1/32", 0.125 },
                                                { "1/2d", 3 },       { "1/4d", 1.5 },     { "1/8d", 0.75 },
                                                { "1/16d", 0.375 },  { "1/2t", 4.0 / 3 }, { "1/4t", 2.0 / 3 },
                                                { "1/8t", 1.0 / 3 }, { "1/16t", 1.0 / 6 } };
    const render::VoiceMapping mapping;
    const auto bpm = GENERATE (60.0, 120.0, 174.0);

    for (const auto* id : { "lfo1.sync", "lfo2.sync", "lfo3.sync", "lfo4.sync" })
    {
        const auto* spec = schema::find (id);
        REQUIRE (spec != nullptr);
        REQUIRE (spec->options.size() == beats.size() + 1);
        for (const auto option : spec->options)
        {
            INFO (id << " " << std::string (option) << " at " << bpm);
            patch::Patch p;
            REQUIRE (p.setParams (std::vector<patch::ParamEdit> { { id, std::string (option) } }).ok());
            const auto settings = mapping.map (p.state().values, { bpm, 4.0 });
            const auto& lfo = settings.lfos[static_cast<std::size_t> (id[3] - '1')];
            if (option == "off")
                CHECK (lfo.rateHz == Catch::Approx (1.0)); // rate_hz
            else
                CHECK (lfo.rateHz == Catch::Approx (bpm / 60.0 / beats.at (std::string (option))));
        }
    }
}

TEST_CASE ("bars follow the time signature, notes do not", "[render][tempo]")
{
    const render::Tempo waltz { 120.0, 3.0 };
    CHECK (SyncLength::from ("1bar").hertz (waltz) == Catch::Approx (2.0 / 3.0));
    CHECK (SyncLength::from ("1/4").hertz (waltz) == Catch::Approx (2.0));
}

TEST_CASE ("what is no length is off", "[render][tempo]")
{
    for (const auto* text : { "", "off", "bar", "1/", "1/x", "1/8x", "2bars", "1/0", "8", "1/8dt" })
    {
        INFO (text);
        CHECK (SyncLength::from (text).isOff());
    }
}

TEST_CASE ("a synced LFO sounds exactly as one set to that rate by hand", "[render][tempo]")
{
    const auto play = [] (std::vector<patch::ParamEdit> edits, double bpm)
    {
        patch::Patch p;
        edits.push_back ({ "osc1.wt_pos", 0.66 });
        REQUIRE (p.setParams (edits).ok());
        REQUIRE (p.addModulation ("lfo1", "filter.cutoff_hz", 0.3).ok());
        render::Note note;
        note.tempo.bpm = bpm;
        return render::renderNote (p.state(), note).left;
    };
    CHECK (play ({ { "lfo1.sync", "1/8" }, { "lfo1.rate_hz", 0.3 } }, 120.0)
           == play ({ { "lfo1.rate_hz", 4.0 } }, 90.0));
}

TEST_CASE ("start, phase and fade reach the voices, and the lowest fade is none (ENG-18)", "[render][tempo]")
{
    const render::VoiceMapping mapping;
    patch::Patch p;
    const auto before = mapping.map (p.state().values);
    for (const auto& lfo : before.lfos)
    {
        CHECK (lfo.start == dsp::LfoStart::note);
        CHECK (lfo.phase == Catch::Approx (0.0));
        CHECK (lfo.fadeSeconds == Catch::Approx (0.0));
    }
    REQUIRE (p.setParams (std::vector<patch::ParamEdit> {
                              { "lfo2.start", "free" }, { "lfo2.phase", 0.25 }, { "lfo2.fade_ms", 1500 } })
                 .ok());
    const auto after = mapping.map (p.state().values);
    CHECK (after.lfos[1].start == dsp::LfoStart::free);
    CHECK (after.lfos[1].phase == Catch::Approx (0.25));
    CHECK (after.lfos[1].fadeSeconds == Catch::Approx (1.5));
    CHECK (after.lfos[0].start == dsp::LfoStart::note);
    REQUIRE (p.setParams (std::vector<patch::ParamEdit> { { "lfo4.start", "once" } }).ok());
    CHECK (mapping.map (p.state().values).lfos[3].start == dsp::LfoStart::once);
}

TEST_CASE ("a synced LFO has a place in the song, one in Hz has none (ENG-18)", "[render][tempo]")
{
    const render::VoiceMapping mapping;
    patch::Patch p;
    REQUIRE (p.setParams (std::vector<patch::ParamEdit> { { "lfo1.sync", "1/4d" }, { "lfo2.sync", "2bar" } }).ok());
    const auto& values = p.state().values;
    CHECK (mapping.songCycles (values, 0, 3.0, {}).value_or (-9.0) == Catch::Approx (2.0));
    CHECK (mapping.songCycles (values, 1, 12.0, { 90.0, 3.0 }).value_or (-9.0) == Catch::Approx (2.0));
    CHECK (mapping.songCycles (values, 1, -4.0, {}).value_or (-9.0) == Catch::Approx (-0.5)); // a lead-in

    const patch::Patch unsynced;
    CHECK_FALSE (mapping.songCycles (unsynced.state().values, 0, 3.0, {}).has_value());
}
