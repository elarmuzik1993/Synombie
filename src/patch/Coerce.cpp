#include "synombie/patch/Coerce.h"

#include "Text.h"

#include "synombie/patch/CloseMatches.h"
#include "synombie/schema/Schema.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>

namespace synombie::patch
{
namespace
{
std::string lower (std::string s)
{
    std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) {
        return static_cast<char> (std::tolower (c));
    });
    return s;
}

Coerced refuse (std::string message)
{
    Coerced result;
    result.error = std::move (message);
    return result;
}
} // namespace

Coerced coerce (std::string_view id, const nlohmann::json& value)
{
    const auto* spec = schema::find (id);
    if (spec == nullptr)
    {
        std::vector<std::string_view> ids;
        for (const auto& p : schema::parameters())
            ids.push_back (p.id);
        const auto suggestions = closeMatches (id, ids, 3, 0.5);
        const auto hint = suggestions.empty() ? std::string()
                                              : " Did you mean: " + text::join (suggestions, ", ") + "?";
        return refuse ("Unknown parameter '" + std::string (id) + "'." + hint);
    }

    const auto pid = std::string (id);

    if (spec->kind == schema::Kind::boolean)
    {
        if (value.is_boolean())
            return { value.get<bool>() ? 1.0 : 0.0, {}, {} };
        if (value.is_string())
        {
            const auto word = lower (value.get<std::string>());
            if (word == "true" || word == "on")
                return { 1.0, {}, {} };
            if (word == "false" || word == "off")
                return { 0.0, {}, {} };
        }
        return refuse (pid + " expects true/false, got " + text::repr (value));
    }

    if (spec->kind == schema::Kind::choice)
    {
        if (value.is_string())
        {
            const auto name = value.get<std::string>();
            const auto& options = spec->options;
            if (const auto it = std::find (options.begin(), options.end(), name); it != options.end())
                return { static_cast<double> (it - options.begin()), {}, {} };
        }
        const auto word = value.is_string() ? value.get<std::string>() : value.dump();
        const auto suggestion = closeMatches (word, spec->options, 1);
        const auto hint = suggestion.empty() ? std::string() : " Did you mean '" + suggestion[0] + "'?";
        return refuse (pid + " must be one of " + text::list (spec->options) + ", got " + text::repr (value)
                       + "." + hint);
    }

    const auto number = text::number (value);
    if (! number)
        return refuse (pid + " expects a number (" + (spec->unit.empty() ? "unitless" : std::string (spec->unit))
                       + "), got " + text::repr (value));
    if (! std::isfinite (*number))
        return refuse (pid + " must be finite");

    Coerced result;
    result.value = *number;
    if (*number < spec->minimum || *number > spec->maximum)
    {
        const auto clamped = std::clamp (*number, spec->minimum, spec->maximum);
        result.warning = pid + "=" + text::g (*number) + " out of range [" + text::g (spec->minimum) + ", "
                       + text::g (spec->maximum) + "] " + std::string (spec->unit) + "; clamped to "
                       + text::g (clamped);
    }
    result.value = spec->snap (result.value);
    return result;
}

} // namespace synombie::patch
