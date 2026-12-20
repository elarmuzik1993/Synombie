#pragma once

// Private to synombie_dsp: an in-place radix-2 FFT for building wavetables off the audio thread.
// Not real-time code: callers allocate the buffer.

#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

namespace synombie::dsp::detail
{

/** Transforms `x` in place; its size must be a power of two. Forward: X[k] = sum x[n] e^(-2 pi i kn/N).
    Inverse: the same with +i, without the 1/N scale. */
inline void fft (std::vector<std::complex<double>>& x, bool inverse)
{
    const auto n = x.size();
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        auto bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (x[i], x[j]);
    }

    for (std::size_t length = 2; length <= n; length <<= 1)
    {
        const auto angle = (inverse ? 2.0 : -2.0) * std::numbers::pi / static_cast<double> (length);
        const std::complex<double> step (std::cos (angle), std::sin (angle));
        for (std::size_t start = 0; start < n; start += length)
        {
            std::complex<double> w (1.0, 0.0);
            for (std::size_t k = 0; k < length / 2; ++k)
            {
                const auto even = x[start + k];
                const auto odd = x[start + k + length / 2] * w;
                x[start + k] = even + odd;
                x[start + k + length / 2] = even - odd;
                w *= step;
            }
        }
    }
}

} // namespace synombie::dsp::detail
