// The engine against the prototype (ENG-08): ten presets, each measured by the ears, within 10 % of
// what the prototype measures on its own render. tests/fixtures/reference/features.txt is written by
// `python tests/fixtures/reference/generate.py`; presets.json there says what is played.
#include "synombie/ears/Measurements.h"
#include "synombie/patch/Preset.h"
#include "synombie/render/NoteRender.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>

using namespace synombie;
using json = nlohmann::json;

namespace
{
/** Every preset's measures by field, "none" left out. */
std::map<std::string, std::map<std::string, double>> prototypeFeatures()
{
    std::ifstream in (std::string (SYNOMBIE_FIXTURE_DIR) + "/reference/features.txt", std::ios::binary);
    REQUIRE (in.good());
    std::map<std::string, std::map<std::string, double>> features;
    std::string preset, field, value;
    while (std::getline (in, preset, ';') && std::getline (in, field, ';') && std::getline (in, value))
        if (value != "none")
            features[preset][field] = std::stod (value);
    return features;
}

/** Within 10 % of the prototype, or within `floor` of it: the smallest difference that means
    anything for this measure, which 10 % of a value near zero is not. */
void checkClose (const char* field, std::optional<double> ours, const std::map<std::string, double>& theirs,
                 double floor)
{
    INFO (field);
    REQUIRE (ours.has_value() == (theirs.count (field) == 1));
    if (ours)
        CHECK_THAT (*ours,
                    Catch::Matchers::WithinRel (theirs.at (field), 0.1)
                        || Catch::Matchers::WithinAbs (theirs.at (field), floor));
}
} // namespace

TEST_CASE ("ten presets measure within 10 % of the prototype (ENG-08)", "[audio][reference]")
{
    const auto features = prototypeFeatures();
    std::ifstream in (std::string (SYNOMBIE_FIXTURE_DIR) + "/reference/presets.json", std::ios::binary);
    REQUIRE (in.good());
    const auto presets = json::parse (in);
    REQUIRE (presets.size() == 10);

    for (const auto& entry : presets)
    {
        const auto name = entry["name"].get<std::string>();
        INFO (name);
        REQUIRE (features.count (name) == 1);
        const auto& theirs = features.at (name);

        const auto loaded = patch::fromPresetJson (entry["preset"].dump());
        REQUIRE (loaded.ok());
        REQUIRE (loaded.warnings.empty());

        render::Note note; // the prototype's defaults: velocity 0.8, 44.1 kHz
        note.midiNote = entry["note"].get<int>();
        note.holdSeconds = entry["hold_s"].get<double>();
        note.tailSeconds = entry["tail_s"].get<double>();
        const auto sound = render::renderNote (loaded.state, note);
        auto still = loaded.state;
        std::erase_if (still.mods, [] (const auto& r) { return std::string_view (r.source).starts_with ("lfo"); });
        const auto timing = render::renderNote (still, note);

        const auto m = ears::measure ({ sound.left, sound.right }, note.holdSeconds, note.sampleRate,
                                      { timing.left, timing.right });
        REQUIRE_FALSE (m.silent);

        // Levels are in dB: 10 % of the amplitude is 0.83 dB.
        CHECK_THAT (m.peakDbfs, Catch::Matchers::WithinAbs (theirs.at ("peak_dbfs"), 0.83));
        CHECK_THAT (m.rmsDb, Catch::Matchers::WithinAbs (theirs.at ("rms_db"), 0.83));
        checkClose ("centroid_hz", m.centroidHz, theirs, 1.0);
        checkClose ("rolloff85_hz", m.rolloff85Hz, theirs, 22.0); // one bin of the ears' spectrum
        // Below -40 dB a share is not heard, and the two engines' last traces differ.
        CHECK_THAT (std::max (m.lowEndDb, -40.0),
                    Catch::Matchers::WithinAbs (std::max (theirs.at ("low_end_db"), -40.0), 0.83));
        CHECK_THAT (std::max (m.highEndDb, -40.0),
                    Catch::Matchers::WithinAbs (std::max (theirs.at ("high_end_db"), -40.0), 0.83));
        checkClose ("noisiness", m.noisiness, theirs, 0.005);
        checkClose ("attack_ms", m.attackMs, theirs, 5.0); // the ears' window is 5 ms
        checkClose ("release_ms", m.releaseMs, theirs, 5.0);
        checkClose ("stereo_width", m.stereoWidth, theirs, 0.01);
        checkClose ("brightness_movement", m.brightnessMovement, theirs, 0.01);
        checkClose ("level_movement", m.levelMovement, theirs, 0.01);
        checkClose ("movement_rate_hz", m.movementRateHz, theirs, 0.05);
        checkClose ("pitch_hz", m.pitchHz, theirs, 0.1);
        checkClose ("pitch_movement_cents", m.pitchMovementCents, theirs, 3.0);
        checkClose ("pitch_movement_hz", m.pitchMovementHz, theirs, 0.05);
        CHECK (m.releaseTruncated == (theirs.at ("release_truncated") > 0.5));
        CHECK (m.clipping == (theirs.at ("clipping") > 0.5));
    }
}
