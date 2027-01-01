#pragma once

#include "synombie/patch/PatchState.h"
#include "synombie/patch/Preset.h"
#include "synombie/storage/ITrash.h"

#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace synombie::storage
{

/** The user's saved presets: plain files in a folder they own (LIB-04), one folder per preset
    holding preset.json, info.json and, for a sound saved from History, preview.ogg (TDD "History
    and library storage"). Nothing is cached, so presets copied in by hand show up at once.

    Every call reads or writes the disk: any thread but the audio and message threads. */
class PresetLibrary
{
public:
    /** Creates nothing: the folder is made by the first save. Without a trash, remove() refuses. */
    explicit PresetLibrary (juce::File libraryFolder, std::shared_ptr<ITrash> trashToUse = nullptr);

    /** Music/SYNOMBIE/Library on macOS, Documents\SYNOMBIE\Library on Windows, ~/SYNOMBIE/Library
        on Linux. */
    static juce::File defaultFolder();

    struct Entry
    {
        std::string name;
        std::vector<std::string> tags;
        juce::File folder;
    };

    /** Every preset, by name; folders without a readable preset.json are left out. */
    std::vector<Entry> list() const;

    struct Saved
    {
        juce::File folder;
        std::string error; // when set, nothing was saved
    };

    /** How a preset sounds: two channels of the same length. */
    struct Preview
    {
        std::vector<float> left, right;
        double sampleRate = 44100.0;
    };

    /** Saves a patch, named and tagged by its meta, with `info`, and a preview if there is one, beside
        it. Never replaces a preset: a name that is taken is refused. */
    Saved save (const patch::PatchState& state, const nlohmann::json& info, const Preview* preview = nullptr) const;

    /** A preset's info.json; an empty object when there is none or it cannot be read. */
    nlohmann::json info (const Entry& entry) const;

    /** Replaces one field of a saved preset's info.json, for what is learnt of it later. Does nothing when
        the preset is gone or its info cannot be read. */
    void updateInfo (const juce::File& presetFolder, const std::string& field, const nlohmann::json& value) const;

    /** Reads a preset by name, upper and lower case alike when no name matches exactly. An unknown
        name is refused with the closest ones. */
    patch::LoadedPreset load (std::string_view name) const;

    /** Reads this one of list(), also when two share a name. Refused when it is gone. */
    patch::LoadedPreset load (const Entry& entry) const;

    /** Moves this one of list() to the trash, its whole folder (LIB-10), if it is still there under that name.
        Empty when done; otherwise one plain sentence, and nothing was deleted. */
    std::string remove (const Entry& entry) const;

    /** Whether the folder a preset was saved in still holds that one, by the `created` of its info.json: another
        may have been saved there since. */
    bool holds (const juce::File& presetFolder, const std::string& created) const;

private:
    juce::File root;
    std::shared_ptr<ITrash> trash;
};

} // namespace synombie::storage
