#pragma once

#include "synombie/dsp/LinearGlide.h"
#include "synombie/dsp/RealTime.h"

namespace synombie::dsp
{

/** The drive knobs (RDD ENG-06), as the engine hands them over once per block. */
struct DriveSettings
{
    double amount = 0.0; // fx.drive, 0 to 1
    double mix = 1.0;    // fx.drive_mix, 0 (dry) to 1
};

/** The prototype's distortion, on the sum of the voices: tanh (g x) / tanh (g) with g = 1 + 20 amount,
    mixed with the dry signal.

    At amount 0 it is off, bit for bit. Just above 0 the curve already bends (g is 1, not 0), so
    going on or off crossfades over 5 ms (R15). With a route on the amount it stays on while the
    modulation passes through 0, as the prototype does. Amount and mix glide over 20 ms (R13).
    Real-time safe. */
class Drive
{
public:
    void prepare (double sampleRate) noexcept;

    /** The next process() takes its settings at once, with no glide or fade. */
    void reset() noexcept;

    /** What modulation adds to the amount at the start and end of a call; `routed` when a route
        reaches it, whatever it adds now. */
    struct Modulation
    {
        double from = 0.0, to = 0.0;
        bool routed = false;
    };

    void process (const DriveSettings& settings, const Modulation& modulation, float* left, float* right,
                  int numSamples) noexcept SYNOMBIE_NONBLOCKING;

private:
    LinearGlide amount, mix, on;
    int glideSamples = 960, fadeSamples = 240;
    bool started = false;
};

} // namespace synombie::dsp
