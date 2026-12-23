#include "synombie/dsp/Wavetable.h"

#include "synombie/dsp/Fft.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>

namespace synombie::dsp
{

int Wavetable::copyLength (int copy) const noexcept
{
    const auto wanted = static_cast<unsigned> (std::clamp (16 * harmonicsIn (copy), 256, frameSize));
    return static_cast<int> (std::bit_ceil (wanted)); // a power of two, for the FFT
}

Wavetable::Wavetable (std::span<const float> frames, int frameCount)
    : numFrames (std::max (1, frameCount))
{
    std::size_t total = 0;
    for (int c = 0; c < numCopies; ++c)
    {
        offsets[static_cast<std::size_t> (c)] = total;
        total += static_cast<std::size_t> (numFrames) * static_cast<std::size_t> (copyLength (c) + 1);
    }
    data.assign (total, 0.0f);

    std::vector<std::complex<double>> spectrum, copy;
    for (int f = 0; f < numFrames; ++f)
    {
        spectrum.assign (frameSize, {});
        for (std::size_t n = 0; n < static_cast<std::size_t> (frameSize); ++n)
        {
            const auto i = static_cast<std::size_t> (f) * frameSize + n;
            spectrum[n] = i < frames.size() ? static_cast<double> (frames[i]) : 0.0;
        }
        fft (spectrum, false);

        for (int c = 0; c < numCopies; ++c)
        {
            // Harmonics 1 to harmonicsIn (c), DC dropped, as the prototype's bandlimit(); one inverse FFT at
            // the copy's own length, scaled to keep the amplitude.
            const auto length = static_cast<std::size_t> (copyLength (c));
            const auto keep = static_cast<std::size_t> (harmonicsIn (c));
            const auto scale = 1.0 / static_cast<double> (frameSize);
            copy.assign (length, {});
            for (std::size_t k = 1; k <= keep; ++k)
            {
                copy[k] = spectrum[k] * scale;
                copy[length - k] = spectrum[frameSize - k] * scale;
            }
            fft (copy, true);

            auto* out =
                data.data() + offsets[static_cast<std::size_t> (c)] + static_cast<std::size_t> (f) * (length + 1);
            for (std::size_t n = 0; n < length; ++n)
                out[n] = static_cast<float> (copy[n].real());
            out[length] = out[0]; // guard: interpolation reads one past the end
        }
    }
}

int Wavetable::copyFor (double increment) noexcept
{
    if (! (increment > 0.0))
        return numCopies - 1;
    const auto allowed = topFraction / increment; // harmonics that stay under the limit
    const auto& counts = detail::copyHarmonics;
    const auto above = std::upper_bound (counts.begin(), counts.end(), allowed,
                                         [] (double fit, int count) { return fit < static_cast<double> (count); });
    return std::max (0, static_cast<int> (above - counts.begin()) - 1);
}

std::span<const float> Wavetable::frame (int copy, int frameIndex) const noexcept
{
    copy = std::clamp (copy, 0, numCopies - 1);
    frameIndex = std::clamp (frameIndex, 0, numFrames - 1);
    const auto length = static_cast<std::size_t> (copyLength (copy));
    return { data.data() + offsets[static_cast<std::size_t> (copy)]
                 + static_cast<std::size_t> (frameIndex) * (length + 1),
             length };
}

float Wavetable::read (int copy, int frameIndex, double phase) const noexcept
{
    const auto samples = frame (copy, frameIndex);
    const auto at = phase * static_cast<double> (samples.size());
    const auto i = static_cast<std::size_t> (at);
    const auto fraction = static_cast<float> (at - static_cast<double> (i));
    const auto* p = samples.data() + std::min (i, samples.size() - 1);
    return p[0] + (p[1] - p[0]) * fraction; // p[1] is at most the guard sample
}

float Wavetable::sample (int copy, double position, double phase) const noexcept
{
    phase -= std::floor (phase);
    if (! (phase >= 0.0 && phase < 1.0))
        phase = 0.0;

    const auto at = std::clamp (position, 0.0, 1.0) * static_cast<double> (numFrames - 1);
    const auto lower = static_cast<int> (at);
    const auto fraction = static_cast<float> (at - static_cast<double> (lower));
    const auto a = read (copy, lower, phase);
    if (lower + 1 >= numFrames)
        return a;
    return a + (read (copy, lower + 1, phase) - a) * fraction;
}

} // namespace synombie::dsp
