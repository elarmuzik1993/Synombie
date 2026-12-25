#include "synombie/ears/Drift.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string_view>

namespace synombie::ears
{

namespace
{
constexpr double brightnessRatio = 1.4; // about half an octave
constexpr double highEndRise = 3.0;     // dB: twice the share of the sound
constexpr double lowEndDrop = 2.0;      // dB
constexpr double standsOnLows = -6.0;   // dB: a quarter of the sound is below 150 Hz
constexpr double widthStep = 0.25;

std::string line (std::string_view what, double from, double to, int places, std::string_view unit)
{
    std::ostringstream out;
    out.imbue (std::locale::classic());
    out << what << std::fixed << std::setprecision (places) << " (" << from << " to " << to << unit << ")";
    return out.str();
}
} // namespace

std::vector<std::string> drift (const Measurements& from, const Measurements& to)
{
    if (from.silent || to.silent)
        return from.silent == to.silent ? std::vector<std::string>()
                                        : std::vector<std::string> { to.silent ? "silent" : "no longer silent" };

    std::vector<std::string> out;
    const auto brighter = to.centroidHz / std::max (from.centroidHz, 1.0);
    if (brighter > brightnessRatio)
        out.push_back (line ("much brighter", from.centroidHz, to.centroidHz, 0, " Hz"));
    else if (brighter < 1.0 / brightnessRatio)
        out.push_back (line ("much darker", from.centroidHz, to.centroidHz, 0, " Hz"));
    if (to.highEndDb - from.highEndDb > highEndRise)
        out.push_back (line ("more high end", from.highEndDb, to.highEndDb, 1, " dB"));
    if (from.lowEndDb > standsOnLows && from.lowEndDb - to.lowEndDb > lowEndDrop)
        out.push_back (line ("thinner low end", from.lowEndDb, to.lowEndDb, 1, " dB"));
    if (std::abs (to.stereoWidth - from.stereoWidth) > widthStep)
        out.push_back (line (to.stereoWidth > from.stereoWidth ? "much wider" : "much narrower", from.stereoWidth,
                             to.stereoWidth, 2, ""));
    return out;
}

} // namespace synombie::ears
