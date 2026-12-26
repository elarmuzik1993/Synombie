#include "synombie/dsp/Drive.h"

#include <algorithm>
#include <cmath>

namespace synombie::dsp
{

double Drive::gainAt (double amount) noexcept
{
    constexpr double least = 0.06, most = 21.0;
    return least * std::pow (most / least, amount);
}

void Drive::prepare (double sampleRate) noexcept
{
    const auto rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    glideSamples = std::max (1, static_cast<int> (std::lround (rate * 0.02)));
    fadeSamples = std::max (1, static_cast<int> (std::lround (rate * 0.005)));
    reset();
}

void Drive::reset() noexcept
{
    started = false;
    on.jump (0.0);
}

void Drive::process (const DriveSettings& settings, const Modulation& modulation, float* left, float* right,
                     int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    const auto targetAmount = std::clamp (settings.amount, 0.0, 1.0);
    const auto targetMix = std::clamp (settings.mix, 0.0, 1.0);
    if (started)
    {
        amount.aim (targetAmount, glideSamples);
        mix.aim (targetMix, glideSamples);
    }
    else
    {
        amount.jump (targetAmount);
        mix.jump (targetMix);
    }

    const auto a = std::clamp (amount.value + modulation.from, 0.0, 1.0);
    amount.advance (numSamples);
    const auto b = std::clamp (amount.value + modulation.to, 0.0, 1.0);

    const auto heard = a > 0.0 || b > 0.0;
    if (heard || ! (modulation.routed || targetAmount > 0.0))
    {
        if (started)
            on.aim (heard ? 1.0 : 0.0, fadeSamples);
        else
            on.jump (heard ? 1.0 : 0.0);
    }
    started = true;

    if (! (on.value > 0.0 || on.target > 0.0))
    {
        mix.advance (numSamples);
        return;
    }

    // The gain and its make-up move in a line across the call.
    const auto gainFrom = gainAt (a), gainTo = gainAt (b);
    const auto scaleFrom = 1.0 / std::tanh (gainFrom), scaleTo = 1.0 / std::tanh (gainTo);
    const auto gainStep = (gainTo - gainFrom) / numSamples, scaleStep = (scaleTo - scaleFrom) / numSamples;
    for (int i = 0; i < numSamples; ++i)
    {
        const auto gain = gainFrom + gainStep * i;
        const auto scale = scaleFrom + scaleStep * i;
        const auto wet = mix.value * on.value;
        for (auto* channel : { left, right })
        {
            const auto x = std::clamp (static_cast<double> (channel[i]), -1.0e6, 1.0e6); // R36
            channel[i] = static_cast<float> (x * (1.0 - wet) + std::tanh (x * gain) * scale * wet);
        }
        mix.advance (1);
        on.advance (1);
    }
}

} // namespace synombie::dsp
