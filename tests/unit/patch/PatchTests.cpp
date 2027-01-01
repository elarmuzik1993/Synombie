// Patch against the prototype's cases (reference/tests/test_patch_tools.py) and PAT-02 to PAT-06.
#include "synombie/patch/Patch.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>
#include <vector>

using namespace synombie::patch;
using Json = nlohmann::json;

namespace
{
EditResult set (Patch& p, std::vector<ParamEdit> edits)
{
    return p.setParams (edits);
}
} // namespace

TEST_CASE ("a new patch holds the schema defaults", "[patch]")
{
    const Patch p;
    CHECK (p.state().value ("filter.cutoff_hz") == 8000.0);
    CHECK (p.state().values.size() == synombie::schema::parameters().size());
    CHECK (p.state().meta == Json ({ { "name", "Init" }, { "tags", Json::array() } }));
    CHECK (p.state().mods.empty());
}

TEST_CASE ("a batch is atomic", "[patch]") // test_batch_is_atomic, PAT-02
{
    Patch p;
    const auto r = set (p, { { "filter.cutoff_hz", 500 }, { "nope", 1 }, { "filter.type", "lp-24" } });
    CHECK_FALSE (r.ok());
    CHECK (r.error.starts_with ("No changes applied. Unknown parameter 'nope'."));
    CHECK (r.error.find ("Did you mean 'lp24'?") != std::string::npos); // every reason, not the first
    CHECK (p.state().value ("filter.cutoff_hz") == 8000.0);
    CHECK (r.changes.empty());

    CHECK (p.setParams ({}).error == "changes must be a non-empty list of {id, value}");
}

TEST_CASE ("setParams reports what changed and warns on clamps", "[patch]")
{
    Patch p;
    const auto r = set (p, { { "filter.cutoff_hz", 50000 }, { "osc1.level", 0.7 }, { "filter.type", "bp12" } });
    REQUIRE (r.ok());
    CHECK (r.warnings.size() == 1);
    // osc1.level was already 0.7: not a change.
    CHECK (r.changes
           == std::vector<Change> { { Change::Kind::param, "filter.cutoff_hz", 8000.0, 20000.0 },
                                    { Change::Kind::param, "filter.type", "lp24", "bp12" } });

    // A repeated id keeps its last value.
    CHECK (set (p, { { "fx.drive", 0.2 }, { "fx.drive", 0.4 } }).changes.size() == 1);
    CHECK (p.state().value ("fx.drive") == 0.4);
}

TEST_CASE ("transaction: diff, reject, undo and redo", "[patch]") // test_transaction_diff_reject_undo_redo
{
    Patch p;
    p.begin ("darker");
    set (p, { { "filter.cutoff_hz", 900 } });
    p.addModulation ("lfo1", "filter.cutoff_hz", 0.3);
    p.reject();
    CHECK (p.state() == PatchState()); // PAT-05: exactly as before
    CHECK_FALSE (p.inTransaction());

    p.begin ("darker");
    set (p, { { "filter.cutoff_hz", 900 } });
    p.addModulation ("lfo1", "filter.cutoff_hz", 0.3);
    const auto d = p.commit();
    std::set<std::string> ids;
    for (const auto& c : d)
        ids.insert (c.id);
    CHECK (ids == std::set<std::string> { "filter.cutoff_hz", "lfo1->filter.cutoff_hz" });

    CHECK (p.undo() == "darker");
    CHECK (p.state() == PatchState());
    CHECK (p.redo() == "darker");
    CHECK (p.state().value ("filter.cutoff_hz") == 900.0);
    CHECK (p.state().mods.size() == 1);
    CHECK_FALSE (p.redo().has_value());
}

TEST_CASE ("one turn of five changes is one undo step", "[patch]") // PAT-03
{
    Patch p;
    p.begin ("turn");
    for (const auto* id : { "filter.cutoff_hz", "filter.resonance", "fx.drive", "fx.delay_mix", "osc1.wt_pos" })
        set (p, { { id, synombie::schema::find (id)->maximum } });
    CHECK (p.commit().size() == 5);
    CHECK (p.undo() == "turn");
    CHECK (p.state() == PatchState());
    CHECK_FALSE (p.undo().has_value());
}

TEST_CASE ("a turn that changes nothing leaves no undo step", "[patch]")
{
    Patch p;
    p.begin ("no-op");
    set (p, { { "filter.cutoff_hz", 8000 } });
    CHECK (p.commit().empty());
    CHECK_FALSE (p.undo().has_value());
    CHECK (p.commit().empty()); // none open
}

TEST_CASE ("a knob moved during a turn stands on accept", "[patch]") // PAT-06
{
    Patch p;
    p.begin ("brighter");
    set (p, { { "filter.cutoff_hz", 12000 } }); // the AI
    set (p, { { "fx.drive", 0.5 } });           // the user, mid-turn
    p.commit();
    CHECK (p.state().value ("fx.drive") == 0.5);
    CHECK (p.state().value ("filter.cutoff_hz") == 12000.0);
}

TEST_CASE ("a followed value stands on reject and stays out of the diff", "[patch]") // PAT-06, TDD
{
    const auto drive = *indexOf ("fx.drive");
    Patch p;
    p.begin ("brighter");
    set (p, { { "filter.cutoff_hz", 12000 } }); // the AI
    CHECK (p.follow (drive, 0.5));              // the user's knob, mid-turn
    CHECK_FALSE (p.follow (drive, 0.5));        // no change the second time

    Patch accepted = p;
    const auto d = accepted.commit();
    REQUIRE (d.size() == 1);
    CHECK (d[0].id == "filter.cutoff_hz");

    p.reject();
    CHECK (p.state().value ("fx.drive") == 0.5);
    CHECK (p.state().value ("filter.cutoff_hz") == 8000.0);
}

TEST_CASE ("pending shows an open transaction's changes and leaves it open", "[patch]") // PAT-04
{
    Patch p;
    CHECK (p.pending().empty());
    p.begin ("darker");
    CHECK (p.pending().empty());
    set (p, { { "filter.cutoff_hz", 900 } });
    p.follow (*indexOf ("fx.drive"), 0.5); // the user's own knob is not the turn's

    const auto changes = p.pending();
    REQUIRE (changes.size() == 1);
    CHECK (changes[0].id == "filter.cutoff_hz");
    CHECK (p.inTransaction());
    CHECK (p.commit() == changes);
    CHECK (p.pending().empty());
}

TEST_CASE ("a knob moved after a turn stands when the turn is undone and redone", "[patch]") // PAT-06
{
    Patch p;
    p.begin ("darker");
    set (p, { { "filter.cutoff_hz", 900 }, { "filter.resonance", 0.4 } });
    p.commit();
    p.follow (*indexOf ("fx.drive"), 0.5);
    p.follow (*indexOf ("filter.cutoff_hz"), 2000);

    p.undo();
    CHECK (p.state().value ("filter.resonance") == PatchState().value ("filter.resonance"));
    CHECK (p.state().value ("filter.cutoff_hz") == 2000.0); // the turn's knob, but the user's value
    CHECK (p.state().value ("fx.drive") == 0.5);

    p.follow (*indexOf ("fx.drive"), 0.7);
    p.redo();
    CHECK (p.state().value ("filter.resonance") == 0.4);
    CHECK (p.state().value ("fx.drive") == 0.7);
}

TEST_CASE ("a reset clears the history and never uses a step's number again", "[patch]")
{
    Patch p;
    p.begin ("one");
    set (p, { { "fx.drive", 0.5 } });
    p.commit();
    const auto old = p.newestStep();
    p.begin ("open");

    p.reset (PatchState());
    CHECK (p.state() == PatchState());
    CHECK_FALSE (p.inTransaction());
    CHECK_FALSE (p.newestStep().has_value());
    p.begin ("two");
    set (p, { { "fx.drive", 0.5 } });
    p.commit();
    CHECK (p.newestStep() != old);
}

TEST_CASE ("follow snaps, records no undo step, ignores a bad index", "[patch]")
{
    Patch p;
    CHECK (p.follow (*indexOf ("osc1.unison_voices"), 6.5));
    CHECK (p.state().value ("osc1.unison_voices") == 6.0);
    CHECK (p.follow (*indexOf ("filter.cutoff_hz"), 1e9));
    CHECK (p.state().value ("filter.cutoff_hz") == 20000.0);
    CHECK_FALSE (p.undo().has_value());
    CHECK_FALSE (p.follow (100000, 1.0));
}

TEST_CASE ("a new edit clears redo", "[patch]")
{
    Patch p;
    p.begin ("a");
    set (p, { { "fx.drive", 0.5 } });
    p.commit();
    p.undo();
    p.begin ("b");
    set (p, { { "fx.drive", 0.1 } });
    p.commit();
    CHECK_FALSE (p.redo().has_value());
}

TEST_CASE ("mod routes are validated", "[patch]") // test_mod_validation
{
    Patch p;
    const auto refused = p.addModulation ("lfo1", "filter.type", 0.5);
    CHECK (refused.error.starts_with ("'filter.type' is not modulatable. Modulatable: ['osc1.wt_pos', "));
    CHECK (p.addModulation ("lfo9", "fx.drive", 0.5).error
           == "Unknown mod source 'lfo9'. Sources: ['env2', 'env3', 'lfo1', 'lfo2', 'lfo3', 'lfo4', 'velocity', "
              "'modwheel']");
    CHECK (p.addModulation ("lfo1", "fx.drive", "lots").error == "amount must be a number in -1..1");
    for (const auto* target : { "lfo1.depth", "lfo2.depth" }) // ENG-23
        CHECK (p.addModulation ("lfo1", target, 0.5).error
               == "An LFO cannot move an LFO's depth. Sources that can: ['env2', 'env3', 'velocity', 'modwheel']");
    CHECK (p.state().mods.empty());

    const auto r = p.addModulation ("lfo1", "osc1.wt_pos", 3);
    CHECK (r.warnings == std::vector<std::string> { "amount 3 clamped to -1..1" });
    CHECK (p.state().mods.at (0).amount == 1.0);
    CHECK (r.changes == std::vector<Change> { { Change::Kind::mod, "lfo1->osc1.wt_pos", nullptr, 1.0 } });

    const auto update = p.addModulation ("lfo1", "osc1.wt_pos", "0.2"); // update, not duplicate
    CHECK (p.state().mods.size() == 1);
    CHECK (update.changes == std::vector<Change> { { Change::Kind::mod, "lfo1->osc1.wt_pos", 1.0, 0.2 } });

    CHECK (p.removeModulation ("lfo1", "osc1.wt_pos").ok());
    CHECK (p.state().mods.empty());
    CHECK (p.removeModulation ("lfo1", "osc1.wt_pos").error == "No route lfo1 -> osc1.wt_pos");
}

TEST_CASE ("the mod matrix holds at most 32 routes", "[patch]")
{
    Patch p;
    const auto sources = synombie::schema::modSources();
    std::vector<std::string_view> targets;
    for (const auto& spec : synombie::schema::parameters())
        if (spec.modulatable)
            targets.push_back (spec.id);

    int added = 0;
    for (const auto source : sources)
        for (const auto target : targets)
            if (added < synombie::schema::maxModRoutes && p.addModulation (source, target, 0.1).ok())
                ++added;
    REQUIRE (added == synombie::schema::maxModRoutes);

    CHECK (p.addModulation ("modwheel", targets.back(), 0.1).error == "Mod matrix full (32 routes). Remove one first.");
}

TEST_CASE ("a wavetable script switches the oscillator to custom", "[patch]")
{
    Patch p;
    const auto r = p.setWavetableScript ("osc1", "sin(tau*x)");
    REQUIRE (r.ok());
    CHECK (p.state().wavetableScripts.at ("osc1") == "sin(tau*x)");
    CHECK (r.changes
           == std::vector<Change> { { Change::Kind::param, "osc1.wavetable", "basic_shapes", "custom" },
                                    { Change::Kind::wavetable, "osc1", nullptr, "sin(tau*x)" } });
    CHECK (p.setWavetableScript ("osc3", "x").error == "osc must be osc1 or osc2");
}

TEST_CASE ("undo steps are numbered, and the oldest go after a hundred", "[patch]")
{
    Patch p;
    CHECK_FALSE (p.newestStep().has_value());
    const auto turn = [&p] (double value)
    {
        p.begin ("turn");
        REQUIRE (p.setParams (std::vector<ParamEdit> { { "fx.drive", value } }).ok());
        p.commit();
        return p.newestStep();
    };

    const auto first = turn (0.001), second = turn (0.002);
    REQUIRE (first.has_value());
    CHECK (second != first);
    p.undo();
    CHECK (p.newestStep() == first);
    CHECK (turn (0.003) != second); // a number is never used again

    for (int i = 0; i < 150; ++i)
        turn (0.1 + i * 0.001);
    std::size_t steps = 0;
    while (p.undo())
        ++steps;
    CHECK (steps == Patch::maxUndoSteps);
}

TEST_CASE ("a sound is named without an undo step, and remembers what it grew from (SND-06)", "[patch][name]")
{
    Patch p;
    CHECK (nameOf (p.state()).empty());
    CHECK (originOf (p.state()).empty());

    SECTION ("a new sound")
    {
        p.setName ("Midnight Reese");
        CHECK (nameOf (p.state()) == "Midnight Reese");
        CHECK (originOf (p.state()).empty());
        CHECK_FALSE (p.newestStep().has_value());
    }
    SECTION ("a loaded preset, named twice")
    {
        auto preset = PatchState();
        preset.meta = { { "name", "Warm Pad" }, { "tags", Json::array() } };
        p.replace (preset);
        CHECK (originOf (p.state()) == "Warm Pad");
        p.setName ("Glass Pad");
        p.setName ("Ice Pad");
        CHECK (nameOf (p.state()) == "Ice Pad");
        CHECK (originOf (p.state()) == "Warm Pad");
    }
    SECTION ("reject and undo bring the earlier name back")
    {
        p.begin ("one");
        p.setName ("Rejected");
        p.reject();
        CHECK (nameOf (p.state()).empty());

        p.begin ("two");
        const std::vector<ParamEdit> edits { { "fx.drive", 0.3 } };
        REQUIRE (p.setParams (edits).ok());
        p.setName ("Kept");
        p.commit();
        CHECK (nameOf (p.state()) == "Kept");
        p.undo();
        CHECK (nameOf (p.state()).empty());
    }
    SECTION ("a meta that is no object, or a name that is no string, is no name")
    {
        auto odd = PatchState();
        odd.meta = Json::array();
        CHECK (nameOf (odd).empty());
        odd.meta = { { "name", 7 } };
        CHECK (nameOf (odd).empty());
        p.replace (odd);
        p.setName ("Fine");
        CHECK (nameOf (p.state()) == "Fine");
    }
}
