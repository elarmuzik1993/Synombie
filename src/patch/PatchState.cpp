#include "synombie/patch/PatchState.h"

#include "synombie/schema/Schema.h"

#include <cmath>
#include <cstdint>
#include <limits>

namespace synombie::patch
{
namespace
{
constexpr const char* unnamed = "Init"; // what every new patch is called

/** The text under this key of a patch's meta, nothing when there is none. */
std::optional<std::string> textIn (const nlohmann::json& meta, const char* key)
{
    if (meta.is_object())
        if (const auto it = meta.find (key); it != meta.end() && it->is_string())
            return it->get<std::string>();
    return std::nullopt;
}
} // namespace

PatchState::PatchState()
    : meta ({ { "name", unnamed }, { "tags", nlohmann::json::array() } })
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

std::string nameOf (const PatchState& state)
{
    auto name = textIn (state.meta, "name").value_or (std::string());
    return name == unnamed ? std::string() : name;
}

std::string originOf (const PatchState& state)
{
    const auto origin = textIn (state.meta, originKey);
    return origin ? *origin : nameOf (state);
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
