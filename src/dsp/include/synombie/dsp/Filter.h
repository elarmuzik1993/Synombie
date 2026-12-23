#pragma once

#include "synombie/dsp/LinearGlide.h"
#include "synombie/dsp/RealTime.h"

#include <array>

namespace synombie::dsp
{

/** The filter modes of `filter.type`, plus `off` for `filter.enabled` false. */
enum class FilterMode
{
    off,
    lp12,
    lp24,
    hp12,
    bp12
};

/** The filter knobs (RDD ENG-02), as the engine hands them over once per block. */
struct FilterSettings
{
    bool enabled = true;
    FilterMode type = FilterMode::lp24;
    double cutoffHz = 8000.0; // 20 Hz to 20 kHz, held at 0.45 of the sample rate
    double resonance = 0.2;   // 0 to 1
};

/** The cutoff knob's ends: modulation stops there too, as the prototype's norm_array() does. */
inline constexpr double minCutoffHz = 20.0, maxCutoffHz = 20000.0;

/** The prototype's Q: 0.707 + resonance * 8 for lp24 (two stages), * 14 for the rest. */
[[nodiscard]] double filterQ (FilterMode mode, double resonance) noexcept;

/** One sample's coefficients of a state-variable filter (Simper's trapezoidal form). With the same
    cutoff and Q its low-pass, high-pass and band-pass outputs are the prototype's RBJ biquads (both
    are the bilinear transform prewarped at the cutoff), but it stays stable and click-free when
    the coefficients change every sample, as a gliding or modulated cutoff needs (R13, ENG-07). */
struct SvfCoefficients
{
    double a1 = 1.0, a2 = 0.0, a3 = 0.0, k = 1.4142135623730951;

    [[nodiscard]] static SvfCoefficients make (double cutoffHz, double q, double sampleRate) noexcept;
};

/** A cutoff and Q as the filter's two gains: g = tan (pi fc / sr) and k = 1 / Q. Any pair between
    two valid ones is a valid filter, so a modulated voice moves in a line from one to the next. */
struct SvfGains
{
    double g = 0.0, k = 1.4142135623730951;

    [[nodiscard]] static SvfGains make (double cutoffHz, double q, double sampleRate) noexcept;
    [[nodiscard]] SvfCoefficients coefficients() const noexcept;
};

/** The pool's side of the filter: glides the cutoff (in octaves) and Q over 20 ms, per sample,
    and fades a mode change over 5 ms (R13, R15), so every voice filters a chunk from one plan. */
class FilterControl
{
public:
    static constexpr int maxChunk = 32;

    /** Per-sample coefficients, and the two modes heard: `to` weighted by toWeight, `from` by the
        rest. */
    struct Plan
    {
        std::array<SvfCoefficients, maxChunk> coefficients {};
        std::array<float, maxChunk> toWeight {};
        FilterMode from = FilterMode::off, to = FilterMode::off;

        /** The unmodulated cutoff and Q at the chunk's first sample and just after its last. */
        struct Point
        {
            double octaves = 0.0, q = 0.707;
        };
        Point start, end;
    };

    void prepare (double sampleRate) noexcept;

    /** The next aim() applies at once, with no glide or fade. */
    void reset() noexcept { started = false; }

    /** The block's targets. */
    void aim (const FilterSettings& settings) noexcept;

    /** The plan for the next numSamples (at most maxChunk), moving the glides and fade on. */
    void plan (Plan& out, int numSamples) noexcept;

    /** The gains at a plan's point with a voice's modulation added: octaves of cutoff and 0 to 1
        units of resonance, held inside the knobs' ranges. */
    [[nodiscard]] SvfGains modulated (const Plan::Point& point, double octaveOffset,
                                      double resonanceOffset) const noexcept;

    /** A modulated voice's own plan: the shared one's modes and fade, its gains moving in a line
        from `a` to `b` across numSamples. */
    static void planVoice (Plan& out, const Plan& shared, const SvfGains& a, const SvfGains& b,
                           int numSamples) noexcept;

private:
    LinearGlide octaves, q;
    double qRange = 8.0; // how far the resonance knob moves Q in this mode
    FilterMode from = FilterMode::off, to = FilterMode::off;
    int fadeRemaining = 0, fadeSamples = 240, glideSamples = 960;
    double sampleRate = 48000.0;
    bool started = false;
};

/** One voice's filter, stereo: two state-variable stages a channel, the second for lp24. Both run
    in every mode, so a mode change crossfades between outputs of a filter already settled.
    Real-time safe. */
class VoiceFilter
{
public:
    void reset() noexcept;

    /** Filters numSamples of left and right in place, by the plan's first numSamples samples. */
    void process (float* left, float* right, int numSamples,
                  const FilterControl::Plan& plan) noexcept SYNOMBIE_NONBLOCKING;

private:
    struct Stage
    {
        double ic1 = 0.0, ic2 = 0.0;
    };

    std::array<std::array<Stage, 2>, 2> stages {}; // [channel][stage]
};

} // namespace synombie::dsp
