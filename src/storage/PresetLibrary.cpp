#include "synombie/storage/PresetLibrary.h"

#include "synombie/patch/CloseMatches.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <memory>
#include <utility>

namespace synombie::storage
{

namespace
{
using json = nlohmann::json;

constexpr const char* presetFile = "preset.json";
constexpr const char* infoFile = "info.json";
constexpr const char* previewFile = "preview.ogg";
constexpr juce::int64 largestPreset = 1 << 20; // a real one is a few kB

juce::String toJuce (std::string_view text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}

/** A folder name for a preset name on every platform: it cannot leave the library, hide, or be a
    device name on Windows. The preset keeps its own name in its file. */
juce::String folderNameFor (std::string_view name)
{
    auto folder = juce::File::createLegalFileName (toJuce (name)).trim().trimCharactersAtStart (".");
    folder = folder.trimCharactersAtEnd (". ").trim();
    static const juce::StringArray devices { "CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2", "COM3", "COM4",
                                             "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3",
                                             "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9" };
    if (folder.isEmpty() || devices.contains (folder.upToFirstOccurrenceOf (".", false, false).trim(), true))
        folder = "Preset " + folder;
    return folder.trim();
}

std::string read (const juce::File& file)
{
    // Windows refuses to open a file in the moment another thread replaces it, so try again.
    for (int tries = 5; --tries >= 0 && file.existsAsFile() && file.getSize() <= largestPreset;)
    {
        juce::FileInputStream stream (file);
        if (stream.openedOk())
            return stream.readEntireStreamAsString().toStdString();
        juce::Thread::sleep (10);
    }
    return {};
}

bool write (const juce::File& file, const PresetLibrary::Preview& preview)
{
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr || preview.left.size() != preview.right.size())
        return false;

    juce::OggVorbisAudioFormat ogg;
    const auto writer = ogg.createWriterFor (stream,
                                             juce::AudioFormatWriterOptions {}
                                                 .withSampleRate (preview.sampleRate)
                                                 .withNumChannels (2)
                                                 .withBitsPerSample (ogg.getPossibleBitDepths().getLast())
                                                 .withQualityOptionIndex (ogg.getQualityOptions().size() / 2));
    const float* const channels[] { preview.left.data(), preview.right.data() };
    return writer != nullptr && writer->writeFromFloatArrays (channels, 2, static_cast<int> (preview.left.size()));
}

patch::LoadedPreset refuse (std::string why)
{
    patch::LoadedPreset result;
    result.error = std::move (why);
    return result;
}
} // namespace

PresetLibrary::PresetLibrary (juce::File libraryFolder, std::shared_ptr<ITrash> trashToUse)
    : root (std::move (libraryFolder)),
      trash (std::move (trashToUse))
{
}

juce::File PresetLibrary::defaultFolder()
{
#if JUCE_MAC
    const auto parent = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
#elif JUCE_WINDOWS
    const auto parent = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
#else
    const auto parent = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
#endif
    return parent.getChildFile ("SYNOMBIE").getChildFile ("Library");
}

std::vector<PresetLibrary::Entry> PresetLibrary::list() const
{
    std::vector<Entry> entries;
    for (const auto& folder : root.findChildFiles (juce::File::findDirectories, false))
    {
        const auto preset = json::parse (read (folder.getChildFile (presetFile)), nullptr, false);
        if (! preset.is_object() || preset.value ("format", json()) != json (patch::presetFormat))
            continue;

        Entry entry { folder.getFileName().toStdString(), {}, folder };
        if (const auto meta = preset.value ("meta", json()); meta.is_object())
        {
            if (const auto name = meta.value ("name", json()); name.is_string() && ! name.get<std::string>().empty())
                entry.name = name.get<std::string>();
            for (const auto& tag : meta.value ("tags", json::array()))
                if (tag.is_string())
                    entry.tags.push_back (tag.get<std::string>());
        }
        entries.push_back (std::move (entry));
    }
    std::sort (entries.begin(), entries.end(),
               [] (const Entry& a, const Entry& b)
               {
                   const auto order = toJuce (a.name).compareNatural (toJuce (b.name));
                   return order != 0 ? order < 0 : a.folder < b.folder;
               });
    return entries;
}

PresetLibrary::Saved PresetLibrary::save (const patch::PatchState& state, const json& info,
                                          const Preview* preview) const
{
    const auto name = state.meta.value ("name", std::string());
    const auto saved = list();
    if (std::any_of (saved.begin(), saved.end(),
                     [&] (const Entry& e) { return toJuce (e.name).equalsIgnoreCase (toJuce (name)); }))
        return { {},
                 "There is a preset named '" + name + "' already, and saving never replaces one. Pick another name." };

    // Two names can come to one folder name ("A/B" and "AB"): the second gets a number.
    const auto folder = root.getChildFile (folderNameFor (name)).getNonexistentSibling();
    if (const auto made = folder.createDirectory(); made.failed())
        return { {}, "The library folder cannot be written: " + made.getErrorMessage().toStdString() };

    // preset.json last: until it is there, list() does not see a half-written preset.
    if ((preview == nullptr || write (folder.getChildFile (previewFile), *preview))
        && folder.getChildFile (infoFile).replaceWithText (toJuce (info.dump (1)), false, false, "\n")
        && folder.getChildFile (presetFile).replaceWithText (toJuce (patch::toPresetJson (state)), false, false, "\n"))
        return { folder, {} };

    folder.deleteRecursively(); // made above, so there is nothing else in it
    return { {}, "The preset could not be written to " + folder.getFullPathName().toStdString() };
}

json PresetLibrary::info (const Entry& entry) const
{
    auto content = json::parse (read (entry.folder.getChildFile (infoFile)), nullptr, false);
    return content.is_object() ? content : json::object();
}

void PresetLibrary::updateInfo (const juce::File& presetFolder, const std::string& field, const json& value) const
{
    const auto file = presetFolder.getChildFile (infoFile);
    auto info = json::parse (read (file), nullptr, false);
    if (! info.is_object())
        return;
    info[field] = value;
    file.replaceWithText (toJuce (info.dump (1)), false, false, "\n");
}

patch::LoadedPreset PresetLibrary::load (const Entry& entry) const
{
    const auto file = entry.folder.getChildFile (presetFile);
    if (! file.existsAsFile())
        return refuse ("'" + entry.name + "' is no longer in the library.");
    return patch::fromPresetJson (read (file));
}

std::string PresetLibrary::remove (const Entry& entry) const
{
    // Anything may have happened since the user saw the list, so look again: list() has only the library's own.
    const auto now = list();
    if (std::none_of (now.begin(), now.end(),
                      [&] (const Entry& e) { return e.folder == entry.folder && e.name == entry.name; }))
        return "'" + entry.name + "' is no longer in the library.";
#if ! JUCE_WINDOWS // where a OneDrive folder can look like a link
    if (entry.folder.isSymbolicLink())
        return "'" + entry.name + "' is a link to a folder elsewhere. Delete it by hand.";
#endif

    const auto moved = trash == nullptr ? ITrash::Moved::failed : trash->move (entry.folder);
    if (moved == ITrash::Moved::wouldDelete)
        return "There is no Recycle Bin for this drive, so it would be gone for good. Delete its folder by hand: "
            + entry.folder.getFullPathName().toStdString();
    if (moved == ITrash::Moved::failed || entry.folder.exists())
        return "The system could not move it to the " + std::string (trashName) + ".";
    return {};
}

bool PresetLibrary::holds (const juce::File& presetFolder, const std::string& created) const
{
    return presetFolder.getChildFile (presetFile).existsAsFile()
        && info ({ {}, {}, presetFolder }).value ("created", json()) == json (created);
}

patch::LoadedPreset PresetLibrary::load (std::string_view name) const
{
    const auto entries = list();
    if (entries.empty())
        return refuse ("There are no saved presets yet.");

    auto found = std::find_if (entries.begin(), entries.end(), [&] (const Entry& e) { return e.name == name; });
    if (found == entries.end())
        found = std::find_if (entries.begin(), entries.end(),
                              [&] (const Entry& e) { return toJuce (e.name).equalsIgnoreCase (toJuce (name)); });
    if (found != entries.end())
        return load (*found);

    const std::vector<std::string_view> names = [&]
    {
        std::vector<std::string_view> all;
        for (const auto& e : entries)
            all.push_back (e.name);
        return all;
    }();
    std::string error = "No preset named '" + std::string (name) + "'.";
    const auto close = patch::closeMatches (name, names, 3, 0.4);
    for (std::size_t i = 0; i < close.size(); ++i)
        error += (i == 0 ? " Did you mean '" : ", '") + close[i] + "'";
    return refuse (error + (close.empty() ? " See list_presets." : "?"));
}

} // namespace synombie::storage
