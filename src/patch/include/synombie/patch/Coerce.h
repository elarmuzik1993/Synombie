#pragma once

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

namespace synombie::patch
{

/** One value checked against the schema (PAT-01): `value` holds it in ParamSpec's
    representation when `error` is empty. */
struct Coerced
{
    double value = 0.0;
    std::string warning; // set when a number was clamped into range
    std::string error;   // set when the value was refused; `value` is then meaningless

    bool ok() const noexcept { return error.empty(); }
};

/** Validates one value for a parameter, as the prototype's coerce() does. An unknown id is
    refused with up to three close ids; a bool takes true or false, or the strings true, false,
    on, off; an enum takes one of its options, a typo refused with the closest; a number takes a
    JSON number, bool or numeric string, out of range clamped with a warning, an int rounded
    halves to even. */
Coerced coerce (std::string_view id, const nlohmann::json& value);

} // namespace synombie::patch
