#include "synombie/dsp/Limiter.h"

#include <algorithm>
#include <cmath>

namespace synombie::dsp
{

void Limiter::prepare (double sampleRate) noexcept
{
    const auto rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    holdSamples = static_cast<int> (rate * 0.025);
    release = static_cast<float> (std::exp (-1.0 / (rate * 0.2)));
    reset();
}

void Limiter::reset() noexcept
{
    envelope = 0.0f;
    held = 0;
}

void Limiter::process (float* left, float* right, int numSamples) noexcept
{
    for (int i = 0; i < numSamples; ++i)
    {
        auto l = left[i], r = right != nullptr ? right[i] : 0.0f;
        l = std::isfinite (l) ? l : 0.0f;
        r = std::isfinite (r) ? r : 0.0f;

        const auto peak = std::max (std::abs (l), std::abs (r));
        if (peak >= envelope)
        {
            envelope = peak;
            held = holdSamples;
        }
        else if (held > 0)
            --held;
        else
            envelope = std::max (peak, envelope * release);

        if (envelope > ceiling)
        {
            const auto gain = ceiling / envelope;
            l *= gain;
            r *= gain;
        }
        left[i] = l;
        if (right != nullptr)
            right[i] = r;
    }
}

} // namespace synombie::dsp
