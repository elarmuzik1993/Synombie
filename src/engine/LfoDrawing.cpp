#include "synombie/engine/LfoDrawing.h"

#include "synombie/dsp/Lfo.h"
#include "synombie/render/Tempo.h"
#include "synombie/schema/Schema.h"

#include <cmath>
#include <cstddef>
#include <string>

namespace synombie::engine
{

std::vector<patch::LfoPoint> drawnShape (const patch::PatchState& state, std::string_view lfo)
{
    if (const auto drawn = state.lfoPoints.find (lfo); drawn != state.lfoPoints.end())
        return drawn->second;
    std::vector<patch::LfoPoint> points;
    for (std::size_t i = 0; i < dsp::undrawn.count; ++i)
        points.push_back ({ dsp::undrawn.points[i].x, dsp::undrawn.points[i].y, dsp::undrawn.points[i].bend });
    return points;
}

std::vector<patch::LfoPoint> lineBetween (const patch::LfoPoint& from, const patch::LfoPoint& to)
{
    constexpr int places = 24;
    if (! (to.x > from.x) || std::abs (from.bend) < 1.0e-6)
        return { from, to };
    dsp::LfoCurve line;
    line.count = 2;
    line.points[0] = { 0.0, from.y, from.bend };
    line.points[1] = { 1.0, to.y, 0.0 };
    std::vector<patch::LfoPoint> out;
    for (int i = 0; i <= places; ++i)
    {
        const auto t = static_cast<double> (i) / places;
        out.push_back ({ from.x + (to.x - from.x) * t, line.value (t), 0.0 });
    }
    return out;
}

double beatsPerCycle (const patch::PatchState& state, std::string_view lfo, double beatsPerBar)
{
    const auto index = patch::indexOf (std::string (lfo) + ".sync");
    if (! index)
        return 0.0;
    const auto& options = schema::parameters()[*index].options;
    const auto option = static_cast<std::size_t> (state.values[*index]);
    return option < options.size() ? render::SyncLength::from (options[option]).beats (beatsPerBar) : 0.0;
}

} // namespace synombie::engine
