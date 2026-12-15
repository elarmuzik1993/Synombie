#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <cstdint>

namespace synombie::test
{

/** Deterministic stereo test signal: a 440 Hz sine on the left, seeded white noise on the right.
    Platform maths libraries may differ in the last bit of sin(), so compare renders of it
    with a tolerance, never bit-exactly across machines. */
inline juce::AudioBuffer<float> makeTestSignal (int numSamples, double sampleRate, std::uint32_t seed = 1)
{
    juce::AudioBuffer<float> buffer (2, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        seed = seed * 1664525u + 1013904223u; // Numerical Recipes LCG: identical everywhere
        const auto noise = static_cast<float> (seed >> 8) / static_cast<float> (1u << 24) * 2.0f - 1.0f;

        buffer.setSample (
            0, i, 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / sampleRate)));
        buffer.setSample (1, i, 0.25f * noise);
    }

    return buffer;
}

} // namespace synombie::test
