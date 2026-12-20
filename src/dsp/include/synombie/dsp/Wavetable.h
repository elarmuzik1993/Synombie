#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace synombie::dsp
{

/** One oscillator's wavetable and its band-limited copies (AUDIO-THREAD.md "Structures").

    Built whole off the audio thread (R20) and immutable after: every method the audio thread
    calls is const and noexcept. The copies are made by harmonic count, not for a sample rate
    (R23a): copy c keeps harmonics 1 to 2^c, DC removed, so a note picks its copy from its phase
    increment alone (R24) and never filters or resamples. A copy with few harmonics is stored
    shorter, at least 16 samples per cycle of its top harmonic and 256 in all. */
class Wavetable
{
public:
    static constexpr int frameSize = 2048;      // samples per source frame, as the prototype's
    static constexpr int numCopies = 11;        // 1, 2, 4 ... 1,024 harmonics
    static constexpr double topFraction = 0.45; // highest harmonic, as a fraction of the sample rate

    /** Builds the table from `frames`, numFrames frames of frameSize samples one after another.
        Allocates. A frame count below 1 gives one silent frame; extra or missing samples are
        ignored or silent. */
    Wavetable (std::span<const float> frames, int numFrames);

    [[nodiscard]] int getNumFrames() const noexcept { return numFrames; }

    /** The copy to play at `increment` cycles per sample: the most harmonics that stay at or
        below topFraction of the sample rate, and at least the fundamental. */
    [[nodiscard]] static int copyFor (double increment) noexcept;

    /** Harmonics kept in a copy. */
    [[nodiscard]] static int harmonicsIn (int copy) noexcept { return 1 << copy; }

    /** One sample of a copy: `position` 0 to 1 across the frames, `phase` 0 to 1 within a cycle,
        both interpolated linearly. Out-of-range arguments are clamped or wrapped. */
    [[nodiscard]] float sample (int copy, double position, double phase) const noexcept;

    /** Samples per frame in a copy, and one stored frame (its guard sample excluded): for tests. */
    [[nodiscard]] int copyLength (int copy) const noexcept;
    [[nodiscard]] std::span<const float> frame (int copy, int frameIndex) const noexcept;

private:
    [[nodiscard]] float read (int copy, int frameIndex, double phase) const noexcept;

    int numFrames = 1;
    std::array<std::size_t, numCopies> offsets {}; // where each copy starts in `data`
    std::vector<float> data; // per copy, per frame: copyLength samples and a guard (the first again)
};

} // namespace synombie::dsp
