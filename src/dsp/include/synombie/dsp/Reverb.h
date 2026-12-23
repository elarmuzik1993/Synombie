#pragma once

#include "synombie/dsp/LinearGlide.h"
#include "synombie/dsp/RealTime.h"

#include <array>
#include <cstddef>
#include <vector>

namespace synombie::dsp
{

/** The reverb knobs (RDD ENG-15), as the engine hands them over once per block. */
struct ReverbSettings
{
    double decayMs = 2000.0; // fx.reverb_decay_ms: the time to fall 60 dB
    double size = 0.5;       // fx.reverb_size, 0 to 1: half to twice the room's lengths
    double damping = 0.3;    // fx.reverb_damping, 0 to 1: how much faster the highs die
    double mix = 0.0;        // fx.reverb_mix, 0 (off) to 1
};

/** Surge XT's Reverb 2 (sst-effects, NOTICE): four diffusers into a loop of four blocks, each two
    all-passes, a high and a low damper and a slowly modulated delay whose taps make the two sides.
    The dampers take their share on every round, so a long decay in a small room falls sooner than
    asked, by a quarter at 6 s. Its diffusion, modulation and low damping stay at Surge's defaults.

    Mixed as the delay is, the dry signal ducked by half the mix. At mix 0 the output is the input,
    bit for bit, but the room keeps listening, so turning the mix up brings in what was just played.

    Knobs glide over 20 ms (R13), the size over 200 ms, since its walls move: the original jumps.
    prepare() allocates the largest room (R30); the rest is real-time safe. */
class Reverb
{
public:
    static constexpr double preDelayMs = 20.0;

    void prepare (double sampleRate);

    /** Clears the room; the next process() takes its settings at once. */
    void reset() noexcept;

    /** How long the room takes to fall 60 dB: the decay asked for, or the ring of its all-passes,
        which no decay shortens (about 0.6, 1.2 and 2.3 s at size 0, 0.5 and 1). */
    [[nodiscard]] static double ringMs (const ReverbSettings& settings) noexcept;

    void process (const ReverbSettings& settings, float* left, float* right,
                  int numSamples) noexcept SYNOMBIE_NONBLOCKING;

private:
    /** A delay line whose length moves with the room's size. */
    struct Line
    {
        std::vector<float> data; // a power of two long
        std::size_t mask = 0;
        double from = 1.0, to = 1.0; // the length in samples, before and after a change of size

        void prepare (double longest);
        [[nodiscard]] double length (double through) const noexcept { return from + (to - from) * through; }
        [[nodiscard]] float whole (std::size_t now, double back) const noexcept;
        [[nodiscard]] float between (std::size_t now, double back) const noexcept;
    };
    struct Tap
    {
        double from = 1.0, to = 1.0;
        [[nodiscard]] double length (double through) const noexcept { return from + (to - from) * through; }
    };
    struct Block
    {
        std::array<Line, 2> allPasses;
        Line delay;
        Tap left, right;
        float high = 0.0f, low = 0.0f; // the dampers' states
    };

    void aimLengths (double scale) noexcept;
    [[nodiscard]] static float allPass (Line& line, std::size_t now, double moved, bool moving, float in,
                                        float coefficient) noexcept;

    double sampleRate = 48000.0;
    Line preDelay;
    std::array<Line, 4> diffusers;
    std::array<Block, 4> blocks;
    std::size_t now = 0;
    float loop = 0.0f; // what goes round
    double sine = 0.0, cosine = 1.0, turnSine = 0.0, turnCosine = 1.0;
    float lowPole = 0.0f;
    LinearGlide decay, highPole, mix, moved; // moved: 0 to 1 through a change of size
    double sizeTarget = 0.5;
    int glideSamples = 960, sizeSamples = 9600;
    bool started = false;
};

} // namespace synombie::dsp
