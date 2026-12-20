#pragma once

#include "synombie/dsp/Wavetable.h"

#include <array>
#include <cstdint>

namespace synombie::dsp
{

/** One wavetable oscillator of one note (RDD ENG-01): tune, level, wavetable position and up to
    16 unison voices with detune and stereo spread, as the prototype's render() plays them.

    Real-time safe: start() and process() never allocate, lock or throw; the table is borrowed,
    not owned (R21: its producer frees it). Each unison voice picks the band-limited copy for its
    own pitch (R24). Settings hold for one call; knob smoothing (R13) and the click-free unison
    change (R15) come with the voice that owns the oscillator. */
class WavetableOscillator
{
public:
    static constexpr int maxUnison = 16;

    struct Settings
    {
        int semitones = 0;               // osc.semitones, -36 to 36
        double fineCents = 0.0;          // osc.fine, -100 to 100
        int unisonVoices = 1;            // osc.unison_voices, clamped to 1 to maxUnison
        double unisonDetuneCents = 20.0; // osc.unison_detune: the outer voices' detune
        double stereoSpread = 0.8;       // osc.stereo_spread, 0 to 1
        double level = 0.7;              // osc.level, 0 to 1
        double position = 0.0;           // osc.wt_pos, 0 to 1 across the frames
    };

    void prepare (double sampleRate) noexcept;

    /** Starts a note at `hertz`. Each unison voice starts at its own phase, from `seed`, so the
        same seed gives the same samples (R37). */
    void start (double hertz, std::uint32_t seed) noexcept;

    /** Adds numSamples of the oscillator into left and right. Silent without a table. */
    void process (const Wavetable* table, const Settings& settings, float* left, float* right, int numSamples) noexcept;

private:
    double sampleRate = 48000.0;
    double noteHertz = 440.0;
    std::array<double, maxUnison> phases {};
};

} // namespace synombie::dsp
