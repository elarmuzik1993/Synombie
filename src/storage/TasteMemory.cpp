#include "synombie/storage/TasteMemory.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <map>
#include <string>
#include <utility>

namespace synombie::storage
{

namespace
{
using json = nlohmann::json;

constexpr const char* forgottenFile = "forgotten.json";
constexpr int daysOfLogs = 30; // files, one per day with a turn
constexpr juce::int64 largestLog = 8 << 20;

juce::String toJuce (const std::string& text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}

/** A field's text, empty when it is missing or something else: the files are the user's to edit. */
std::string textIn (const json& object, const char* key)
{
    const auto it = object.is_object() ? object.find (key) : object.end();
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

juce::Time timeIn (const json& object, const char* key)
{
    return juce::Time::fromISO8601 (toJuce (textIn (object, key)));
}

/** The lines of the newest log files of a kind, oldest first. */
std::vector<json> linesOf (const juce::File& folder, const juce::String& kind)
{
    auto files = folder.findChildFiles (juce::File::findFiles, false, kind + "-*.jsonl");
    files.sort(); // the names end in the date
    std::vector<json> lines;
    for (int i = std::max (0, files.size() - daysOfLogs); i < files.size(); ++i)
    {
        if (files[i].getSize() > largestLog)
            continue;
        for (const auto& text : juce::StringArray::fromLines (files[i].loadFileAsString()))
            if (auto line = json::parse (text.toStdString(), nullptr, false); line.is_object())
                lines.push_back (std::move (line));
    }
    return lines;
}

struct Judged
{
    juce::Time when;
    agent::RememberedSound sound;
};
} // namespace

TasteMemory::TasteMemory (juce::File libraryFolder, juce::File logFolder)
    : library (std::move (libraryFolder)),
      logs (std::move (logFolder))
{
}

std::vector<agent::RememberedSound> TasteMemory::sounds() const
{
    const auto since = forgottenUntil();
    std::vector<Judged> judged;

    for (const auto& preset : library.list())
    {
        const auto info = library.info (preset);
        const auto taste = info.value ("taste", json::object());
        const auto when = timeIn (taste, "at");
        if (! taste.is_object() || taste.value ("liked", json()) != json (true) || when <= since)
            continue;
        const auto loaded = library.load (preset);
        if (! loaded.ok())
            continue;

        const auto whole = json::parse (patch::toPresetJson (loaded.state));
        const json sound { { "values", whole.value ("values", json::object()) },
                           { "mods", whole.value ("mods", json::array()) } };
        judged.push_back ({ when,
                            { true,
                              preset.name,
                              textIn (info, "prompt"),
                              preset.tags,
                              sound.dump(),
                              {},
                              textIn (taste, "note"),
                              textIn (taste, "tweaks") } });
    }

    // The last signal of a turn has the verdict; a note or a tweak may be in an earlier one.
    struct Verdict
    {
        juce::Time when;
        bool disliked = false;
        std::string note, tweaks;
    };
    std::map<std::string, Verdict> verdicts;
    for (const auto& line : linesOf (logs, "taste"))
    {
        const auto when = timeIn (line, "time");
        if (when <= since)
            continue;
        auto& verdict = verdicts[textIn (line, "turn_id")];
        verdict.when = when;
        verdict.disliked = line.value ("liked", json()) == json (false);
        const auto signal = textIn (line, "signal");
        if (signal == "liked" || signal == "disliked" || signal == "unrated")
            verdict.note = textIn (line, "detail");
        else if (signal == "tweaked")
            verdict.tweaks = textIn (line, "detail");
    }
    if (std::any_of (verdicts.begin(), verdicts.end(), [] (const auto& v) { return v.second.disliked; }))
        for (const auto& line : linesOf (logs, "turns"))
            if (const auto it = verdicts.find (textIn (line, "turn_id")); it != verdicts.end() && it->second.disliked)
                judged.push_back ({ it->second.when,
                                    { false,
                                      {},
                                      textIn (line, "prompt"),
                                      {},
                                      {},
                                      textIn (line, "diff"),
                                      it->second.note,
                                      it->second.tweaks } });

    std::stable_sort (judged.begin(), judged.end(), [] (const Judged& a, const Judged& b) { return a.when > b.when; });
    std::vector<agent::RememberedSound> found;
    for (auto& j : judged)
        found.push_back (std::move (j.sound));
    return found;
}

bool TasteMemory::forget() const
{
    const json content { { "taste_before", juce::Time::getCurrentTime().toISO8601 (true).toStdString() } };
    return logs.createDirectory().wasOk()
        && logs.getChildFile (forgottenFile).replaceWithText (toJuce (content.dump (1)), false, false, "\n");
}

juce::Time TasteMemory::forgottenUntil() const
{
    const auto file = logs.getChildFile (forgottenFile);
    return file.existsAsFile()
        ? timeIn (json::parse (file.loadFileAsString().toStdString(), nullptr, false), "taste_before")
        : juce::Time();
}

} // namespace synombie::storage
