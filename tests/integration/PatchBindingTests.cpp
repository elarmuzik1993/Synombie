// The patch model in the processor (TDD "Patch model"): host parameters and the patch kept in
// step both ways, AI turns over knob moves (PAT-06), and plugin state as preset JSON (HST-03).
#include "synombie/engine/Parameters.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/patch/Diff.h"
#include "synombie/patch/Preset.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>
#include <vector>

using synombie::engine::SynthProcessor;
namespace params = synombie::engine::params;
namespace patch = synombie::patch;
using Catch::Matchers::WithinAbs;

namespace
{
juce::RangedAudioParameter& host (SynthProcessor& p, std::string_view id)
{
    auto* parameter = p.getState().getParameter (params::idFor (id).getParamID());
    REQUIRE (parameter != nullptr);
    return *parameter;
}

double hostValue (SynthProcessor& p, std::string_view id)
{
    auto& parameter = host (p, id);
    return parameter.convertFrom0to1 (parameter.getValue());
}

void moveKnob (SynthProcessor& p, std::string_view id, float value)
{
    auto& parameter = host (p, id);
    parameter.setValueNotifyingHost (parameter.convertTo0to1 (value));
}

patch::EditResult setParams (SynthProcessor& p, std::vector<patch::ParamEdit> edits)
{
    return p.getPatchBinding().edit ([&] (patch::Patch& model) { return model.setParams (edits); });
}

std::string stateOf (SynthProcessor& p)
{
    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    return saved.toString().toStdString();
}
} // namespace

TEST_CASE ("an edit on the patch sets the host parameters", "[engine][patch]")
{
    SynthProcessor p;
    const auto r = setParams (p, { { "master.volume_db", -12 }, { "filter.type", "bp12" }, { "osc2.enabled", true } });
    REQUIRE (r.ok());
    CHECK_THAT (hostValue (p, "master.volume_db"), WithinAbs (-12.0, 1e-4));
    CHECK_THAT (hostValue (p, "filter.type"), WithinAbs (3.0, 1e-9));
    CHECK_THAT (hostValue (p, "osc2.enabled"), WithinAbs (1.0, 1e-9));

    CHECK_FALSE (setParams (p, { { "master.volume_db", -3 }, { "nope", 1 } }).ok());
    CHECK_THAT (hostValue (p, "master.volume_db"), WithinAbs (-12.0, 1e-4)); // all or none
}

TEST_CASE ("a knob or automation move reaches the patch", "[engine][patch]")
{
    SynthProcessor p;
    moveKnob (p, "fx.drive", 0.4f);
    p.getPatchBinding().pullFromHost();
    CHECK_THAT (p.getPatchBinding().patch().state().value ("fx.drive"), WithinAbs (0.4, 1e-6));

    // An edit takes the host's latest values in first, so it never undoes a knob move.
    moveKnob (p, "fx.delay_mix", 0.5f);
    setParams (p, { { "master.volume_db", -6 } });
    CHECK_THAT (p.getPatchBinding().patch().state().value ("fx.delay_mix"), WithinAbs (0.5, 1e-6));
    CHECK_THAT (hostValue (p, "fx.delay_mix"), WithinAbs (0.5, 1e-6));
}

TEST_CASE ("a knob at its default is no change, whatever the host's floats make of it", "[engine][patch]")
{
    SynthProcessor p;
    const auto changes = [&]
    {
        p.getPatchBinding().pullFromHost();
        return patch::diff (patch::PatchState {}, p.getPatchBinding().patch().state()).size();
    };
    CHECK (changes() == 0);

    // Every knob moved away and set back, as a double-click does.
    for (auto* parameter : p.getParameters())
        parameter->setValueNotifyingHost (parameter->getDefaultValue() < 0.5f ? 1.0f : 0.0f);
    CHECK (changes() > 0);
    for (auto* parameter : p.getParameters())
        parameter->setValueNotifyingHost (parameter->getDefaultValue());
    CHECK (changes() == 0);

    moveKnob (p, "env1.decay_ms", 301.0f); // a small move still counts
    CHECK (changes() == 1);
}

TEST_CASE ("a knob moved during an AI turn stands when the turn is rejected", "[engine][patch]") // PAT-06
{
    SynthProcessor p;
    auto& binding = p.getPatchBinding();
    binding.edit (
        [] (patch::Patch& model)
        {
            model.begin ("darker");
            return 0;
        });
    setParams (p, { { "filter.cutoff_hz", 900 } });
    moveKnob (p, "fx.drive", 0.7f); // the user, mid-turn
    binding.edit (
        [] (patch::Patch& model)
        {
            model.reject();
            return 0;
        });

    CHECK_THAT (hostValue (p, "filter.cutoff_hz"), WithinAbs (8000.0, 0.01));
    CHECK_THAT (hostValue (p, "fx.drive"), WithinAbs (0.7, 1e-6));
}

TEST_CASE ("undo of a turn sets the host parameters back", "[engine][patch]")
{
    SynthProcessor p;
    auto& binding = p.getPatchBinding();
    binding.edit (
        [] (patch::Patch& model)
        {
            model.begin ("quieter");
            return 0;
        });
    setParams (p, { { "master.volume_db", -30 } });
    binding.edit ([] (patch::Patch& model) { return model.commit(); });
    binding.edit ([] (patch::Patch& model) { return model.undo(); });
    CHECK_THAT (hostValue (p, "master.volume_db"), WithinAbs (-6.0, 1e-4));
}

TEST_CASE ("plugin state is the patch as preset JSON", "[engine][state]") // HST-03
{
    SynthProcessor source;
    setParams (source, { { "master.volume_db", -18 }, { "filter.cutoff_hz", 900 } });
    source.getPatchBinding().edit ([] (patch::Patch& model)
                                   { return model.addModulation ("lfo1", "filter.cutoff_hz", 0.3); });
    source.getPatchBinding().edit (
        [] (patch::Patch& model)
        { return model.setLfoPoints ("lfo1", nlohmann::json::parse ("[[0, 0.1, -0.3], [0.7, 1], [1, 0.3]]")); });
    moveKnob (source, "fx.drive", 0.25f); // not yet pulled: saving takes it in

    const auto saved = stateOf (source);
    const auto json = nlohmann::json::parse (saved);
    CHECK (json["format"] == "aisynth-preset");
    CHECK (json["mods"].size() == 1);
    CHECK_THAT (json["values"]["fx.drive"].get<double>(), WithinAbs (0.25, 1e-6));

    SynthProcessor restored;
    restored.setStateInformation (saved.data(), static_cast<int> (saved.size()));
    CHECK_THAT (hostValue (restored, "master.volume_db"), WithinAbs (-18.0, 1e-4));
    CHECK_THAT (hostValue (restored, "filter.cutoff_hz"), WithinAbs (900.0, 0.01));
    CHECK (restored.getPatchBinding().patch().state().mods == source.getPatchBinding().patch().state().mods);
    REQUIRE (restored.getPatchBinding().patch().state().lfoPoints.size() == 1);
    CHECK (restored.getPatchBinding().patch().state().lfoPoints == source.getPatchBinding().patch().state().lfoPoints);
    CHECK_FALSE (restored.getPatchBinding().edit ([] (patch::Patch& model) { return model.undo(); }).has_value());

    SECTION ("a refused preset changes nothing")
    {
        const std::string bad = R"({"format": "aisynth-preset", "values": {"filter.type": "notch"}})";
        restored.setStateInformation (bad.data(), static_cast<int> (bad.size()));
        CHECK_THAT (hostValue (restored, "master.volume_db"), WithinAbs (-18.0, 1e-4));
    }
}

TEST_CASE ("state saved by an M0 build still loads", "[engine][state]")
{
    SynthProcessor old;
    moveKnob (old, "master.volume_db", -24.0f);
    juce::MemoryBlock saved;
    if (auto xml = old.getState().copyState().createXml()) // what M0's getStateInformation wrote
        juce::AudioProcessor::copyXmlToBinary (*xml, saved);
    REQUIRE (saved.getSize() > 0);

    SynthProcessor restored;
    restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK_THAT (hostValue (restored, "master.volume_db"), WithinAbs (-24.0, 1e-4));
    CHECK_THAT (restored.getPatchBinding().patch().state().value ("master.volume_db"), WithinAbs (-24.0, 1e-4));
}
