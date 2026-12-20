#include "synombie/render/Modulation.h"

#include "synombie/schema/Schema.h"

#include <algorithm>
#include <cmath>

namespace synombie::render
{

std::vector<Route> resolveRoutes (const patch::PatchState& state)
{
    const auto sources = schema::modSources();
    std::vector<Route> routes;
    for (const auto& r : state.mods)
    {
        const auto source = std::find (sources.begin(), sources.end(), r.source);
        const auto target = patch::indexOf (r.target);
        if (source == sources.end() || ! target)
            continue;
        routes.push_back ({ static_cast<std::size_t> (source - sources.begin()), *target, r.amount });
    }
    return routes;
}

double modulatedValue (const schema::ParamSpec& spec, double base, double offset) noexcept
{
    // norm_array(): unlike fromNormalised(), no rounding; the prototype modulates floats only.
    const auto n = std::clamp (spec.toNormalised (base) + offset, 0.0, 1.0);
    if (spec.scale == schema::Scale::log)
        return std::exp (std::log (spec.minimum) + n * (std::log (spec.maximum) - std::log (spec.minimum)));
    return spec.minimum + n * (spec.maximum - spec.minimum);
}

} // namespace synombie::render
