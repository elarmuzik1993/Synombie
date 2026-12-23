#pragma once

#include "synombie/dsp/LinearGlide.h"
#include "synombie/dsp/RealTime.h"

#include <array>
#include <cstddef>
#include <vector>

namespace synombie::dsp
{

/** The delay knobs (RDD ENG-06), as the engine hands them over once per block. */
struct DelaySettings
{
    double timeMs = 375.0;  // fx.delay_ms, 1 to maxDelayMs
    double feedback = 0.35; // fx.delay_feedback, 0 to maxDelayFeedback
    double mix = 0.0;       // fx.delay_mix, 0 (off) to 1
};

inline constexpr double maxDelayMs = 2000.0, maxDelayFeedback = 0.95;

/** The prototype's stereo feedback delay: each channel repeats itself, the dry signal ducked by
    half the mix. The time is a whole number of samples at rest. At mix 0 the output is the input,
    bit for bit, but the line keeps listening, so turning the mix up brings in what was just played.

    Mix and feedback glide over 20 ms, the time in octaves (R13), read between samples while it
    moves. prepare() allocates the longest line (R30); the rest is real-time safe. */
class Delay
{
public:
    void prepare (double sampleRate);

    /** Clears the line; the next process() takes its settings at once. */
    void reset() noexcept;

    void process (const DelaySettings& settings, float* left, float* right,
                  int numSamples) noexcept SYNOMBIE_NONBLOCKING;

private:
    std::array<std::vector<float>, 2> lines;
    std::size_t writeAt = 0;
    LinearGlide octaves, feedback, mix; // octaves: log2 of the time in samples
    double sampleRate = 48000.0;
    int glideSamples = 960;
    bool started = false;
};

} // namespace synombie::dsp
