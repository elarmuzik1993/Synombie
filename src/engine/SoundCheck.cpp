#include "synombie/engine/SoundCheck.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

namespace synombie::engine
{

namespace
{
using json = nlohmann::json;

bool fromLfo (const patch::ModRoute& route)
{
    return std::string_view (route.source).starts_with ("lfo");
}

json rounded (double value, int places)
{
    if (places == 0)
        return std::llround (value); // 443, not 443.0
    const auto scale = std::pow (10.0, places);
    return std::round (value * scale) / scale;
}

json rounded (const std::optional<double>& value, int places)
{
    return value ? rounded (*value, places) : json (nullptr);
}
} // namespace

ears::Measurements measureNote (const patch::PatchState& state, render::Note note)
{
    // The release, or a reverb's that outlasts it: long enough to see it fall 40 dB.
    const auto reverb = state.value ("fx.reverb_mix") > 0.0 ? state.value ("fx.reverb_decay_ms") : 0.0;
    note.tailSeconds = std::clamp (1.2 * std::max (state.value ("env1.release_ms"), reverb) / 1000.0, 0.3, 4.0);
    const auto sound = render::renderNote (state, note);

    // An LFO on the cutoff or level would read as a slow attack: time the note without (EAR-02).
    render::StereoBuffer still;
    if (std::any_of (state.mods.begin(), state.mods.end(), fromLfo))
    {
        auto muted = state;
        std::erase_if (muted.mods, fromLfo);
        still = render::renderNote (muted, note);
    }

    return ears::measure ({ sound.left, sound.right }, note.holdSeconds, note.sampleRate, { still.left, still.right });
}

std::string toJson (const ears::Measurements& m)
{
    if (m.silent)
        return json { { "silent", true }, { "summary", m.summary } }.dump();

    return json {
        { "peak_dbfs", rounded (m.peakDbfs, 1) },
        { "rms_db", rounded (m.rmsDb, 1) },
        { "centroid_hz", rounded (m.centroidHz, 0) },
        { "rolloff85_hz", rounded (m.rolloff85Hz, 0) },
        { "low_end_db", rounded (m.lowEndDb, 1) },
        { "high_end_db", rounded (m.highEndDb, 1) },
        { "noisiness", rounded (m.noisiness, 3) },
        { "attack_ms", rounded (m.attackMs, 0) },
        { "release_ms", rounded (m.releaseMs, 0) },
        { "release_truncated", m.releaseTruncated },
        { "stereo_width", rounded (m.stereoWidth, 3) },
        { "brightness_movement", rounded (m.brightnessMovement, 3) },
        { "level_movement", rounded (m.levelMovement, 3) },
        { "movement_rate_hz", rounded (m.movementRateHz, 2) },
        { "pitch_hz", rounded (m.pitchHz, 1) },
        { "pitch_movement_cents", rounded (m.pitchMovementCents, 0) },
        { "pitch_movement_hz", rounded (m.pitchMovementHz, 2) },
        { "clipping", m.clipping },
        { "summary", m.summary }
    }.dump();
}

std::string renderAndAnalyze (const patch::PatchState& state, const render::Note& note)
{
    return toJson (measureNote (state, note));
}

} // namespace synombie::engine
