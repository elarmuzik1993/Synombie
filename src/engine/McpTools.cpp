#include "synombie/engine/McpTools.h"

#include "synombie/engine/SoundCheck.h"
#include "synombie/engine/SoundGuide.h"
#include "synombie/patch/Diff.h"
#include "synombie/render/Variations.h"
#include "synombie/schema/Schema.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace synombie::engine
{

namespace
{
using json = nlohmann::json;

constexpr const char* closing = "SYNOMBIE is closing; nothing was changed.";

/** One edit of the patch model as one undo step, or none when it is refused. Message thread. */
template<typename Change>
patch::EditResult asOneStep (PatchBinding& binding, std::string label, Change&& change)
{
    return binding.edit (
        [&] (patch::Patch& p)
        {
            p.begin (std::move (label));
            auto result = change (p);
            if (result.ok())
                p.commit();
            else
                p.reject();
            return result;
        });
}

/** One set_params call on the patch model, as the prototype's tool answers it. Message thread. */
net::McpToolResult setParams (PatchBinding& binding, const std::vector<patch::ParamEdit>& edits)
{
    const auto result = asOneStep (binding, "set_params", [&] (patch::Patch& p) { return p.setParams (edits); });
    if (! result.ok())
        return { true, result.error };

    auto applied = json::array();
    for (const auto& c : result.changes)
        applied.push_back ({ { "id", c.id }, { "from", c.from }, { "to", c.to } });

    const auto summary = patch::describeDiff (result.changes);
    return { false,
             json { { "applied", std::move (applied) },
                    { "summary", summary.empty() ? "no change" : summary },
                    { "warnings", result.warnings } }
                 .dump() };
}

/** The patch as the prototype's get_patch shows it: what differs from the defaults. Message thread. */
net::McpToolResult getPatch (PatchBinding& binding)
{
    binding.pullFromHost(); // a knob moved a moment ago counts
    const auto& state = binding.patch().state();
    const patch::PatchState defaults;

    auto values = json::object();
    for (const auto& change : patch::diff (defaults, state))
        if (change.kind == patch::Change::Kind::param)
            values[change.id] = change.to;
    auto routes = json::array();
    for (const auto& route : state.mods)
        routes.push_back ({ { "source", route.source }, { "target", route.target }, { "amount", route.amount } });

    return { false,
             json { { "name", state.meta.value ("name", "") },
                    { "non_default_values", std::move (values) },
                    { "modulation", std::move (routes) },
                    { "wavetable_scripts", state.wavetableScripts },
                    { "note", "Parameters not listed are at their defaults (see the schema in the instructions)." } }
                 .dump() };
}

net::McpToolResult addModulation (PatchBinding& binding, const std::string& source, const std::string& target,
                                  const json& amount)
{
    const auto result = asOneStep (binding, "add_modulation",
                                   [&] (patch::Patch& p) { return p.addModulation (source, target, amount); });
    if (! result.ok())
        return { true, result.error };

    json route { { "source", source }, { "target", target } };
    if (! result.changes.empty() && result.changes[0].from.is_null())
    {
        route["amount"] = result.changes[0].to;
        return { false, json { { "added", std::move (route) }, { "warnings", result.warnings } }.dump() };
    }

    // The route was there: its old amount and its new one, equal when nothing changed.
    for (const auto& r : binding.patch().state().mods)
        if (r.source == source && r.target == target)
        {
            route["from"] = result.changes.empty() ? json (r.amount) : result.changes[0].from;
            route["to"] = r.amount;
        }
    return { false, json { { "updated", std::move (route) }, { "warnings", result.warnings } }.dump() };
}

net::McpToolResult removeModulation (PatchBinding& binding, const std::string& source, const std::string& target)
{
    const auto result =
        asOneStep (binding, "remove_modulation", [&] (patch::Patch& p) { return p.removeModulation (source, target); });
    if (! result.ok())
        return { true, result.error };
    return { false, json { { "removed", { { "source", source }, { "target", target } } } }.dump() };
}

/** The input schema of a route tool, its sources and targets listed from the parameter table. */
std::string routeSchema (bool withAmount)
{
    auto sources = json::array(), targets = json::array(), required = json::array ({ "source", "target" });
    for (const auto source : schema::modSources())
        sources.push_back (std::string (source));
    for (const auto& spec : schema::parameters())
        if (spec.modulatable)
            targets.push_back (std::string (spec.id));

    json properties { { "source", { { "type", "string" }, { "enum", std::move (sources) } } },
                      { "target", { { "type", "string" }, { "enum", std::move (targets) } } } };
    if (withAmount)
    {
        properties["amount"] = { { "type", "number" },
                                 { "description", "-1..1, fraction of the target's knob travel" } };
        required.push_back ("amount");
    }
    return json {
        { "type", "object" }, { "properties", std::move (properties) }, { "required", std::move (required) }
    }.dump();
}

/** A number among the arguments, `fallback` when it is left out, NaN when it is no number. */
double numberIn (const json& args, const char* key, double fallback)
{
    const auto it = args.find (key);
    return it == args.end() ? fallback : it->is_number() ? it->get<double>() : std::nan ("");
}

bool isWholeWithin (double value, double low, double high)
{
    return value >= low && value <= high && ! (std::floor (value) < value); // false for a NaN
}

constexpr const char* badNote = "note must be a whole number 12..108, velocity above 0 and up to 1, hold_s 0.1..4.";

/** The note render_and_analyze and make_variations play; nothing when an argument is wrong. */
std::optional<render::Note> testNote (const json& args)
{
    if (! args.is_object())
        return {};
    render::Note note;
    const auto midiNote = numberIn (args, "note", note.midiNote), velocity = numberIn (args, "velocity", 0.8),
               hold = numberIn (args, "hold_s", note.holdSeconds);
    // Written so that a NaN fails each one.
    if (! isWholeWithin (midiNote, 12.0, 108.0) || ! (velocity > 0.0 && velocity <= 1.0)
        || ! (hold >= 0.1 && hold <= 4.0))
        return {};
    note.midiNote = static_cast<int> (midiNote);
    note.velocity = static_cast<float> (velocity);
    note.holdSeconds = hold;
    return note;
}

constexpr const char* renderSchema = R"json({
  "type": "object",
  "properties": {
    "note": { "type": "integer", "minimum": 12, "maximum": 108, "description": "MIDI note, default 48 (C3)" },
    "velocity": { "type": "number", "description": "Above 0, up to 1; default 0.8" },
    "hold_s": { "type": "number", "minimum": 0.1, "maximum": 4, "description": "Seconds held, default 1" }
  }
})json";

constexpr const char* makeVariationsSchema = R"json({
  "type": "object",
  "properties": {
    "count": { "type": "integer", "minimum": 2, "maximum": 8, "description": "How many, default 4" },
    "strength": { "type": "number", "description": "Above 0, up to 1: how far from the current sound; default 0.5" },
    "seed": { "type": "integer", "minimum": 0, "maximum": 2147483647,
              "description": "The same seed on the same patch gives the same variations; left out, a new one each call" },
    "note": { "type": "integer", "minimum": 12, "maximum": 108, "description": "MIDI note measured, default 48 (C3)" },
    "velocity": { "type": "number", "description": "Above 0, up to 1; default 0.8" },
    "hold_s": { "type": "number", "minimum": 0.1, "maximum": 4, "description": "Seconds held, default 1" }
  }
})json";

constexpr const char* applyVariationSchema = R"json({
  "type": "object",
  "properties": {
    "seed": { "type": "integer", "description": "The seed make_variations returned" },
    "variation": { "type": "integer", "minimum": 0, "maximum": 8,
                   "description": "1 is the first; 0 puts back the sound they were made from" }
  },
  "required": [ "seed", "variation" ]
})json";

/** Turns the patch into one of the variations, or back into what they were made from, as one undo
    step (SND-03). It sets everything any of them moved, so a second choice replaces the first;
    what the user has changed besides is kept, and reported. Message thread. */
net::McpToolResult applyVariation (PatchBinding& binding, const patch::PatchState& base,
                                   const std::vector<patch::PatchState>& variations, std::size_t choice)
{
    const auto& wanted = choice == 0 ? base : variations[choice - 1];
    std::set<std::string> moved;
    for (const auto& v : variations)
        for (const auto& c : patch::diff (base, v))
            moved.insert (c.id);

    std::string error;
    std::vector<patch::Change> elsewhere;
    const auto changes = binding.edit (
        [&] (patch::Patch& p)
        {
            for (auto& c : patch::diff (base, p.state()))
                if (! moved.contains (c.id))
                    elsewhere.push_back (std::move (c));

            p.begin (choice == 0 ? "Back from variations" : "Variation " + std::to_string (choice));
            const auto keep = [&error] (const patch::EditResult& result)
            {
                if (error.empty())
                    error = result.error;
            };
            const auto specs = schema::parameters();
            std::vector<patch::ParamEdit> edits;
            for (std::size_t i = 0; i < specs.size(); ++i)
                if (moved.contains (std::string (specs[i].id)))
                    edits.push_back ({ std::string (specs[i].id), patch::toJsonValue (specs[i], wanted.values[i]) });
            if (! edits.empty())
                keep (p.setParams (edits));
            for (const auto& r : wanted.mods)
                if (moved.contains (r.source + "->" + r.target))
                    keep (p.addModulation (r.source, r.target, r.amount));

            if (error.empty())
                return p.commit();
            p.reject();
            return std::vector<patch::Change> {};
        });
    if (! error.empty())
        return { true, "Nothing was changed. " + error };

    auto warnings = json::array();
    if (! elsewhere.empty())
        warnings.push_back ("The patch was changed after the variations were made, so this will not measure as "
                            "reported. Kept: "
                            + patch::describeDiff (elsewhere));
    const auto summary = patch::describeDiff (changes);
    return { false,
             json { { "variation", choice },
                    { "summary", summary.empty() ? "no change" : summary },
                    { "warnings", std::move (warnings) } }
                 .dump() };
}

constexpr const char* savePresetSchema = R"json({
  "type": "object",
  "properties": {
    "name": { "type": "string", "description": "1 to 64 characters, not used by another preset" },
    "tags": { "type": "array", "items": { "type": "string" }, "maxItems": 8,
              "description": "Words to find it by: bass, dark, moving" }
  },
  "required": [ "name" ]
})json";

constexpr const char* loadPresetSchema = R"json({
  "type": "object",
  "properties": { "name": { "type": "string", "description": "As list_presets shows it" } },
  "required": [ "name" ]
})json";

/** The name among the arguments, trimmed; empty when it is missing, too long or has control characters. */
std::string presetNameIn (const json& args)
{
    const auto it = args.is_object() ? args.find ("name") : args.end();
    if (! args.is_object() || it == args.end() || ! it->is_string())
        return {};
    const auto name = juce::String::fromUTF8 (it->get<std::string>().c_str()).trim();
    for (auto c = name.getCharPointer(); ! c.isEmpty(); ++c)
        if (*c < 0x20 || *c == 0x7f)
            return {};
    return name.length() <= 64 ? name.toStdString() : std::string();
}

constexpr const char* setParamsSchema = R"({
  "type": "object",
  "properties": {
    "changes": {
      "type": "array",
      "items": {
        "type": "object",
        "properties": {
          "id": { "type": "string" },
          "value": {
            "anyOf": [ { "type": "number" }, { "type": "string" }, { "type": "boolean" } ],
            "description": "Number in the parameter's unit, enum option, or true/false"
          }
        },
        "required": [ "id", "value" ]
      }
    }
  },
  "required": [ "changes" ]
})";
} // namespace

McpTools::McpTools (PatchBinding& patchBinding, storage::PresetLibrary presets)
    : binding (patchBinding),
      library (std::move (presets))
{
}

McpTools::~McpTools()
{
    shutdown();
}

void McpTools::shutdown()
{
    alive->store (false);
}

void McpTools::resume()
{
    alive = std::make_shared<std::atomic<bool>> (true);
}

std::string McpTools::instructions() const
{
    return "SYNOMBIE is a wavetable synth. Asked for a sound (a Reese bass, a warm pad, something "
           "darker), call get_sound_guide first: it has recipes to start from and techniques to surprise with. Read "
           "the patch with "
           "get_patch, change its knobs with set_params, using the exact ids below (id kind range default unit), and "
           "make it move with "
           "add_modulation and remove_modulation. env2, lfo1 and lfo2 are heard only through a "
           "modulation route: for a slow filter wobble, set lfo1.rate_hz and add lfo1 to "
           "filter.cutoff_hz. Check your work with render_and_analyze; explore with make_variations. The custom "
           "wavetable is not built yet and plays "
           "a sine.\n\n"
        + schema::compactSchema();
}

std::vector<net::McpTool> McpTools::list() const
{
    return {
        { "get_patch", "Read the current patch: non-default parameter values, modulation routes and wavetable scripts.",
          R"({"type":"object","properties":{}})" },
        { "set_params",
          "Set one or more parameters atomically. Use exact ids from the schema. Out-of-range numbers "
          "are clamped and reported.",
          setParamsSchema },
        { "add_modulation",
          "Route a modulation source to a modulatable parameter (or update the amount of an existing route).",
          routeSchema (true) },
        { "remove_modulation", "Remove a modulation route.", routeSchema (false) },
        { "get_sound_guide",
          "How to make a described sound: recipes for basses, pads, leads, plucks, keys, brass and bells, and "
          "what words like warm, fat or squelchy mean on the knobs, and creative techniques for one move beyond "
          "what was asked. Read it before building or changing a sound.",
          R"({"type":"object","properties":{}})" },
        { "render_and_analyze",
          "Play a test note offline and measure it: brightness (spectral centroid), attack, release, stereo "
          "width, movement rate and depth, pitch, noisiness, clipping. Call it after edits to check that the "
          "result matches the request. The user hears nothing.",
          renderSchema },
        { "make_variations",
          "Make 2 to 8 versions of the current patch, a few knobs of each nudged within musical ranges, and "
          "measure each as render_and_analyze does. Use it to explore, or to offer the user a choice. The patch "
          "does not change until apply_variation. Takes up to a few seconds.",
          makeVariationsSchema },
        { "apply_variation",
          "Turn the patch into one of the versions make_variations returned last, as one undo step. Call it again "
          "to hear another; variation 0 goes back to the sound they were made from.",
          applyVariationSchema },
        { "save_preset",
          "Save the current patch in the user's library, with a name, up to 8 tags and its measurements. Only when "
          "the user asks for it. A name that is taken is refused: a preset is never replaced.",
          savePresetSchema },
        { "list_presets", "Name and tags of every preset in the user's library.",
          R"({"type":"object","properties":{}})" },
        { "load_preset",
          "Load a saved preset by name, in place of the whole current patch, as one undo step. Returns the patch "
          "as get_patch does.",
          loadPresetSchema },
        { "undo",
          "Take back your own last edit, and call it again for the one before. It never undoes what the user did: "
          "it is refused when the patch was changed after your edit.",
          R"({"type":"object","properties":{}})" }
    };
}

net::McpToolResult McpTools::editOnMessageThread (const Job& job)
{
    return onMessageThread (
        [this, job] (PatchBinding& b)
        {
            const auto before = b.patch().newestStep();
            auto result = job (b);
            if (const auto made = b.patch().newestStep(); made && made != before)
            {
                if (agentSteps.size() >= patch::Patch::maxUndoSteps)
                    agentSteps.erase (agentSteps.begin());
                agentSteps.push_back ({ *made, b.patch().state() });
            }
            return result;
        });
}

net::McpToolResult McpTools::undo()
{
    return onMessageThread (
        [this] (PatchBinding& b) -> net::McpToolResult
        {
            b.pullFromHost(); // a knob moved a moment ago counts
            const auto now = b.patch().state();
            if (agentSteps.empty())
                return { true, "You have no edit to undo." };
            const auto& last = agentSteps.back();
            if (b.patch().newestStep() != last.number || now != last.after)
            {
                const auto since = patch::describeDiff (patch::diff (last.after, now));
                return { true,
                         "Not undone: the patch was changed after your last edit"
                             + (since.empty() ? std::string() : " (" + since + ")")
                             + ". Read it with get_patch and set what you want back with set_params." };
            }

            b.edit ([] (patch::Patch& p) { return p.undo(); });
            agentSteps.pop_back();
            return { false, json { { "undone", patch::describeDiff (patch::diff (now, b.patch().state())) } }.dump() };
        });
}

net::McpToolResult McpTools::copyPatch (const std::shared_ptr<patch::PatchState>& into)
{
    // Shared, because the job may still be waiting when a shutdown ends the call.
    return onMessageThread (
        [into] (PatchBinding& b)
        {
            b.pullFromHost(); // a knob moved a moment ago counts
            *into = b.patch().state();
            return net::McpToolResult {};
        });
}

net::McpToolResult McpTools::makeVariations (const std::string& arguments)
{
    const auto args = json::parse (arguments, nullptr, false);
    const auto note = testNote (args);
    if (! note)
        return { true, badNote };
    const auto count = numberIn (args, "count", 4), strength = numberIn (args, "strength", 0.5),
               seed = numberIn (args, "seed", std::random_device {}() % 1000000u); // short enough to read
    if (! isWholeWithin (count, 2, 8) || ! (strength > 0.0 && strength <= 1.0) || ! isWholeWithin (seed, 0, 2147483647))
        return { true, "count must be a whole number 2..8, strength above 0 and up to 1, seed a whole number from 0." };

    const auto base = std::make_shared<patch::PatchState>();
    if (const auto copied = copyPatch (base); copied.isError)
        return copied;

    // From here to the end on the worker, from the copy (R60).
    auto made = std::make_shared<Variations>();
    made->base = *base;
    made->seed = static_cast<std::uint32_t> (seed);
    made->versions = render::makeVariations (*base, { static_cast<int> (count), made->seed, strength });
    if (made->versions.empty())
        return { true, "Nothing to vary: both oscillators are off, so the patch is silent. Turn one on first." };

    const auto original = json::parse (renderAndAnalyze (*base, *note));
    auto list = json::array();
    for (const auto& version : made->versions)
    {
        if (! alive->load()) // several renders long: a closing plugin does not wait for them all
            return { true, closing };
        list.push_back ({ { "variation", list.size() + 1 },
                          { "changes", patch::describeDiff (patch::diff (*base, version)) },
                          { "measurements", json::parse (renderAndAnalyze (version, *note)) } });
    }

    const auto kept = onMessageThread (
        [this, made] (PatchBinding&)
        {
            variations = *made;
            return net::McpToolResult {};
        });
    if (kept.isError)
        return kept;
    return { false,
             json { { "seed", made->seed },
                    { "original", original },
                    { "variations", std::move (list) },
                    { "note", "Nothing has changed yet: apply_variation with this seed picks one." } }
                 .dump() };
}

net::McpToolResult McpTools::applyVariation (const std::string& arguments)
{
    const auto args = json::parse (arguments, nullptr, false);
    const auto seed = args.is_object() ? numberIn (args, "seed", -1.0) : -1.0;
    const auto choice = args.is_object() ? numberIn (args, "variation", -1.0) : -1.0;
    if (! isWholeWithin (seed, 0, 2147483647) || ! isWholeWithin (choice, 0, 8))
        return { true,
                 "seed must be the one make_variations returned, variation a whole number: 1 is the first, 0 the "
                 "sound they were made from." };

    return editOnMessageThread (
        [this, wantedSeed = static_cast<std::uint32_t> (seed),
         index = static_cast<std::size_t> (choice)] (PatchBinding& b) -> net::McpToolResult
        {
            if (variations.versions.empty() || variations.seed != wantedSeed)
                return { true, "No variations with that seed: only the last set is kept. Call make_variations again." };
            if (index > variations.versions.size())
                return { true, "There are only " + std::to_string (variations.versions.size()) + " variations." };
            return engine::applyVariation (b, variations.base, variations.versions, index);
        });
}

net::McpToolResult McpTools::savePreset (const std::string& arguments)
{
    const auto args = json::parse (arguments, nullptr, false);
    const auto name = presetNameIn (args);
    if (name.empty())
        return { true, "name must be a string of 1 to 64 characters, with no line breaks." };
    const auto tags = args.value ("tags", json::array());
    if (! tags.is_array() || tags.size() > 8
        || ! std::all_of (tags.begin(), tags.end(), [] (const json& t) { return t.is_string(); }))
        return { true, "tags must be a list of up to 8 strings." };

    const auto state = std::make_shared<patch::PatchState>();
    if (const auto copied = copyPatch (state); copied.isError)
        return copied;

    // On the worker from here, on the copy: the live patch keeps its name, so saving is no edit.
    state->meta = { { "name", name }, { "tags", tags } };
    const json info { { "created", juce::Time::getCurrentTime().toISO8601 (true).toStdString() },
                      { "measurements", json::parse (renderAndAnalyze (*state, {})) } };
    const auto saved = library.save (*state, info);
    if (! saved.error.empty())
        return { true, saved.error };
    return { false, json { { "saved", name }, { "path", saved.folder.getFullPathName().toStdString() } }.dump() };
}

net::McpToolResult McpTools::listPresets() const
{
    auto presets = json::array();
    for (const auto& entry : library.list())
        presets.push_back ({ { "name", entry.name }, { "tags", entry.tags } });
    return { false, json { { "presets", std::move (presets) } }.dump() };
}

net::McpToolResult McpTools::loadPreset (const std::string& arguments)
{
    const auto name = presetNameIn (json::parse (arguments, nullptr, false));
    if (name.empty())
        return { true, "name must be a string, as list_presets shows it." };

    // Read and checked here on the worker; only the finished patch goes to the message thread.
    const auto loaded = std::make_shared<const patch::LoadedPreset> (library.load (name));
    if (! loaded->ok())
        return { true, loaded->error };
    return editOnMessageThread (
        [loaded, name] (PatchBinding& b)
        {
            b.edit (
                [&] (patch::Patch& p)
                {
                    p.begin ("Load " + name);
                    p.replace (loaded->state);
                    return p.commit();
                });
            auto patch = json::parse (getPatch (b).text);
            patch["warnings"] = loaded->warnings;
            return net::McpToolResult { false, patch.dump() };
        });
}

net::McpToolResult McpTools::call (const std::string& name, const std::string& arguments)
{
    // The arguments' shape is checked here; their values by the patch model, on the message thread.
    const auto args = json::parse (arguments, nullptr, false);
    if (name == "get_patch")
        return onMessageThread (getPatch);
    if (name == "get_sound_guide")
        return { false, soundGuide() }; // fixed text: no need of the message thread
    if (name == "render_and_analyze")
    {
        const auto note = testNote (args);
        if (! note)
            return { true, badNote };
        // A copy of the patch from the message thread; the work happens here, on the worker (R60).
        const auto state = std::make_shared<patch::PatchState>();
        const auto copied = copyPatch (state);
        return copied.isError ? copied : net::McpToolResult { false, renderAndAnalyze (*state, *note) };
    }
    if (name == "make_variations")
        return makeVariations (arguments);
    if (name == "apply_variation")
        return applyVariation (arguments);
    if (name == "save_preset")
        return savePreset (arguments);
    if (name == "list_presets")
        return listPresets();
    if (name == "load_preset")
        return loadPreset (arguments);
    if (name == "undo")
        return undo();

    if (name == "add_modulation" || name == "remove_modulation")
    {
        const auto text = [&args] (const char* key) -> std::string
        {
            const auto it = args.is_object() ? args.find (key) : args.end();
            return args.is_object() && it != args.end() && it->is_string() ? it->get<std::string>() : std::string();
        };
        const auto source = text ("source"), target = text ("target");
        if (source.empty() || target.empty())
            return { true, "source and target must be strings, as get_patch and the tool's schema name them." };
        if (name == "remove_modulation")
            return editOnMessageThread ([source, target] (PatchBinding& b)
                                        { return removeModulation (b, source, target); });
        const auto amount = args.value ("amount", json());
        return editOnMessageThread ([source, target, amount] (PatchBinding& b)
                                    { return addModulation (b, source, target, amount); });
    }

    if (name != "set_params")
        return { true, "Unknown tool: " + name };

    const auto list = args.is_object() ? args.find ("changes") : args.end();
    if (! args.is_object() || list == args.end() || ! list->is_array() || list->empty())
        return { true, "changes must be a non-empty list of {id, value}." };

    std::vector<patch::ParamEdit> edits;
    for (const auto& item : *list)
    {
        const auto id = item.is_object() ? item.find ("id") : item.end();
        const auto value = item.is_object() ? item.find ("value") : item.end();
        if (! item.is_object() || id == item.end() || ! id->is_string() || value == item.end())
            return { true, "No changes applied. Each change needs an id and a value." };
        edits.push_back ({ id->get<std::string>(), *value });
    }

    return editOnMessageThread ([edits] (PatchBinding& b) { return setParams (b, edits); });
}

net::McpToolResult McpTools::onMessageThread (const Job& job)
{
    // The patch model lives on the message thread (TDD "Tool layer"): run there and wait.
    if (juce::MessageManager::existsAndIsCurrentThread())
        return job (binding);

    struct Call
    {
        juce::WaitableEvent done { true }; // manual reset: stays signalled once set
        bool ran = false;
        net::McpToolResult result;
    };
    auto call = std::make_shared<Call>();
    auto token = alive;

    juce::MessageManager::callAsync (
        [this, call, token, job]
        {
            if (token->load()) // checked on the message thread, where shutdown() runs
            {
                call->result = job (binding);
                call->ran = true;
            }
            call->done.signal();
        });

    while (! call->done.wait (50))
        if (! alive->load())
            break;

    if (! call->done.wait (0) || ! call->ran)
        return { true, closing };
    return call->result;
}

} // namespace synombie::engine
