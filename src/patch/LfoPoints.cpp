#include "synombie/patch/LfoPoints.h"

#include "synombie/schema/Schema.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace synombie::patch
{
namespace
{
CheckedLfoPoints refuse (std::string message)
{
    CheckedLfoPoints result;
    result.error = std::move (message);
    return result;
}
} // namespace

CheckedLfoPoints checkLfoPoints (std::string_view lfo, const nlohmann::json& points)
{
    if (! indexOf (std::string (lfo) + ".shape"))
        return refuse ("Unknown LFO '" + std::string (lfo) + "'");
    if (! points.is_array() || points.size() < 2 || points.size() > schema::maxLfoPoints)
        return refuse ("points must be a list of 2 to " + std::to_string (schema::maxLfoPoints) + " [x, y, bend]");

    CheckedLfoPoints result;
    bool clamped = false;
    for (const auto& point : points)
    {
        const auto name = "point " + std::to_string (result.points.size() + 1);
        std::array<double, 3> read {}; // x, y and bend, which may be left out
        auto valid = point.is_array() && (point.size() == 2 || point.size() == 3);
        for (std::size_t i = 0; valid && i < point.size(); ++i)
        {
            valid = point[i].is_number();
            read[i] = valid ? point[i].get<double>() : 0.0;
            valid = valid && std::isfinite (read[i]);
        }
        if (! valid)
            return refuse (name + " must be [x, y] or [x, y, bend], all numbers");

        const auto [x, y, bend] = read;
        if (x < 0.0 || x > 1.0)
            return refuse (name + ": x must be 0..1");
        if (! result.points.empty() && x < result.points.back().x)
            return refuse (name + ": x must not be less than the point before's");
        clamped = clamped || std::abs (y) > 1.0 || std::abs (bend) > 1.0;
        result.points.push_back ({ x, std::clamp (y, -1.0, 1.0), std::clamp (bend, -1.0, 1.0) });
    }
    if (result.points.front().x > 0.0 || result.points.back().x < 1.0)
        return refuse ("the first point must be at x 0 and the last at x 1");
    if (clamped)
        result.warnings.push_back ("y and bend clamped to -1..1");
    return result;
}

std::vector<LfoPoint> heldSteps (std::span<const double> levels)
{
    std::vector<LfoPoint> points;
    const auto count = static_cast<double> (levels.size());
    for (std::size_t i = 0; i < levels.size(); ++i)
        for (const auto end : { i, i + 1 })
            points.push_back ({ static_cast<double> (end) / count, levels[i], 0.0 });
    return points;
}

nlohmann::json toJson (std::span<const LfoPoint> points)
{
    auto list = nlohmann::json::array();
    for (const auto& p : points)
        list.push_back (nlohmann::json::array ({ p.x, p.y, p.bend }));
    return list;
}

} // namespace synombie::patch
