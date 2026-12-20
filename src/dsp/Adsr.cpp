#include "synombie/dsp/Adsr.h"

#include <algorithm>
#include <cmath>

namespace synombie::dsp
{

namespace
{
// The prototype's lengths: max(1, int(ms * sr / 1000)) samples.
double samplesFor (double ms, double sampleRate) noexcept
{
    return std::max (1.0, std::floor (std::max (0.0, ms) * sampleRate / 1000.0));
}
} // namespace

Adsr::Coefficients Adsr::coefficients (const Params& p, double sampleRate) noexcept
{
    Coefficients c;
    c.attackStep = 1.0 / samplesFor (p.attackMs, sampleRate);
    c.decayFactor = std::exp (-5.0 / samplesFor (p.decayMs, sampleRate));
    c.sustain = std::clamp (p.sustain, 0.0, 1.0);
    c.releaseFactor = std::exp (-6.9 / samplesFor (p.releaseMs, sampleRate));
    return c;
}

void Adsr::noteOn() noexcept
{
    stage = Stage::attack;
}

void Adsr::noteOff() noexcept
{
    if (stage != Stage::idle)
        stage = Stage::release;
}

void Adsr::reset() noexcept
{
    stage = Stage::idle;
    level = 0.0;
}

float Adsr::next (const Coefficients& c) noexcept
{
    const auto out = static_cast<float> (level);
    switch (stage)
    {
        case Stage::idle:
            return 0.0f;
        case Stage::attack:
            level += c.attackStep;
            if (level >= 1.0 - 1.0e-9) // a sum of 1/a steps can land a hair short of 1
            {
                level = 1.0;
                stage = Stage::decay;
            }
            break;
        case Stage::decay:
            level = c.sustain + (level - c.sustain) * c.decayFactor;
            break;
        case Stage::release:
            level *= c.releaseFactor;
            if (level < silence)
            {
                level = 0.0;
                stage = Stage::idle;
            }
            break;
    }
    return out;
}

} // namespace synombie::dsp
