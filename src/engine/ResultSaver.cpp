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
constexpr int longestName = 64; // of a preset, in characters
constexpr int mostTags = 8;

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

    // "Reese 2" counts on to "Reese 3" when there is a "Reese"; the number in "Bass 808" is its own.
    auto stem = wanted;
    if (const auto number = wanted.fromLastOccurrenceOf (" ", false, false);
        number.isNotEmpty() && number.containsOnly ("0123456789"))
        if (const auto before = wanted.upToLastOccurrenceOf (" ", false, false).trimEnd();
            taken.contains (before, true))
            stem = before;

    auto name = wanted;
    for (int i = 2; taken.contains (name, true) && i <= numbersTried; ++i)
    {
        const auto number = " " + juce::String (i);
        name = stem.substring (0, longestName - number.length()).trimEnd() + number;
    }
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

bool isPresetName (const juce::String& trimmed)
{
    for (auto c = trimmed.getCharPointer(); ! c.isEmpty(); ++c)
        if (*c < 0x20 || *c == 0x7f)
            return false;
    return trimmed.isNotEmpty() && trimmed.length() <= longestName;
}

juce::StringArray tagsIn (const juce::String& typed)
{
    auto tags = juce::StringArray::fromTokens (typed, ",", {});
    tags.trim();
    tags.removeEmptyStrings();
    tags.removeDuplicates (true);
    return tags;
}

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

std::string createdOf (const History::Entry& entry)
{
    return entry.made.toISO8601 (true).toStdString();
}

SavedResult saveToLibrary (const storage::PresetLibrary& library, const History::Entry& entry,
                           const render::Tempo& tempo, const std::optional<PresetLabel>& label)
{
    if (label)
    {
        const auto wanted = label->name.trim();
        if (! isPresetName (wanted))
            return { {}, {}, "Give it a name of 1 to 64 characters.", {} };
        if (label->tags.size() > mostTags)
            return { {}, {}, "Use up to 8 tags.", {} };
        if (const auto unused = unusedName (library, wanted); unused != wanted)
            return { {}, {}, "There is a sound named \"" + wanted.toStdString() + "\" already.", unused.toStdString() };
    }

    render::Note testNote;
    testNote.tempo = tempo;
    const auto prompt = agent::maskKeys (entry.prompt.toStdString());
    const auto givenName = entry.patch.meta.contains (patch::originKey) ? patch::nameOf (entry.patch) : std::string();
    const auto suggested =
        givenName.empty() ? nameFrom (toJuce (prompt)) : toJuce (givenName); // the AI's, if it gave one
    const auto name = (label ? label->name.trim() : unusedName (library, suggested)).toStdString();
    const auto measurements = json::parse (renderAndAnalyze (entry.tweaked.value_or (entry.patch), testNote));

    const auto grewFrom = patch::originOf (entry.patch);
    auto state = entry.tweaked.value_or (entry.patch);
    auto tags = json::array();
    if (label)
        for (const auto& tag : label->tags)
            tags.push_back (tag.toStdString());
    else
        tags = tools::tagsFor (prompt, measurements);
    state.meta = { { "name", name }, { "tags", std::move (tags) } };

    json info { { "created", createdOf (entry) },
                { "measurements", measurements },
                { "parent", grewFrom.empty() ? json() : json (grewFrom) } };
    if (! prompt.empty())
    {
        info["prompt"] = prompt;
        info["provider"] = entry.provider.toStdString();
        info["model"] = entry.model.toStdString();
        info["taste"] = tasteOf (entry);
    }
    const auto preview = previewOf (state, tempo);
    const auto saved = library.save (state, info, &preview);
    return { name, saved.folder, saved.error, {} };
}

} // namespace synombie::engine
