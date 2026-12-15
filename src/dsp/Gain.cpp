#include "synombie/dsp/Gain.h"

#include <algorithm>
#include <cmath>

namespace synombie::dsp
{

void Gain::prepare (double sampleRate, double rampSeconds) noexcept
{
    rampLengthSamples = std::max (0, static_cast<int> (std::lround (sampleRate * rampSeconds)));
    reset();
}

void Gain::reset() noexcept
{
    current = target;
    rampStart = target;
    step = 0.0f;
    rampPosition = 0;
    stepsRemaining = 0;
}

void Gain::setGainDecibels (float decibels) noexcept
{
    setGainLinear (decibelsToGain (decibels));
}

void Gain::setGainLinear (float gain) noexcept
{
    gain = std::max (0.0f, gain);

    if (gain == target)
        return;

    target = gain;

    if (rampLengthSamples == 0)
    {
        reset();
        return;
    }

    rampStart = current;
    rampPosition = 0;
    stepsRemaining = rampLengthSamples;
    step = (target - rampStart) / static_cast<float> (rampLengthSamples);
}

void Gain::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (numChannels <= 0 || numSamples <= 0)
        return;

    const auto rampSamples = std::min (numSamples, stepsRemaining);

    // Ramp segment: each sample's gain comes from where the ramp started and how far into it the
    // sample is, never from the previous block's gain, so rounding cannot build up across blocks
    // and any block split gives the same curve, bit for bit.
    if (rampSamples > 0)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = channels[ch];

            for (int i = 0; i < rampSamples; ++i)
                data[i] *= rampStart + step * static_cast<float> (rampPosition + i + 1);
        }

        rampPosition += rampSamples;
        stepsRemaining -= rampSamples;
        current = stepsRemaining == 0 ? target : rampStart + step * static_cast<float> (rampPosition);
    }

    // Steady segment.
    if (rampSamples < numSamples)
    {
        const auto g = current;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = channels[ch];

            if (g == 0.0f)
                std::fill (data + rampSamples, data + numSamples, 0.0f);
            else if (g != 1.0f)
                for (int i = rampSamples; i < numSamples; ++i)
                    data[i] *= g;
        }
    }
}

float Gain::decibelsToGain (float decibels) noexcept
{
    return decibels <= minimumDecibels ? 0.0f : std::pow (10.0f, decibels * 0.05f);
}

} // namespace synombie::dsp
