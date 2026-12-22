#include "synombie/dsp/SignalPath.h"

#include <algorithm>

namespace synombie::dsp
{

void SignalPath::prepare (double sampleRate)
{
    pool.prepare (sampleRate);
    drive.prepare (sampleRate);
    delay.prepare (sampleRate);
    reverb.prepare (sampleRate);
}

void SignalPath::reset() noexcept
{
    pool.reset();
    drive.reset();
    delay.reset();
    reverb.reset();
}

void SignalPath::process (const VoiceSettings& voiceSettings, const EffectSettings& effects, float* left, float* right,
                          int numSamples) noexcept
{
    // One chunk of the voices at a time, so the drive follows the matrix as closely as they do.
    for (int start = 0; start < numSamples; start += VoicePool::maxChunk)
    {
        const auto n = std::min (VoicePool::maxChunk, numSamples - start);
        auto* l = left + start;
        auto* r = right + start;
        pool.process (voiceSettings, l, r, n);
        drive.process (effects.drive, pool.driveModulation(), l, r, n);
        delay.process (effects.delay, l, r, n);
        reverb.process (effects.reverb, l, r, n);
    }
}

} // namespace synombie::dsp
