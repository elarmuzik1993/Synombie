#include "synombie/patch/Idle.h"

#include "synombie/schema/Schema.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace synombie::patch
{

bool isIdle (const PatchState& state, const schema::ParamSpec& spec)
{
    const auto group = spec.group(), name = spec.name();
    const auto id = [group] (std::string_view other) { return std::string (group) + "." + std::string (other); };
    const auto routed = [&state] (auto&& matches)
    {
        return std::any_of (state.mods.begin(), state.mods.end(),
                            [&] (const ModRoute& r) { return std::abs (r.amount) > 0.0 && matches (r); });
    };
    const auto isOff = [&] (std::string_view other) // at 0, and no route lifts it
    {
        const auto wanted = id (other);
        return ! (state.value (wanted) > 0.0) && ! routed ([&] (const ModRoute& r) { return r.target == wanted; });
    };

    if (name == "enabled")
        return false;

    const auto sources = schema::modSources();
    if (std::find (sources.begin(), sources.end(), group) != sources.end())
        return ! routed ([group] (const ModRoute& r) { return r.source == group; })
            || (group.starts_with ("lfo") && name != "depth" && isOff ("depth"))
            || (name == "rate_hz" && state.value (id ("sync")) > 0.0);

    if (group == "osc1" || group == "osc2")
    {
        const auto table = [&] (std::string_view option)
        {
            const auto index = state.value (id ("wavetable"));
            const auto options = schema::find (id ("wavetable"))->options;
            return index >= 0.0 && index < static_cast<double> (options.size())
                && options[static_cast<std::size_t> (index)] == option;
        };
        return isOff ("enabled")
            || (name == "wt_pos" && (table ("sine") || table ("saw") || table ("square"))) // one shape each
            || ((name == "unison_detune" || name == "stereo_spread") && state.value (id ("unison_voices")) < 1.5);
    }

    if (group == "filter")
        return isOff ("enabled");

    if (name == "drive_mix")
        return isOff ("drive");
    if (name == "drive")
        return isOff ("drive_mix");
    for (const auto* effect : { "delay", "reverb" })
        if (group == "fx" && name.substr (0, std::string_view (effect).size()) == effect)
            if (const auto mix = std::string (effect) + "_mix"; name != mix)
                return isOff (mix);
    return false;
}

} // namespace synombie::patch
