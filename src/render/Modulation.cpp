#include "synombie/render/Modulation.h"

#include "synombie/schema/Schema.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace synombie::render
{
namespace
{
// dsp::ModTarget's order.
constexpr std::array<std::string_view, dsp::numModTargets> voiceTargets {
    "osc1.wt_pos",      "osc1.level", "osc2.wt_pos",    "osc2.level",       "filter.cutoff_hz",
    "filter.resonance", "fx.drive",   "voice.pitch_st", "voice.tune_cents", "lfo1.depth",
    "lfo2.depth",       "lfo3.depth", "lfo4.depth"
};
} // namespace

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

dsp::ModRoutes voiceRoutes (const patch::PatchState& state)
{
    dsp::ModRoutes out;
    for (const auto& route : resolveRoutes (state))
    {
        const auto& spec = schema::parameters()[route.target];
        const auto target = std::find (voiceTargets.begin(), voiceTargets.end(), spec.id);
        if (target == voiceTargets.end() || route.source >= dsp::numModSources)
            continue;
        const auto travel =
            spec.scale == schema::Scale::log ? std::log2 (spec.maximum / spec.minimum) : spec.maximum - spec.minimum;
        out.amounts[route.source][static_cast<std::size_t> (target - voiceTargets.begin())] += route.amount * travel;
    }
    return out;
}

dsp::VoiceModulation voiceModulation (const patch::PatchState& state)
{
    static_assert (dsp::LfoCurve::maxPoints == schema::maxLfoPoints);
    dsp::VoiceModulation out;
    out.routes = voiceRoutes (state);
    for (std::size_t i = 0; i < out.curves.size(); ++i)
    {
        const auto drawn = state.lfoPoints.find ("lfo" + std::to_string (i + 1));
        if (drawn == state.lfoPoints.end())
            continue;
        auto& curve = out.curves[i];
        curve.count = std::min (drawn->second.size(), curve.points.size());
        for (std::size_t p = 0; p < curve.count; ++p)
            curve.points[p] = { drawn->second[p].x, drawn->second[p].y, drawn->second[p].bend };
    }
    return out;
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
