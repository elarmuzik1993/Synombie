#include "synombie/schema/ParamSpec.h"

#include <algorithm>
#include <cmath>

namespace synombie::schema
{

std::string_view ParamSpec::group() const noexcept
{
    return id.substr (0, id.find ('.'));
}

std::string_view ParamSpec::name() const noexcept
{
    const auto dot = id.find ('.');
    return dot == std::string_view::npos ? id : id.substr (dot + 1);
}

double ParamSpec::snap (double value) const noexcept
{
    const auto clamped = std::clamp (value, minimum, maximum);

    switch (kind)
    {
        case Kind::floating:
            return clamped;
        case Kind::boolean:
            return clamped >= 0.5 ? 1.0 : 0.0;
        case Kind::integer:
        case Kind::choice:
            break;
    }

    // Halves to even, as the prototype's round() does: 8.5 voices is 8, not 9.
    return std::nearbyint (clamped);
}

double ParamSpec::toNormalised (double value) const noexcept
{
    const auto v = std::clamp (value, minimum, maximum);

    if (scale == Scale::log)
        return (std::log (v) - std::log (minimum)) / (std::log (maximum) - std::log (minimum));

    return (v - minimum) / (maximum - minimum);
}

double ParamSpec::fromNormalised (double normalised) const noexcept
{
    const auto n = std::clamp (normalised, 0.0, 1.0);

    if (scale == Scale::log)
        return snap (std::exp (std::log (minimum) + n * (std::log (maximum) - std::log (minimum))));

    return snap (minimum + n * (maximum - minimum));
}

} // namespace synombie::schema
