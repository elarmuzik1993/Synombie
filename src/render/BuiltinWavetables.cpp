#include "synombie/render/BuiltinWavetables.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace synombie::render
{
namespace
{
constexpr double tau = 2.0 * std::numbers::pi;

// wavescript.py's helpers; np.mod(p, 1) is p - floor(p) for these non-negative phases.
double wrap (double p)
{
    return p - std::floor (p);
}
double saw (double p)
{
    return 2.0 * wrap (p) - 1.0;
}
double square (double p, double duty = 0.5)
{
    return wrap (p) < duty ? 1.0 : -1.0;
}
double tri (double p)
{
    return 1.0 - 4.0 * std::abs (wrap (p + 0.25) - 0.5);
}

/** One sample of a built-in formula at phase x and table position t (builtin()'s scripts). */
double formula (std::string_view name, double x, double t)
{
    if (name == "saw")
        return saw (x);
    if (name == "square")
        return square (x);
    if (name == "pwm")
        return square (x, 0.5 - 0.45 * t);
    if (name == "formant")
        return std::sin (tau * x) * std::sin (tau * x * (1.0 + 8.0 * t));
    if (name == "basic_shapes") // sine, triangle, saw, square across the table
        return (1.0 - std::min (3.0 * t, 1.0)) * std::sin (tau * x)
            + std::max (0.0, 1.0 - std::abs (3.0 * t - 1.0)) * tri (x)
            + std::max (0.0, 1.0 - std::abs (3.0 * t - 2.0)) * saw (x) + std::max (0.0, 3.0 * t - 2.0) * square (x);
    return std::sin (tau * x); // sine, custom without a script, anything unknown
}
} // namespace

std::vector<float> builtinFrames (std::string_view name)
{
    constexpr auto size = static_cast<std::size_t> (dsp::Wavetable::frameSize);
    std::vector<float> out (static_cast<std::size_t> (builtinFrameCount) * size);
    std::vector<double> frame (size);

    for (int f = 0; f < builtinFrameCount; ++f)
    {
        const auto t = static_cast<double> (f) / (builtinFrameCount - 1);
        double mean = 0.0;
        for (std::size_t n = 0; n < size; ++n)
        {
            const auto v = formula (name, static_cast<double> (n) / static_cast<double> (size), t);
            frame[n] = std::isfinite (v) ? v : 0.0;
            mean += frame[n];
        }
        mean /= static_cast<double> (size);

        double peak = 0.0;
        for (auto& v : frame)
        {
            v -= mean;
            peak = std::max (peak, std::abs (v));
        }

        auto* dest = out.data() + static_cast<std::size_t> (f) * size;
        for (std::size_t n = 0; n < size; ++n)
            dest[n] = peak > 1e-9 ? static_cast<float> (frame[n] / peak) : 0.0f;
    }
    return out;
}

bool builtinMorphs (std::string_view name) noexcept
{
    return name == "basic_shapes" || name == "pwm" || name == "formant"; // the formulas that use t
}

std::unique_ptr<const dsp::Wavetable> builtinWavetable (std::string_view name)
{
    const auto frames = builtinFrames (name);
    return std::make_unique<const dsp::Wavetable> (frames, builtinMorphs (name) ? builtinFrameCount : 1);
}

} // namespace synombie::render
