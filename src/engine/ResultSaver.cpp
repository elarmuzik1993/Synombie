#include "synombie/engine/ResultSaver.h"

#include "synombie/agent/TurnRecord.h"
#include "synombie/engine/SoundCheck.h"
#include "synombie/render/NoteRender.h"
#include "synombie/tools/SoundGuide.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace synombie::engine
{

namespace
{
using json = nlohmann::json;

constexpr int nameCharacters = 40;
constexpr int numbersTried = 1000;

juce::String toJuce (const std::string& text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}

/** The prompt's first words, whole ones when it is cut. */
juce::String nameFrom (const juce::String& prompt)
{
    auto name = prompt.replaceCharacters ("\r\n\t", "   ").trim();
    if (name.length() > nameCharacters)
    {
        name = name.substring (0, nameCharacters + 1);
        name = name.containsChar (' ') ? name.upToLastOccurrenceOf (" ", false, false)
                                       : name.substring (0, nameCharacters);
    }
    name = name.trimCharactersAtEnd (" .,;:!?-");
    return name.isEmpty() ? "Sound" : name;
}

juce::String unusedName (const storage::PresetLibrary& library, const juce::String& wanted)
{
    juce::StringArray taken;
    for (const auto& preset : library.list())
        taken.add (toJuce (preset.name));

    auto name = wanted;
    for (int i = 2; taken.contains (name, true) && i <= numbersTried; ++i)
        name = wanted + " " + juce::String (i);
    return name; // still taken after that many: save() refuses it
}

/** Four seconds of C3, the last one its release (TDD "Saved preset"), brought under full scale if it is over. */
storage::PresetLibrary::Preview previewOf (const patch::PatchState& state, const render::Tempo& tempo)
{
    render::Note note;
    note.holdSeconds = 3.0;
    note.tailSeconds = 1.0;
    note.tempo = tempo;
    auto sound = render::renderNote (state, note);

    float peak = 0.0f;
    for (const auto* channel : { &sound.left, &sound.right })
        for (const auto sample : *channel)
            peak = std::max (peak, std::abs (sample));
    if (constexpr float ceiling = 0.9f; peak > ceiling)
        for (auto* channel : { &sound.left, &sound.right })
            for (auto& sample : *channel)
                sample *= ceiling / peak;
    return { std::move (sound.left), std::move (sound.right), note.sampleRate };
}
} // namespace

json tasteOf (const History::Entry& entry)
{
    using Decision = History::Decision;
    using Rating = History::Rating;
    const auto liked = entry.isLiked();
    const auto* decision = entry.decision == Decision::accepted ? "accepted"
        : entry.decision == Decision::rejected                  ? "rejected"
        : entry.decision == Decision::undone                    ? "undone"
                                                                : "undecided";
    return { { "liked", liked ? json (*liked) : json() },
             { "at", entry.judged.toISO8601 (true).toStdString() },
             { "decision", decision },
             { "rating", entry.rating == Rating::none ? json() : json (entry.rating == Rating::up ? "up" : "down") },
             { "note", agent::maskKeys (entry.note.toStdString()) },
             { "tweaks", patch::describeDiff (entry.tweaks) } };
}

SavedResult saveToLibrary (const storage::PresetLibrary& library, const History::Entry& entry,
                           const render::Tempo& tempo)
{
    render::Note testNote;
    testNote.tempo = tempo;
    const auto prompt = agent::maskKeys (entry.prompt.toStdString());
    const auto name = unusedName (library, nameFrom (toJuce (prompt))).toStdString();
    const auto measurements = json::parse (renderAndAnalyze (entry.tweaked.value_or (entry.patch), testNote));

    // A loaded preset's name stays with the patch through later edits: what this sound grew from.
    const auto grewFrom = entry.patch.meta.value ("name", std::string());
    const auto untouched = patch::PatchState().meta.value ("name", std::string());

    auto state = entry.tweaked.value_or (entry.patch);
    state.meta = { { "name", name }, { "tags", tools::tagsFor (prompt, measurements) } };
    const json info { { "created", entry.made.toISO8601 (true).toStdString() },
                      { "prompt", prompt },
                      { "provider", entry.provider.toStdString() },
                      { "model", entry.model.toStdString() },
                      { "measurements", measurements },
                      { "taste", tasteOf (entry) },
                      { "parent", grewFrom.empty() || grewFrom == untouched ? json() : json (grewFrom) } };
    const auto preview = previewOf (state, tempo);
    const auto saved = library.save (state, info, &preview);
    return { name, saved.folder, saved.error };
}

} // namespace synombie::engine
