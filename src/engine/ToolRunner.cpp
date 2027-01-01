#include "synombie/engine/ToolRunner.h"

#include "synombie/ears/Drift.h"
#include "synombie/engine/ResultSaver.h"
#include "synombie/engine/SoundCheck.h"
#include "synombie/patch/Diff.h"
#include "synombie/render/Variations.h"
#include "synombie/tools/PatchTools.h"
#include "synombie/tools/SoundGuide.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace synombie::engine
{

namespace
{
using json = nlohmann::json;

constexpr const char* closing = "SYNOMBIE is closing; nothing was changed.";
constexpr const char* chatIsOpen =
    "Nothing was changed: the user's chat in SYNOMBIE has changes they have not accepted "
    "or rejected yet. Ask them to, then try again.";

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

/** The name among the arguments, trimmed; empty when it is missing, too long or has control characters. */
std::string presetNameIn (const json& args)
{
    const auto it = args.find ("name");
    if (it == args.end() || ! it->is_string())
        return {};
    const auto name = juce::String::fromUTF8 (it->get<std::string>().c_str()).trim();
    return isPresetName (name) ? name.toStdString() : std::string();
}

} // namespace

ToolRunner::ToolRunner (PatchBinding& patchBinding, storage::PresetLibrary presets, Edits whose)
    : binding (patchBinding),
      edits (whose),
      library (std::move (presets))
{
}

ToolRunner::~ToolRunner()
{
    shutdown();
}

/** One edit of the patch model, whole or refused. Message thread. */
tools::ToolResult ToolRunner::edit (PatchBinding& target, std::string label,
                                    const std::function<tools::ToolResult (patch::Patch&)>& change) const
{
    const bool turnOpen = target.patch().inTransaction();
    if (edits == Edits::partOfTurn)
    {
        if (! turnOpen)
            return { true, "The project was reloaded, so this request no longer applies. Stop, and tell the user." };
        return target.edit (change);
    }

    if (turnOpen)
        return { true, chatIsOpen };
    return target.edit (
        [&] (patch::Patch& p)
        {
            p.begin (std::move (label));
            auto result = change (p);
            if (result.isError)
                p.reject();
            else
                p.commit();
            return result;
        });
}

void ToolRunner::shutdown()
{
    alive->store (false);
}

void ToolRunner::resume()
{
    alive = std::make_shared<std::atomic<bool>> (true);
}

tools::ToolResult ToolRunner::editOnMessageThread (const Job& job)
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

tools::ToolResult ToolRunner::undo()
{
    return onMessageThread (
        [this] (PatchBinding& b) -> tools::ToolResult
        {
            if (b.patch().inTransaction())
                return { true, chatIsOpen };
            b.pullFromHost(); // a knob moved a moment ago counts
            const auto now = b.patch().state();
            if (agentSteps.empty())
                return { true, "You have no edit to undo." };
            const auto& last = agentSteps.back();
            if (b.patch().newestStep() != last.number
                || ! patch::diff (last.after, now).empty()) // naming the sound since is no change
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

tools::ToolResult ToolRunner::copyPatch (const std::shared_ptr<patch::PatchState>& into)
{
    // Shared, because the job may still be waiting when a shutdown ends the call.
    return onMessageThread (
        [into] (PatchBinding& b)
        {
            b.pullFromHost(); // a knob moved a moment ago counts
            *into = b.patch().state();
            return tools::ToolResult {};
        });
}

tools::ToolResult ToolRunner::makeVariations (const json& args)
{
    auto note = testNote (args);
    if (! note)
        return { true, badNote };
    note->tempo = binding.songTempo();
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

    const auto original = measureNote (*base, *note);
    auto list = json::array();
    for (const auto& version : made->versions)
    {
        if (! alive->load()) // several renders long: a closing plugin does not wait for them all
            return { true, closing };
        const auto measured = measureNote (version, *note);
        const auto drifted = ears::drift (original, measured);
        list.push_back ({ { "variation", list.size() + 1 },
                          { "changes", patch::describeDiff (patch::diff (*base, version)) },
                          { "style", drifted.empty() ? "kept" : "experimental" },
                          { "drift", drifted },
                          { "measurements", json::parse (toJson (measured)) } });
    }

    const auto kept = onMessageThread (
        [this, made] (PatchBinding&)
        {
            variations = *made;
            return tools::ToolResult {};
        });
    if (kept.isError)
        return kept;
    return { false,
             json { { "seed", made->seed },
                    { "original", json::parse (toJson (original)) },
                    { "variations", std::move (list) },
                    { "note",
                      "Nothing has changed yet: apply_variation with this seed picks one. Pick a \"kept\" one unless "
                      "the user asked to leave the style; an \"experimental\" one drifted out of it, as its "
                      "drift says: offer it by number instead." } }
                 .dump() };
}

tools::ToolResult ToolRunner::applyVariation (const json& args)
{
    const auto seed = numberIn (args, "seed", -1.0);
    const auto choice = numberIn (args, "variation", -1.0);
    if (! isWholeWithin (seed, 0, 2147483647) || ! isWholeWithin (choice, 0, 8))
        return { true,
                 "seed must be the one make_variations returned, variation a whole number: 1 is the first, 0 the "
                 "sound they were made from." };

    return editOnMessageThread (
        [this, wantedSeed = static_cast<std::uint32_t> (seed),
         index = static_cast<std::size_t> (choice)] (PatchBinding& b) -> tools::ToolResult
        {
            if (variations.versions.empty() || variations.seed != wantedSeed)
                return { true, "No variations with that seed: only the last set is kept. Call make_variations again." };
            if (index > variations.versions.size())
                return { true, "There are only " + std::to_string (variations.versions.size()) + " variations." };
            return edit (b, index == 0 ? "Back from variations" : "Variation " + std::to_string (index),
                         [&] (patch::Patch& p)
                         { return tools::applyVariation (p, variations.base, variations.versions, index); });
        });
}

tools::ToolResult ToolRunner::nameSound (const json& args)
{
    const auto name = presetNameIn (args);
    if (name.empty() || name == patch::unnamed)
        return { true, "name must be a string of 1 to 64 characters, with no line breaks, and not Init." };
    return editOnMessageThread (
        [this, name] (PatchBinding& b)
        {
            return edit (b, "Name " + name,
                         [&] (patch::Patch& p)
                         {
                             p.setName (name);
                             return tools::ToolResult { false, json { { "name", name } }.dump() };
                         });
        });
}

tools::ToolResult ToolRunner::savePreset (const json& args)
{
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

tools::ToolResult ToolRunner::listPresets() const
{
    auto presets = json::array();
    for (const auto& entry : library.list())
        presets.push_back ({ { "name", entry.name }, { "tags", entry.tags } });
    return { false, json { { "presets", std::move (presets) } }.dump() };
}

tools::ToolResult ToolRunner::loadPreset (const json& args)
{
    const auto name = presetNameIn (args);
    if (name.empty())
        return { true, "name must be a string, as list_presets shows it." };

    // Read and checked here on the worker; only the finished patch goes to the message thread.
    const auto loaded = std::make_shared<const patch::LoadedPreset> (library.load (name));
    if (! loaded->ok())
        return { true, loaded->error };
    return editOnMessageThread (
        [this, loaded, name] (PatchBinding& b)
        {
            const auto done = edit (b, "Load " + name,
                                    [&] (patch::Patch& p)
                                    {
                                        p.replace (loaded->state);
                                        return tools::ToolResult {};
                                    });
            if (done.isError)
                return done;
            auto patch = json::parse (tools::getPatch (b.patch().state()).text);
            patch["warnings"] = loaded->warnings;
            return tools::ToolResult { false, patch.dump() };
        });
}

tools::ToolResult ToolRunner::run (const std::string& name, const json& args)
{
    using PatchTool = tools::ToolResult (*) (patch::Patch&, const json&);
    const auto editWith = [&] (PatchTool change)
    {
        return editOnMessageThread ([this, name, args, change] (PatchBinding& b)
                                    { return edit (b, name, [&] (patch::Patch& p) { return change (p, args); }); });
    };
    if (name == "set_params")
        return editWith (tools::setParams);
    if (name == "add_modulation")
        return editWith (tools::addModulation);
    if (name == "remove_modulation")
        return editWith (tools::removeModulation);
    if (name == "draw_lfo")
        return editWith (tools::drawLfo);

    if (name == "get_patch")
        return onMessageThread (
            [] (PatchBinding& b)
            {
                b.pullFromHost(); // a knob moved a moment ago counts
                return tools::getPatch (b.patch().state());
            });
    if (name == "get_sound_guide")
        return tools::getSoundGuide (args); // fixed text: no need of the message thread
    if (name == "render_and_analyze")
    {
        auto note = testNote (args);
        if (! note)
            return { true, badNote };
        note->tempo = binding.songTempo();
        // A copy of the patch from the message thread; the work happens here, on the worker (R60).
        const auto state = std::make_shared<patch::PatchState>();
        const auto copied = copyPatch (state);
        if (copied.isError)
            return copied;
        auto heard = json::parse (renderAndAnalyze (*state, *note));
        const auto soundName = patch::nameOf (*state);
        heard["name"] = soundName.empty() ? json() : json (soundName);
        if (soundName.empty())
            heard["reminder"] = "This sound has no name yet. When it is finished, call name_sound.";
        return { false, heard.dump() };
    }
    if (name == "make_variations")
        return makeVariations (args);
    if (name == "apply_variation")
        return applyVariation (args);
    if (name == "name_sound")
        return nameSound (args);
    if (name == "save_preset")
        return savePreset (args);
    if (name == "list_presets")
        return listPresets();
    if (name == "load_preset")
        return loadPreset (args);
    if (name == "undo")
        return undo();
    return { true, "Unknown tool: " + name };
}

tools::ToolResult ToolRunner::onMessageThread (const Job& job)
{
    // The patch model lives on the message thread (TDD "Tool layer"): run there and wait.
    if (juce::MessageManager::existsAndIsCurrentThread())
        return job (binding);

    struct Call
    {
        juce::WaitableEvent done { true }; // manual reset: stays signalled once set
        bool ran = false;
        tools::ToolResult result;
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
