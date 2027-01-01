#include "synombie/tools/Registry.h"

#include "synombie/schema/Schema.h"
#include "synombie/tools/Arguments.h"

#include <algorithm>
#include <utility>

namespace synombie::tools
{

namespace
{
using json = nlohmann::json;

constexpr const char* noArguments = R"({"type":"object","properties":{}})";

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

constexpr const char* soundGuideSchema = R"json({
  "type": "object",
  "properties": {
    "sound": { "type": "string",
               "description": "What was asked for, with its kind of sound: dark reese bass. For a change, name the kind it is now: brighter pad. Left out: the whole guide" },
    "names": { "type": "array", "items": { "type": "string" },
               "description": "Only these recipes or techniques, by the names the guide lists under more" }
  }
})json";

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

constexpr const char* nameSoundSchema = R"json({
  "type": "object",
  "properties": { "name": { "type": "string", "description": "1 to 64 characters" } },
  "required": [ "name" ]
})json";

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

/** The input schema of a route tool, its sources and targets listed from the parameter table. */
json routeSchema (bool withAmount)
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
    return { { "type", "object" }, { "properties", std::move (properties) }, { "required", std::move (required) } };
}

json drawLfoSchema()
{
    auto lfos = json::array();
    for (const auto source : schema::modSources())
        if (source.substr (0, 3) == "lfo")
            lfos.push_back (std::string (source));
    const json numbers { { "type", "array" }, { "items", { { "type", "number" } } } };
    auto steps = numbers;
    steps["description"] = "For a rhythm: 2 to 16 levels, -1..1, each held for an equal part of the cycle";
    const json points {
        { "type", "array" },
        { "items", numbers },
        { "description",
          "Or, for a curve: 2 to 32 [x, y, bend]. x runs from 0 to 1 over the cycle, y is -1..1; bend, -1..1, curves "
          "the line to the next point (0 straight, above 0 fast then slow). Two points at one x make a jump" }
    };
    return { { "type", "object" },
             { "properties",
               { { "lfo", { { "type", "string" }, { "enum", std::move (lfos) } } },
                 { "steps", std::move (steps) },
                 { "points", points } } },
             { "required", json::array ({ "lfo" }) } };
}

/** Every tool, once. Immutable after its first use. */
const std::vector<Tool>& allTools()
{
    static const std::vector<Tool> all = []() -> std::vector<Tool>
    {
        return {
            { "get_patch",
              "Read the current patch: non-default parameter values, modulation routes, wavetable scripts and drawn "
              "LFO "
              "shapes.",
              json::parse (noArguments) },
            { "set_params",
              "Set one or more parameters atomically. Use exact ids from the schema. Out-of-range numbers "
              "are clamped and reported.",
              json::parse (setParamsSchema) },
            { "add_modulation",
              "Route a modulation source to a modulatable parameter (or update the amount of an existing route).",
              routeSchema (true) },
            { "remove_modulation", "Remove a modulation route.", routeSchema (false) },
            { "draw_lfo",
              "Draw an LFO's shape, one cycle long, and switch the LFO to it (shape drawn): a rhythm or gesture of its "
              "own. Set its speed with rate_hz or sync, and route it to be heard. With start once it is an envelope.",
              drawLfoSchema() },
            { "get_sound_guide",
              "How to make a described sound: recipes for basses, pads, leads, plucks, keys, brass and bells, and "
              "what words like warm, fat or squelchy mean on the knobs, and creative techniques for one move beyond "
              "what was asked. Read it before building or changing a sound, saying which: it answers with what fits.",
              json::parse (soundGuideSchema) },
            { "render_and_analyze",
              "Play a test note offline and measure it: brightness (spectral centroid), how much is low and high end, "
              "attack, release, stereo "
              "width, movement rate and depth, pitch and its vibrato (null when it cannot tell), noisiness, clipping. "
              "Call it after edits to check that the "
              "result matches the request. The user hears nothing.",
              json::parse (renderSchema) },
            { "make_variations",
              "Make 2 to 8 versions of the current patch, a few knobs of each nudged within musical ranges, and "
              "measure each as render_and_analyze does, and say which kept the style and which turned experimental. "
              "Use it to explore, or to offer the user a choice. The patch "
              "does not change until apply_variation. Takes up to a few seconds.",
              json::parse (makeVariationsSchema) },
            { "apply_variation",
              "Turn the patch into one of the versions make_variations returned last, as one undo step. Call it again "
              "to hear another; variation 0 goes back to the sound they were made from.",
              json::parse (applyVariationSchema) },
            { "name_sound",
              "Name the sound you made: the user sees it in SYNOMBIE's header and Save suggests it. 2 or 3 words that "
              "say how it sounds: Midnight Reese. Call it last, when a new sound is finished, or when a change made it "
              "another kind of sound; keep the name after a small change. It saves nothing.",
              json::parse (nameSoundSchema) },
            { "save_preset",
              "Save the current patch in the user's library, with a name, up to 8 tags and its measurements. Only when "
              "the user asks for it. A name that is taken is refused: a preset is never replaced.",
              json::parse (savePresetSchema) },
            { "list_presets", "Name and tags of every preset in the user's library.", json::parse (noArguments) },
            { "load_preset",
              "Load a saved preset by name, in place of the whole current patch, as one undo step. Returns the patch "
              "as get_patch does.",
              json::parse (loadPresetSchema) },
            { "undo",
              "Take back your own last edit, and call it again for the one before. It never undoes what the user did: "
              "it is refused when the patch was changed after your edit.",
              json::parse (noArguments) }
        };
    }();
    return all;
}
} // namespace

std::vector<Tool> toolsFor (Client client, SchemaLevel level)
{
    auto offered = allTools();
    if (client == Client::chat)
        std::erase_if (offered, [] (const Tool& tool) { return tool.name == "undo"; });
    if (level == SchemaLevel::basic)
        for (auto& tool : offered)
            tool.inputSchema = basicSchema (std::move (tool.inputSchema));
    return offered;
}

const Tool* findTool (std::string_view name)
{
    const auto& all = allTools();
    const auto found = std::find_if (all.begin(), all.end(), [name] (const Tool& tool) { return tool.name == name; });
    return found == all.end() ? nullptr : &*found;
}

bool needsInstance (std::string_view tool)
{
    return tool != "get_sound_guide" && tool != "list_presets" && tool != listInstances;
}

std::vector<Tool> forSeveralInstances (std::vector<Tool> tools)
{
    for (auto& tool : tools)
        if (needsInstance (tool.name))
            tool.inputSchema["properties"][instanceArgument] = {
                { "type", "string" },
                { "description", "Which SYNOMBIE, by name or id from list_instances. Needed when several are open." }
            };
    tools.insert (
        tools.begin(),
        { listInstances,
          "The open SYNOMBIE instances: name, id, patch, and whose window the user used last. Call it when the user "
          "names one or speaks of several, then pass instance to the other tools; with one open it can be "
          "left out. A name can change, an id does not.",
          json::parse (noArguments) });
    return tools;
}

std::string instructions()
{
    return "SYNOMBIE is a wavetable synth. Asked for a sound (a Reese bass, a warm pad, something "
           "darker), call get_sound_guide with it first: it has recipes to start from and techniques to surprise with. "
           "Read "
           "the patch with "
           "get_patch, change its knobs with set_params, using the exact ids below (osc1/osc2.level stands for "
           "osc1.level and osc2.level), and "
           "make it move with "
           "add_modulation and remove_modulation. env2, env3 and the LFOs are heard only through a "
           "modulation route: for a slow filter wobble, set lfo1.rate_hz (lfo1.sync for one in time) and add lfo1 to "
           "filter.cutoff_hz. Check your work with render_and_analyze; explore with make_variations. When a new "
           "sound is finished, name it with name_sound; after a small change keep its name. The custom "
           "wavetable is not built yet and plays "
           "a sine.\n\n"
        + schema::compactSchema();
}

} // namespace synombie::tools
