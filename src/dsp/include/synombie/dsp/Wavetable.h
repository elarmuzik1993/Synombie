#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace synombie::dsp
{

namespace detail
{
inline constexpr int wavetableFrameSize = 2048;                         // samples, as the prototype's
inline constexpr int wavetableTopHarmonic = wavetableFrameSize / 2 - 1; // the most a frame can hold

/** The harmonics of the copy after one with `harmonics`: one more up to 16, then an eighth more. */
constexpr int nextCopyHarmonics (int harmonics) noexcept
{
    return std::min (wavetableTopHarmonic, harmonics + std::max (1, harmonics / 8));
}

inline constexpr int wavetableCopies = []
{
    int copies = 1;
    for (int h = 1; h < wavetableTopHarmonic; h = nextCopyHarmonics (h))
        ++copies;
    return copies;
}();

/** Harmonics kept in each copy: 1, 2, 3 ... 16, 18, 20 ... 1,023. */
inline constexpr std::array<int, wavetableCopies> copyHarmonics = []
{
    std::array<int, wavetableCopies> counts {};
    int h = 1;
    for (auto& count : counts)
    {
        count = h;
        h = nextCopyHarmonics (h);
    }
    return counts;
}();
} // namespace detail

/** One oscillator's wavetable and its band-limited copies (AUDIO-THREAD.md "Structures").

    Built whole off the audio thread (R20) and immutable after: every method the audio thread
    calls is const and noexcept. The copies are made by harmonic count, not for a sample rate
    (R23a): copy c keeps harmonics 1 to harmonicsIn (c), DC removed, so a note picks its copy from
    its phase increment alone (R24) and never filters or resamples. Each copy keeps at most an
    eighth more harmonics than the one before, so no note loses more than a ninth of those that
    fit (ENG-08). A copy with few harmonics is stored shorter, at least 16 samples per cycle of its
    top harmonic and 256 in all. */
class Wavetable
{
public:
    static constexpr int frameSize = detail::wavetableFrameSize;
    static constexpr int numCopies = detail::wavetableCopies;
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
    [[nodiscard]] static int harmonicsIn (int copy) noexcept
    {
        return detail::copyHarmonics[static_cast<std::size_t> (copy)];
    }

    /** One copy, looked up once and then read every sample. Borrows the table. */
    class Copy
    {
    public:
        /** One sample: `position` across the frames, clamped to 0 to 1, and `phase` within a cycle,
            which must be at least 0 and below 1. Both are interpolated linearly. */
        [[nodiscard]] float sample (double position, double phase) const noexcept
        {
            const auto at = std::clamp (position, 0.0, 1.0) * lastFrame;
            const auto lower = static_cast<int> (at);
            const auto* frame = first + static_cast<std::ptrdiff_t> (lower) * stride;
            const auto a = read (frame, phase);
            if (lower >= lastFrameIndex)
                return a;
            return a + (read (frame + stride, phase) - a) * static_cast<float> (at - static_cast<double> (lower));
        }

    private:
        friend class Wavetable;
        Copy (const float* samples, int length, int frames) noexcept
            : first (samples),
              stride (length + 1),
              lastFrameIndex (frames - 1),
              lastFrame (static_cast<double> (frames - 1)),
              cycle (static_cast<double> (length))
        {
        }

        [[nodiscard]] float read (const float* frame, double phase) const noexcept
        {
            const auto at = phase * cycle; // exact, as the length is a power of two: below the length
            const auto i = static_cast<int> (at);
            return frame[i] + (frame[i + 1] - frame[i]) * static_cast<float> (at - static_cast<double> (i));
        }

        const float* first;
        std::ptrdiff_t stride; // a frame and its guard sample
        int lastFrameIndex;
        double lastFrame, cycle;
    };

    [[nodiscard]] Copy getCopy (int copy) const noexcept;

    /** One sample of a copy, as Copy::sample gives it; a phase outside 0 to 1 is wrapped. */
    [[nodiscard]] float sample (int copy, double position, double phase) const noexcept;

    /** Samples per frame in a copy, and one stored frame (its guard sample excluded): for tests. */
    [[nodiscard]] int copyLength (int copy) const noexcept;
    [[nodiscard]] std::span<const float> frame (int copy, int frameIndex) const noexcept;

private:
    int numFrames = 1;
    std::array<std::size_t, numCopies> offsets {}; // where each copy starts in `data`
    std::vector<float> data; // per copy, per frame: copyLength samples and a guard (the first again)
};

} // namespace synombie::dsp
