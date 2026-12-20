#pragma once

#include "synombie/patch/PatchState.h"

#include <string>
#include <string_view>
#include <vector>

namespace synombie::patch
{

/** The preset file's format field, shared with the prototype so its files load (SCH-05). */
inline constexpr std::string_view presetFormat = "aisynth-preset";
inline constexpr int presetVersion = 1;

/** A sparse preset (SCH-04): format, version, meta, only the non-default values, the routes and
    the scripts; keys sorted, one-space indent, as the prototype writes it. */
std::string toPresetJson (const PatchState& state);

/** What reading a preset gave. When `error` is set nothing loaded and `state` is the default. */
struct LoadedPreset
{
    PatchState state;
    std::vector<std::string> warnings;
    std::string error;

    bool ok() const noexcept { return error.empty(); }
};

/** Reads a preset, its values checked as any edit is (coerce()), its routes as addModulation().
    Unknown parameters are skipped with a warning, and a newer version loads with one (SCH-05);
    a value or route that would be refused refuses the file. */
LoadedPreset fromPresetJson (std::string_view text);

} // namespace synombie::patch
