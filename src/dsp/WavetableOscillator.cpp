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

WavetableOscillator::UnisonVoice WavetableOscillator::voiceAt (const Settings& s, int v, int voices) const noexcept
{
    // The prototype's sum: level / sqrt(voices) * sqrt(2), each voice panned by equal power.
    const auto gain = std::clamp (s.level, 0.0, 1.0) / std::sqrt (static_cast<double> (voices)) * std::numbers::sqrt2;
    const auto u = voices == 1 ? 0.0 : 2.0 * v / (voices - 1) - 1.0; // -1 to 1 across the voices
    const auto centre = noteHertz * std::exp2 ((s.semitones + s.fineCents / 100.0) / 12.0);
    const auto pan = 0.5 + 0.5 * u * std::clamp (s.stereoSpread, 0.0, 1.0);
    return { centre * std::exp2 (u * s.unisonDetuneCents / 1200.0) / sampleRate,
             // Equal power, written so that a centred voice gets bit-identical sides on every libm:
             // sin(x) is cos(pi/2 - x), and cos(pi/4) and sin(pi/4) differ in the last bit.
             gain * std::cos (pan * std::numbers::pi / 2.0), gain * std::cos ((1.0 - pan) * std::numbers::pi / 2.0) };
}

void WavetableOscillator::process (const Wavetable* table, const Settings& from, const Settings& to, float* left,
                                   float* right, int numSamples) noexcept
{
    if (table == nullptr || numSamples <= 0)
        return;

    // Every continuous setting moves in a straight line from `from` to `to` across the call, so a
    // knob glide is smooth per sample (R13) while pitch and pan maths run once per call.
    const auto voices = std::clamp (to.unisonVoices, 1, maxUnison);
    const auto steps = static_cast<double> (numSamples);
    const auto positionFrom = std::clamp (from.position, 0.0, 1.0);
    const auto positionStep = (std::clamp (to.position, 0.0, 1.0) - positionFrom) / steps;

    for (int v = 0; v < voices; ++v)
    {
        const auto a = voiceAt (from, v, voices);
        const auto b = voiceAt (to, v, voices);
        const auto copy = Wavetable::copyFor (std::max (a.increment, b.increment));
        const auto incrementStep = (b.increment - a.increment) / steps;
        const auto leftStep = (b.toLeft - a.toLeft) / steps;
        const auto rightStep = (b.toRight - a.toRight) / steps;

        auto& phase = phases[static_cast<std::size_t> (v)];
        auto increment = a.increment;
        auto toLeft = a.toLeft, toRight = a.toRight, position = positionFrom;
        for (int i = 0; i < numSamples; ++i)
        {
            const auto x = static_cast<double> (table->sample (copy, position, phase));
            left[i] += static_cast<float> (x * toLeft);
            right[i] += static_cast<float> (x * toRight);
            phase += increment;
            phase -= std::floor (phase);
            increment += incrementStep;
            toLeft += leftStep;
            toRight += rightStep;
            position += positionStep;
        }
    }
}

} // namespace synombie::dsp
