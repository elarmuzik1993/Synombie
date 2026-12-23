// The wavetable's band-limited copies (R23a, R24): each copy keeps harmonics 1 to its count, no DC, and a
// note picks its copy from its phase increment alone.
#include "synombie/dsp/Wavetable.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

using synombie::dsp::Wavetable;

namespace
{
constexpr double tau = 2.0 * std::numbers::pi;

// A saw frame: every harmonic, falling as 1/k.
std::vector<float> sawFrames (int numFrames)
{
    std::vector<float> x (static_cast<std::size_t> (numFrames * Wavetable::frameSize));
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const auto n = static_cast<int> (i % static_cast<std::size_t> (Wavetable::frameSize));
        x[i] = 2.0f * static_cast<float> (n) / static_cast<float> (Wavetable::frameSize) - 1.0f;
    }
    return x;
}

// The magnitude of harmonic k in one stored frame, by a plain DFT.
double harmonic (std::span<const float> frame, int k)
{
    std::complex<double> sum;
    const auto n = static_cast<double> (frame.size());
    for (std::size_t i = 0; i < frame.size(); ++i)
        sum += static_cast<double> (frame[i]) * std::polar (1.0, -tau * k * static_cast<double> (i) / n);
    return std::abs (sum) * 2.0 / n;
}

double mean (std::span<const float> frame)
{
    double s = 0.0;
    for (auto v : frame)
        s += static_cast<double> (v);
    return s / static_cast<double> (frame.size());
}
} // namespace

TEST_CASE ("a note picks the copy whose top harmonic stays under 0.45 of the rate", "[dsp][wavetable]")
{
    // 0.45 / increment harmonics fit: 1 at 0.45 of the rate, every one the frame has well below.
    CHECK (Wavetable::copyFor (0.45) == 0);
    CHECK (Wavetable::copyFor (0.3) == 0);
    CHECK (Wavetable::copyFor (0.225) == 1);
    CHECK (Wavetable::copyFor (0.2) == 1);
    CHECK (Wavetable::harmonicsIn (Wavetable::copyFor (440.0 / 48000.0)) == 46); // 49 fit
    CHECK (Wavetable::copyFor (1e-6) == Wavetable::numCopies - 1);
    CHECK (Wavetable::copyFor (0.0) == Wavetable::numCopies - 1);
    CHECK (Wavetable::copyFor (0.9) == 0); // above Nyquist still plays the fundamental

    for (int c = 0; c < Wavetable::numCopies; ++c)
    {
        const double highest = 0.45 / Wavetable::harmonicsIn (c);
        CHECK (Wavetable::copyFor (highest * (1.0 - 1e-9)) == c);
    }
}

TEST_CASE ("no note loses more than a ninth of the harmonics that fit (ENG-08)", "[dsp][wavetable]")
{
    for (int fit = 1; fit < Wavetable::frameSize / 2; ++fit)
    {
        const auto kept = Wavetable::harmonicsIn (Wavetable::copyFor (0.45 / (fit + 0.5)));
        CAPTURE (fit, kept);
        CHECK (kept <= fit);
        CHECK (9 * kept >= 8 * fit);
    }
}

TEST_CASE ("each copy keeps its harmonics and none above", "[dsp][wavetable]")
{
    const auto frames = sawFrames (1);
    const Wavetable table (frames, 1);

    for (int c : { 0, 3, 20, Wavetable::copyFor (0.45 / 260.0) })
    {
        CAPTURE (c);
        const auto f = table.frame (c, 0);
        REQUIRE (static_cast<int> (f.size()) == table.copyLength (c));
        CHECK_THAT (mean (f), Catch::Matchers::WithinAbs (0.0, 1e-6));

        // The sampled saw's harmonics: 2 / (N sin(pi k / N)), near 2 / (pi k) for small k.
        const int top = Wavetable::harmonicsIn (c);
        constexpr double n = Wavetable::frameSize;
        for (int k : { 1, top })
            CHECK_THAT (harmonic (f, k),
                        Catch::Matchers::WithinRel (2.0 / (n * std::sin (std::numbers::pi * k / n)), 1e-3));
        CHECK (harmonic (f, top + 1) < 1e-5);
        CHECK (harmonic (f, top * 2) < 1e-5);
    }
}

TEST_CASE ("short copies are stored shorter, long ones at the frame size", "[dsp][wavetable]")
{
    const auto frames = sawFrames (1);
    const Wavetable table (frames, 1);
    CHECK (table.copyLength (0) == 256);
    CHECK (table.copyLength (15) == 256);                                // 16 harmonics
    CHECK (table.copyLength (Wavetable::copyFor (0.45 / 60.0)) == 1024); // 57 harmonics
    CHECK (table.copyLength (Wavetable::numCopies - 1) == Wavetable::frameSize);
}

TEST_CASE ("a sine table plays a sine in every copy", "[dsp][wavetable]")
{
    std::vector<float> sine (Wavetable::frameSize);
    for (std::size_t i = 0; i < sine.size(); ++i)
        sine[i] = static_cast<float> (std::sin (tau * static_cast<double> (i) / Wavetable::frameSize));
    const Wavetable table (sine, 1);

    for (int c = 0; c < Wavetable::numCopies; ++c)
        for (double phase : { 0.0, 0.1, 0.25, 0.5, 0.77, 0.999 })
        {
            CAPTURE (c, phase);
            CHECK_THAT (static_cast<double> (table.sample (c, 0.0, phase)),
                        Catch::Matchers::WithinAbs (std::sin (tau * phase), 1e-3));
        }
}

TEST_CASE ("the position moves between frames, linearly", "[dsp][wavetable]")
{
    // Frame 0 a sine, frame 1 the same sine at half level.
    std::vector<float> frames (2 * Wavetable::frameSize);
    for (int i = 0; i < Wavetable::frameSize; ++i)
    {
        const auto s = static_cast<float> (std::sin (tau * i / Wavetable::frameSize));
        frames[static_cast<std::size_t> (i)] = s;
        frames[static_cast<std::size_t> (i + Wavetable::frameSize)] = 0.5f * s;
    }
    const Wavetable table (frames, 2);
    const int top = Wavetable::numCopies - 1;
    REQUIRE (table.getNumFrames() == 2);
    CHECK_THAT (static_cast<double> (table.sample (top, 0.0, 0.25)), Catch::Matchers::WithinAbs (1.0, 1e-4));
    CHECK_THAT (static_cast<double> (table.sample (top, 0.5, 0.25)), Catch::Matchers::WithinAbs (0.75, 1e-4));
    CHECK_THAT (static_cast<double> (table.sample (top, 1.0, 0.25)), Catch::Matchers::WithinAbs (0.5, 1e-4));
    CHECK_THAT (static_cast<double> (table.sample (top, 2.0, 0.25)), Catch::Matchers::WithinAbs (0.5, 1e-4));
    CHECK_THAT (static_cast<double> (table.sample (top, -1.0, 0.25)), Catch::Matchers::WithinAbs (1.0, 1e-4));
}

TEST_CASE ("no frames gives one silent frame", "[dsp][wavetable]")
{
    const Wavetable table ({}, 0);
    CHECK (table.getNumFrames() == 1);
    CHECK (table.sample (3, 0.5, 0.3) == 0.0f);
}
