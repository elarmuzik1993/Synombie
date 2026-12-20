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
    own pitch (R24). The caller glides the settings (VoicePool, R13); a unison count change is
    not yet faded (R15). */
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

    /** Adds numSamples of the oscillator into left and right, every continuous setting moving
        linearly from `from` to `to` across them (R13); the unison count is `to`'s. Silent without
        a table. */
    void process (const Wavetable* table, const Settings& from, const Settings& to, float* left, float* right,
                  int numSamples) noexcept;

    /** The same, with settings that hold for the call. */
    void process (const Wavetable* table, const Settings& settings, float* left, float* right, int numSamples) noexcept
    {
        process (table, settings, settings, left, right, numSamples);
    }

private:
    struct UnisonVoice
    {
        double increment, toLeft, toRight;
    };
    [[nodiscard]] UnisonVoice voiceAt (const Settings& s, int voice, int voices) const noexcept;

    double sampleRate = 48000.0;
    double noteHertz = 440.0;
    std::array<double, maxUnison> phases {};
};

} // namespace synombie::dsp
