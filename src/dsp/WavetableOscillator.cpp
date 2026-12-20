#include "synombie/dsp/WavetableOscillator.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace synombie::dsp
{

void WavetableOscillator::prepare (double rate) noexcept
{
    sampleRate = rate > 0.0 ? rate : 48000.0;
}

void WavetableOscillator::start (double hertz, std::uint32_t seed) noexcept
{
    noteHertz = hertz;

    // xorshift32 from the seed: deterministic start phases, no global generator (R37).
    auto state = seed != 0 ? seed : 0x9e3779b9u;
    for (auto& phase : phases)
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        phase = static_cast<double> (state) / 4294967296.0;
    }
}

void WavetableOscillator::process (const Wavetable* table, const Settings& s, float* left, float* right,
                                   int numSamples) noexcept
{
    if (table == nullptr || numSamples <= 0)
        return;

    const auto voices = std::clamp (s.unisonVoices, 1, maxUnison);
    const auto centre = noteHertz * std::exp2 ((s.semitones + s.fineCents / 100.0) / 12.0);
    const auto position = std::clamp (s.position, 0.0, 1.0);

    // The prototype's sum: level / sqrt(voices) * sqrt(2), each voice panned by equal power.
    const auto gain = std::clamp (s.level, 0.0, 1.0) / std::sqrt (static_cast<double> (voices)) * std::numbers::sqrt2;

    for (int v = 0; v < voices; ++v)
    {
        const auto u = voices == 1 ? 0.0 : 2.0 * v / (voices - 1) - 1.0; // -1 to 1 across the voices
        const auto increment = centre * std::exp2 (u * s.unisonDetuneCents / 1200.0) / sampleRate;
        const auto pan = 0.5 + 0.5 * u * std::clamp (s.stereoSpread, 0.0, 1.0);
        const auto toLeft = static_cast<float> (gain * std::cos (pan * std::numbers::pi / 2.0));
        const auto toRight = static_cast<float> (gain * std::sin (pan * std::numbers::pi / 2.0));
        const auto copy = Wavetable::copyFor (increment);

        auto& phase = phases[static_cast<std::size_t> (v)];
        for (int i = 0; i < numSamples; ++i)
        {
            const auto x = table->sample (copy, position, phase);
            left[i] += x * toLeft;
            right[i] += x * toRight;
            phase += increment;
            phase -= std::floor (phase);
        }
    }
}

} // namespace synombie::dsp
