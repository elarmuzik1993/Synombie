#pragma once

#include "synombie/dsp/RealTime.h"

namespace synombie::dsp
{

/** The last stage (RDD ENG-16): keeps the output under the ceiling, so a loud patch or a big chord
    gets quieter instead of clipping in the host.

    Below the ceiling it passes the signal bit for bit. Above, both channels are turned down
    together, at once and with no look-ahead (R38: zero latency). The gain holds for half a cycle of the
    lowest note before it lets go, so it does not follow a bass's own wave, which would distort it.
    A sample that is not finite becomes 0 (R36). Real-time safe. */
class Limiter
{
public:
    static constexpr float ceiling = 0.966f; // -0.3 dBFS

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** One or two channels; `right` may be null. */
    void process (float* left, float* right, int numSamples) noexcept SYNOMBIE_NONBLOCKING;

private:
    float envelope = 0.0f; // the level the gain is set for
    float release = 0.9999f;
    int holdSamples = 1200, held = 0;
};

} // namespace synombie::dsp
