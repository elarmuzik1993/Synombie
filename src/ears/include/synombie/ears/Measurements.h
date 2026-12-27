#pragma once

#include <optional>
#include <span>
#include <string>

namespace synombie::ears
{

/** What a rendered note sounds like, in numbers (RDD EAR-01, TDD "AI ears"). */
struct Measurements
{
    bool silent = false; // nothing audible: only `summary` means anything

    double peakDbfs = 0.0;
    double rmsDb = 0.0; // over the held part, its first 0.3 s left out
    bool clipping = false;

    double centroidHz = 0.0; // brightness: spectral centroid, median over the loud frames
    double rolloff85Hz = 0.0;
    double lowEndDb = 0.0;  // below 150 Hz, as a share of the whole held note: 0 dB is all of it
    double highEndDb = 0.0; // from 800 Hz up, likewise: on a bass, its roar
    double noisiness = 0.0; // spectral flatness: 0 tonal, 1 noise

    double attackMs = 0.0;         // onset (-60 dB of the peak) to 90 % of the peak
    double releaseMs = 0.0;        // note-off to 40 dB below the level there
    bool releaseTruncated = false; // the render ended first: the release is at least releaseMs

    double stereoWidth = 0.0; // RMS of the side over RMS of the mid: 0 mono

    double brightnessMovement = 0.0; // spread over mean, while held
    double levelMovement = 0.0;
    std::optional<double> movementRateHz;     // none when it is static
    std::optional<double> pitchHz;            // none when it has no clear pitch
    std::optional<double> pitchMovementCents; // vibrato, each way; 0 still, none when it cannot be told (EAR-05)
    std::optional<double> pitchMovementHz;    // its rate; none unless the pitch moves

    std::string summary; // one line, for example "dark (centroid 443 Hz), fast attack (10 ms), ..."
};

/** Two channels of the same length. */
struct StereoView
{
    std::span<const float> left, right;
};

/** Measures a note held for `holdSeconds` from the first sample, then released: a port of the
    prototype's analyze(). `timing` is the same note without its LFO routes, for the attack and
    release, because an LFO on the cutoff or level reads as a slow attack (EAR-02); by default
    the sound itself. Allocates: any thread but the audio thread. */
Measurements measure (StereoView sound, double holdSeconds, double sampleRate, StereoView timing = {});

} // namespace synombie::ears
