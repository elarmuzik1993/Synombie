#include "synombie/dsp/WavetableOscillator.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

namespace synombie::dsp
{

namespace
{
/** `phase`, which is at least 0, within one cycle. Runs for every sample of every unison voice, and
    std::floor is a library call on x86-64 without SSE4.1: only a pitch above the sample rate needs it. */
double wrapped (double phase) noexcept
{
    if (phase < 2.0)
        return phase >= 1.0 ? phase - 1.0 : phase;
    return phase - std::floor (phase);
}
} // namespace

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

WavetableOscillator::UnisonVoice WavetableOscillator::fadedVoice (const Settings& s, int v, const Fade& fade,
                                                                  double at) const noexcept
{
    const auto before = std::clamp (fade.from.unisonVoices, 1, maxUnison);
    const auto after = std::clamp (fade.to.unisonVoices, 1, maxUnison);
    if (before == after)
        return voiceAt (s, v, after);

    // A voice only one count has keeps that one's pitch and pan, and fades.
    auto a = voiceAt (s, v, v < before ? before : after);
    auto b = voiceAt (s, v, v < after ? after : before);
    if (v >= before)
        a.toLeft = a.toRight = 0.0;
    if (v >= after)
        b.toLeft = b.toRight = 0.0;
    const auto mix = [at] (double x, double y) { return x + (y - x) * at; };
    return { mix (a.increment, b.increment), mix (a.toLeft, b.toLeft), mix (a.toRight, b.toRight) };
}

void WavetableOscillator::process (const Fade& fade, const Settings& from, const Settings& to, float* left,
                                   float* right, int numSamples) noexcept
{
    if ((fade.from.table == nullptr && fade.to.table == nullptr) || numSamples <= 0)
        return;

    // Every continuous setting moves in a straight line from `from` to `to` across the call, so a
    // knob glide is smooth per sample (R13) while pitch and pan maths run once per call.
    const auto voices = std::clamp (std::max (fade.from.unisonVoices, fade.to.unisonVoices), 1, maxUnison);
    const auto steps = static_cast<double> (numSamples);
    const auto positionFrom = std::clamp (from.position, 0.0, 1.0);
    const auto positionStep = (std::clamp (to.position, 0.0, 1.0) - positionFrom) / steps;
    const auto twoTables = fade.from.table != fade.to.table;
    const auto fadeStep = (fade.end - fade.start) / steps;

    for (int v = 0; v < voices; ++v)
    {
        const auto a = fadedVoice (from, v, fade, fade.start);
        const auto b = fadedVoice (to, v, fade, fade.end);
        if (! std::isfinite (a.increment) || ! std::isfinite (b.increment)) // silent, never a wild read (R36)
            continue;
        const auto copy = Wavetable::copyFor (std::max (a.increment, b.increment));
        const auto incrementStep = (b.increment - a.increment) / steps;
        const auto leftStep = (b.toLeft - a.toLeft) / steps;
        const auto rightStep = (b.toRight - a.toRight) / steps;

        auto& phase = phases[static_cast<std::size_t> (v)];
        auto increment = a.increment;
        auto toLeft = a.toLeft, toRight = a.toRight, position = positionFrom;
        const auto play = [&] (auto&& sampleAt)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                const auto x = sampleAt (i);
                left[i] += static_cast<float> (x * toLeft);
                right[i] += static_cast<float> (x * toRight);
                phase += increment;
                phase = wrapped (phase);
                increment += incrementStep;
                toLeft += leftStep;
                toRight += rightStep;
                position += positionStep;
            }
        };
        if (twoTables)
        {
            const auto read = [&] (const std::optional<Wavetable::Copy>& table)
            { return table ? static_cast<double> (table->sample (position, phase)) : 0.0; };
            const auto copyOf = [copy] (const Wavetable* table)
            { return table != nullptr ? std::optional (table->getCopy (copy)) : std::nullopt; };
            const auto before = copyOf (fade.from.table), after = copyOf (fade.to.table);
            play (
                [&] (int i)
                {
                    const auto weight = fade.start + fadeStep * i;
                    return read (before) * (1.0 - weight) + read (after) * weight;
                });
        }
        else
        {
            const auto table = fade.to.table->getCopy (copy);
            play ([&] (int) { return static_cast<double> (table.sample (position, phase)); });
        }
    }
}

} // namespace synombie::dsp
