#pragma once

// Private to synombie_patch: the message text the prototype's f-strings make, written once.

#include <nlohmann/json.hpp>

#include <iomanip>
#include <locale>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>

namespace synombie::patch::text
{

/** Python's format(value, ".<digits>g"), in the C locale whatever the host set. */
inline std::string g (double value, int digits = 6)
{
    std::ostringstream out;
    out.imbue (std::locale::classic());
    out << std::setprecision (digits) << value;
    return out.str();
}

/** Python's float(value) for the JSON an LLM sends: a number, a bool, or a decimal string in
    the C locale. Nothing for anything else. */
inline std::optional<double> number (const nlohmann::json& value)
{
    if (value.is_boolean())
        return value.get<bool>() ? 1.0 : 0.0;
    if (value.is_number())
        return value.get<double>();
    if (! value.is_string())
        return std::nullopt;

    std::istringstream in (value.get<std::string>());
    in.imbue (std::locale::classic());
    double parsed = 0.0;
    if (! (in >> parsed))
        return std::nullopt;
    in >> std::ws;
    if (! in.eof())
        return std::nullopt;
    return parsed;
}

/** A value as the prototype's {value!r} shows it: a string in single quotes, else its JSON. */
inline std::string repr (const nlohmann::json& value)
{
    if (value.is_string())
        return "'" + value.get<std::string>() + "'";
    return value.dump();
}

/** Python's str(list(names)): ['a', 'b']. */
inline std::string list (std::span<const std::string_view> names)
{
    std::string out = "[";
    for (std::size_t i = 0; i < names.size(); ++i)
        out += (i > 0 ? ", '" : "'") + std::string (names[i]) + "'";
    return out + "]";
}

/** Python's sep.join(parts). */
template <typename Strings>
std::string join (const Strings& parts, std::string_view separator)
{
    std::string out;
    for (const auto& part : parts)
    {
        if (! out.empty())
            out += separator;
        out += part;
    }
    return out;
}

} // namespace synombie::patch::text
