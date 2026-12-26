#pragma once

#include "synombie/dsp/RealTime.h"

namespace synombie::dsp
{

/** Gain with a linear ramp between targets, so parameter changes never click.

    Real-time safe: process() never allocates, locks or throws. Call prepare() before
    processing and again whenever the sample rate changes.
*/
class Gain
{
public:
    static constexpr float minimumDecibels = -100.0f; // at or below this, the gain is 0
    static constexpr double defaultRampSeconds = 0.02;

    void prepare (double sampleRate, double rampSeconds = defaultRampSeconds) noexcept;

    /** Jumps to the current target, ending any ramp. */
    void reset() noexcept;

    void setGainDecibels (float decibels) noexcept;
    void setGainLinear (float gain) noexcept;

    [[nodiscard]] float getTargetGain() const noexcept { return target; }
    [[nodiscard]] float getCurrentGain() const noexcept { return current; }
    [[nodiscard]] bool isRamping() const noexcept { return stepsRemaining > 0; }

    /** Processes numChannels non-interleaved channels of numSamples each, in place.
        Every channel gets the same gain curve. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept SYNOMBIE_NONBLOCKING;

    [[nodiscard]] static float decibelsToGain (float decibels) noexcept;

private:
    float current = 1.0f;
    float target = 1.0f;
    float rampStart = 1.0f; // gain when the current ramp began
    float step = 0.0f;
    int rampPosition = 0; // samples of the current ramp already processed
    int stepsRemaining = 0;
    int rampLengthSamples = 0;
};

} // namespace synombie::dsp
