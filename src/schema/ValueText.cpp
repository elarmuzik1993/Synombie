#include "synombie/schema/ValueText.h"

#include "synombie/schema/DisplayNames.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace synombie::schema
{

namespace
{
constexpr int significantDigits = 3;

std::string lower (std::string_view s)
{
    std::string out (s);
    for (auto& c : out)
        c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
    return out;
}

std::string_view trim (std::string_view s)
{
    const auto isSpace = [] (char c) { return std::isspace (static_cast<unsigned char> (c)) != 0; };
    while (! s.empty() && isSpace (s.front()))
        s.remove_prefix (1);
    while (! s.empty() && isSpace (s.back()))
        s.remove_suffix (1);
    return s;
}

double roundToSignificant (double value, int digits)
{
    if (value == 0.0)
        return 0.0;

    const auto scale = std::pow (10.0, digits - static_cast<int> (std::ceil (std::log10 (std::abs (value)))));
    return std::round (value * scale) / scale;
}

/** `value` with `decimals` places, never "-0". */
std::string fixed (double value, int decimals)
{
    std::ostringstream text;
    text.imbue (std::locale::classic());
    const auto scale = std::pow (10.0, decimals);
    if (std::round (std::abs (value) * scale) == 0.0)
        value = 0.0;
    text << std::fixed << std::setprecision (decimals) << value;
    return text.str();
}

/** 3 significant digits, trailing zeros kept: 8.00, 20.0, 375, 0.0100. */
std::string significant (double value)
{
    if (value == 0.0)
        return fixed (0.0, significantDigits - 1);

    const auto magnitude = static_cast<int> (std::floor (std::log10 (std::abs (value))));
    return fixed (value, std::max (0, significantDigits - 1 - magnitude));
}

std::string withUnit (std::string number, std::string_view unit)
{
    if (! unit.empty())
        (number += ' ') += unit;
    return number;
}
} // namespace

std::string formatValue (const ParamSpec& spec, double value)
{
    const auto v = spec.snap (value);
    if (spec.offAtMinimum && ! (v > spec.minimum))
        return "off";

    switch (spec.kind)
    {
        case Kind::boolean:
            return v >= 0.5 ? "on" : "off";
        case Kind::choice:
            return optionName (spec, static_cast<size_t> (v));
        case Kind::integer:
            return withUnit (fixed (v, 0), spec.unit);
        case Kind::floating:
            break;
    }

    if (spec.unit == "dB")
        return withUnit (fixed (v, 1), spec.unit);

    // Float noise far below what is shown (1e-7 of the range) reads as zero, never 1.00e-7.
    const auto shown =
        std::abs (v) < 1e-7 * (spec.maximum - spec.minimum) ? 0.0 : roundToSignificant (v, significantDigits);

    if (spec.unit == "Hz" && std::abs (shown) >= 1000.0)
        return withUnit (significant (shown / 1000.0), "kHz");
    if (spec.unit == "ms" && std::abs (shown) >= 1000.0)
        return withUnit (significant (shown / 1000.0), "s");

    return withUnit (significant (shown), spec.unit);
}

std::optional<double> parseValue (const ParamSpec& spec, std::string_view text)
{
    const auto typed = lower (trim (text));

    if (spec.kind == Kind::boolean)
    {
        if (typed == "on" || typed == "true" || typed == "1")
            return 1.0;
        if (typed == "off" || typed == "false" || typed == "0")
            return 0.0;
        return std::nullopt;
    }

    if (spec.kind == Kind::choice)
    {
        for (size_t i = 0; i < spec.options.size(); ++i)
            if (typed == lower (spec.options[i]) || typed == lower (optionName (spec, i)))
                return static_cast<double> (i);
        return std::nullopt;
    }

    if (spec.offAtMinimum && typed == "off")
        return spec.minimum;

    std::istringstream in (typed);
    in.imbue (std::locale::classic());
    double number = 0.0;
    if (! (in >> number) || ! std::isfinite (number))
        return std::nullopt;

    std::string rest;
    std::getline (in, rest);
    const auto suffix = std::string (trim (rest));
    const auto unit = lower (spec.unit);

    if (suffix == "k" || (! unit.empty() && suffix == "k" + unit))
        number *= 1000.0;
    else if (unit == "ms" && (suffix == "s" || suffix == "sec"))
        number *= 1000.0;
    else if (! suffix.empty() && suffix != unit)
        return std::nullopt;

    return spec.snap (number);
}

} // namespace synombie::schema
