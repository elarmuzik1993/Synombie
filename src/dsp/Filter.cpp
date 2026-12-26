#include "synombie/dsp/Filter.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace synombie::dsp
{

double filterQ (FilterMode mode, double resonance) noexcept
{
    return 0.707 + std::clamp (resonance, 0.0, 1.0) * (mode == FilterMode::lp24 ? 8.0 : 14.0);
}

SvfGains SvfGains::make (double cutoffHz, double q, double sampleRate) noexcept
{
    const auto fc = std::clamp (cutoffHz, 1.0, 0.45 * sampleRate); // the prototype's min(fc, 0.45 sr)
    return { std::tan (std::numbers::pi * fc / sampleRate), 1.0 / std::max (q, 0.01) };
}

SvfCoefficients SvfGains::coefficients() const noexcept
{
    SvfCoefficients c;
    c.k = k;
    c.a1 = 1.0 / (1.0 + g * (g + k));
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
    return c;
}

SvfCoefficients SvfCoefficients::make (double cutoffHz, double q, double sampleRate) noexcept
{
    return SvfGains::make (cutoffHz, q, sampleRate).coefficients();
}

void FilterControl::prepare (double rate) noexcept
{
    sampleRate = rate > 0.0 ? rate : 48000.0;
    fadeSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.005)));
    glideSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.02)));
    reset();
}

void FilterControl::aim (const FilterSettings& s) noexcept
{
    const auto mode = s.enabled ? s.type : FilterMode::off;
    const auto targetOctaves = std::log2 (std::clamp (s.cutoffHz, minCutoffHz, maxCutoffHz));
    const auto targetQ = filterQ (s.type, s.resonance);
    qRange = filterQ (s.type, 1.0) - filterQ (s.type, 0.0);

    if (! started)
    {
        octaves.jump (targetOctaves);
        q.jump (targetQ);
        from = to = mode;
        fadeRemaining = 0;
        started = true;
        return;
    }

    octaves.aim (targetOctaves, glideSamples);
    q.aim (targetQ, glideSamples);
    if (mode != to && fadeRemaining == 0) // a change during a fade waits for its end: no fade is cut short
    {
        from = to;
        to = mode;
        fadeRemaining = fadeSamples;
    }
}

void FilterControl::plan (Plan& out, int numSamples) noexcept
{
    out.from = from;
    out.to = to;
    out.start = { octaves.value, q.value };
    const auto n = std::clamp (numSamples, 0, maxChunk);
    for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
    {
        out.coefficients[i] = SvfCoefficients::make (std::exp2 (octaves.value), q.value, sampleRate);
        octaves.advance (1);
        q.advance (1);
        if (fadeRemaining > 0)
        {
            out.toWeight[i] = 1.0f - static_cast<float> (fadeRemaining) / static_cast<float> (fadeSamples);
            --fadeRemaining;
        }
        else
            out.toWeight[i] = 1.0f;
    }
    out.end = { octaves.value, q.value };
    if (fadeRemaining == 0)
        from = to;
}

SvfGains FilterControl::modulated (const Plan::Point& point, double octaveOffset, double resonanceOffset) const noexcept
{
    const auto lowest = std::log2 (minCutoffHz), highest = std::log2 (maxCutoffHz);
    const auto fc = std::exp2 (std::clamp (point.octaves + octaveOffset, lowest, highest));
    // A Q still gliding from a mode with a wider range may start above this mode's.
    const auto lowestQ = filterQ (to, 0.0);
    const auto highestQ = std::max (point.q, lowestQ + qRange);
    return SvfGains::make (fc, std::clamp (point.q + resonanceOffset * qRange, lowestQ, highestQ), sampleRate);
}

void FilterControl::planVoice (Plan& out, const Plan& shared, const SvfGains& a, const SvfGains& b,
                               int numSamples) noexcept
{
    out.from = shared.from;
    out.to = shared.to;
    out.toWeight = shared.toWeight;
    const auto n = std::clamp (numSamples, 1, maxChunk);
    const auto gStep = (b.g - a.g) / n, kStep = (b.k - a.k) / n;
    for (int i = 0; i < n; ++i)
        out.coefficients[static_cast<std::size_t> (i)] = SvfGains { a.g + gStep * i, a.k + kStep * i }.coefficients();
}

void VoiceFilter::reset() noexcept
{
    stages = {};
}

namespace
{
struct Outputs
{
    double low, band, high;
};

// One sample of a trapezoidal state-variable filter (Simper, "Linear trapezoidal integrated SVF").
inline Outputs tick (double& ic1, double& ic2, double x, const SvfCoefficients& c) noexcept
{
    const auto v3 = x - ic2;
    const auto v1 = c.a1 * ic1 + c.a2 * v3;
    const auto v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
    ic1 = 2.0 * v1 - ic1;
    ic2 = 2.0 * v2 - ic2;
    return { v2, v1, x - c.k * v1 - v2 };
}

inline double select (FilterMode mode, double x, const Outputs& first, double secondLow, double k) noexcept
{
    switch (mode)
    {
        case FilterMode::off:
            return x;
        case FilterMode::lp12:
            return first.low;
        case FilterMode::lp24:
            return secondLow;
        case FilterMode::hp12:
            return first.high;
        case FilterMode::bp12:
            return k * first.band; // the prototype's band-pass: 0 dB at its peak
    }
    return x;
}
} // namespace

void VoiceFilter::process (float* left, float* right, int numSamples, const FilterControl::Plan& plan) noexcept
{
    const auto n = static_cast<std::size_t> (std::clamp (numSamples, 0, FilterControl::maxChunk));
    float* channels[] = { left, right };
    for (std::size_t ch = 0; ch < 2; ++ch)
    {
        auto& s1 = stages[ch][0];
        auto& s2 = stages[ch][1];
        auto* x = channels[ch];
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto& c = plan.coefficients[i];
            const auto in = static_cast<double> (x[i]);
            const auto first = tick (s1.ic1, s1.ic2, in, c);
            const auto second = tick (s2.ic1, s2.ic2, first.low, c);
            const auto y = select (plan.to, in, first, second.low, c.k);
            if (plan.from == plan.to)
                x[i] = static_cast<float> (y);
            else
            {
                const auto w = static_cast<double> (plan.toWeight[i]);
                x[i] = static_cast<float> (y * w + select (plan.from, in, first, second.low, c.k) * (1.0 - w));
            }
        }
    }
}

} // namespace synombie::dsp
