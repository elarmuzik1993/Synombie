#pragma once

#include <algorithm>

namespace synombie::dsp
{

/** One continuous setting on its way to a target: a straight line over a fixed number of samples,
    restarted whenever the target changes (AUDIO-THREAD.md R13). A log parameter glides its log.
    Real-time safe. */
struct LinearGlide
{
    double value = 0.0, target = 0.0, step = 0.0;
    int remaining = 0;

    /** Goes to `v` at once. */
    void jump (double v) noexcept
    {
        value = target = v;
        step = 0.0;
        remaining = 0;
    }

    /** Heads for `newTarget` over numSamples; the same target leaves a glide under way alone. */
    void aim (double newTarget, int numSamples) noexcept
    {
        if (! (newTarget < target || newTarget > target))
            return;
        target = newTarget;
        remaining = std::max (1, numSamples);
        step = (target - value) / remaining;
    }

    /** Moves numSamples along. */
    void advance (int numSamples) noexcept
    {
        if (remaining <= 0)
            return;
        if (numSamples >= remaining)
        {
            value = target;
            remaining = 0;
        }
        else
        {
            value += step * numSamples;
            remaining -= numSamples;
        }
    }
};

} // namespace synombie::dsp
