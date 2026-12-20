#include "synombie/patch/PatchState.h"

#include "synombie/schema/Schema.h"

#include <cmath>
#include <cstdint>
#include <limits>

namespace synombie::patch
{

PatchState::PatchState()
    : meta ({ { "name", "Init" }, { "tags", nlohmann::json::array() } })
{
    for (const auto& spec : schema::parameters())
        values.push_back (spec.defaultValue);
}

double PatchState::value (std::string_view id) const noexcept
{
    if (const auto index = indexOf (id))
        return values[*index];
    return std::numeric_limits<double>::quiet_NaN();
}

std::optional<std::size_t> indexOf (std::string_view id) noexcept
{
    const auto* spec = schema::find (id);
    if (spec == nullptr)
        return std::nullopt;
    return static_cast<std::size_t> (spec - schema::parameters().data());
}

nlohmann::json toJsonValue (const schema::ParamSpec& spec, double value)
{
    switch (spec.kind)
    {
        case schema::Kind::boolean:
            return value >= 0.5;
        case schema::Kind::integer:
            return static_cast<std::int64_t> (std::nearbyint (value));
        case schema::Kind::choice:
        {
            const auto index = static_cast<std::size_t> (std::nearbyint (spec.snap (value)));
            return std::string (spec.options[index]);
        }
        case schema::Kind::floating:
            break;
    }
    return value;
}

} // namespace synombie::patch
