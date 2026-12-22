#pragma once

#include "synombie/patch/PatchState.h"
#include "synombie/patch/Preset.h"

#include <juce_core/juce_core.h>
#include <nlohmann/json.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace synombie::storage
{

/** The user's saved presets: plain files in a folder they own (LIB-04), one folder per preset
    holding preset.json and info.json (TDD "History and library storage"; the audio preview comes
    with M2's library). Nothing is cached, so presets copied in by hand show up at once.

    Every call reads or writes the disk: any thread but the audio and message threads. */
class PresetLibrary
{
public:
    /** Creates nothing: the folder is made by the first save. */
    explicit PresetLibrary (juce::File libraryFolder);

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

    /** Saves a patch, named and tagged by its meta, with `info` beside it. Never replaces a
        preset: a name that is taken is refused. */
    Saved save (const patch::PatchState& state, const nlohmann::json& info) const;

    /** Reads a preset by name, upper and lower case alike when no name matches exactly. An unknown
        name is refused with the closest ones. */
    patch::LoadedPreset load (std::string_view name) const;

private:
    juce::File root;
};

} // namespace synombie::storage
