// The voices, drive and delay together (ENG-06): order, and whose modulation the shared drive takes.
#include "synombie/dsp/SignalPath.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

using namespace synombie::dsp;
using Catch::Matchers::WithinAbs;

namespace
{
constexpr double sampleRate = 48000.0;

const Wavetable& sineTable()
{
    static const Wavetable table = []
    {
        std::vector<float> x (Wavetable::frameSize);
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] =
                static_cast<float> (std::sin (2.0 * std::numbers::pi * static_cast<double> (i) / Wavetable::frameSize));
        return Wavetable (x, 1);
    }();
    return table;
}

VoiceSettings plain()
{
    VoiceSettings s;
    s.filter.enabled = false;
    s.oscillators[0].enabled = true;
    s.oscillators[0].table = &sineTable();
    s.oscillators[0].settings.level = 0.5;
    s.amp = { 0.5, 1.0, 1.0, 1.0 };
    return s;
}

std::vector<float> render (SignalPath& path, const VoiceSettings& s, const EffectSettings& e, int numSamples)
{
    std::vector<float> left (static_cast<std::size_t> (numSamples)), right (left.size());
    path.process (s, e, left.data(), right.data(), numSamples);
    return left;
}

/** The drive's modulation after numSamples more of the pool, a chunk at a time. */
Drive::Modulation driveAfter (VoicePool& voices, const VoiceSettings& s, int numSamples)
{
    std::vector<float> l (VoicePool::maxChunk), r (VoicePool::maxChunk);
    for (int at = 0; at < numSamples; at += VoicePool::maxChunk)
        voices.process (s, l.data(), r.data(), VoicePool::maxChunk);
    return voices.driveModulation();
}
} // namespace

TEST_CASE ("with the effects off the path is the voices alone", "[dsp][path]")
{
    SignalPath path;
    VoicePool voices;
    path.prepare (sampleRate);
    voices.prepare (sampleRate);
    path.voices().noteOn (60, 1.0f);
    voices.noteOn (60, 1.0f);
    std::vector<float> left (4800), right (4800);
    voices.process (plain(), left.data(), right.data(), 4800);
    CHECK (render (path, plain(), {}, 4800) == left);
}

TEST_CASE ("one note drives as its knob would, whichever source it is", "[dsp][path][modulation]")
{
    auto routed = plain();
    routed.routes.at (ModSource::velocity, ModTarget::drive) = 0.5;
    SignalPath a, b;
    for (auto* path : { &a, &b })
    {
        path->prepare (sampleRate);
        path->voices().noteOn (60, 0.8f);
    }
    const auto x = render (a, routed, {}, 9600);
    const auto y = render (b, plain(), { { 0.4, 1.0 }, {} }, 9600);
    for (std::size_t i = 0; i < x.size(); ++i)
        REQUIRE (std::abs (x[i] - y[i]) < 1e-5f);
}

TEST_CASE ("the delay repeats the driven sound", "[dsp][path]")
{
    SignalPath path;
    path.prepare (sampleRate);
    path.voices().noteOn (69, 1.0f);
    const EffectSettings e { { 1.0, 1.0 }, { 500.0, 0.0, 1.0 } };
    (void) render (path, plain(), e, 4800);
    path.voices().noteOff (69);
    const auto tail = render (path, plain(), e, 24000);
    // The note's 100 ms come back whole half a second later, squared off by the drive to a peak of 1.
    float peak = 0.0f;
    for (std::size_t i = 19300; i < 23900; ++i)
        peak = std::max (peak, std::abs (tail[i]));
    CHECK_THAT (static_cast<double> (peak), WithinAbs (1.0, 1e-3));
}

TEST_CASE ("the newest note drives, and hands over in 5 ms", "[dsp][path][modulation]")
{
    auto s = plain();
    s.amp.releaseMs = 1.0;
    s.routes.at (ModSource::velocity, ModTarget::drive) = 1.0;
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (60, 0.25f);
    CHECK_THAT (driveAfter (voices, s, 32).from, WithinAbs (0.25, 1e-6)); // from its first sample
    CHECK_THAT (driveAfter (voices, s, 960).to, WithinAbs (0.25, 1e-6));

    voices.noteOn (64, 0.75f);
    auto last = 0.25;
    for (int chunk = 0; chunk < 8; ++chunk)
    {
        const auto now = driveAfter (voices, s, VoicePool::maxChunk);
        CHECK_THAT (now.from, WithinAbs (last, 1e-9)); // no step between chunks
        CHECK (std::abs (now.to - now.from) <= 0.5 * 32.0 / 240.0 + 1e-6);
        last = now.to;
    }
    CHECK_THAT (last, WithinAbs (0.75, 1e-6));

    // Let go, it gives the drive back to the note still held.
    voices.noteOff (64);
    CHECK_THAT (driveAfter (voices, s, 960).to, WithinAbs (0.25, 1e-6));
}
