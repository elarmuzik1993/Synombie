// The voice pool (ENG-01, ENG-03): notes, velocity, the amp envelope, stealing with fades (R33),
// glides per sample (R13), finite output (R36) and seeded phases (R37).
#include "synombie/dsp/VoicePool.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

using synombie::dsp::VoicePool;
using synombie::dsp::VoiceSettings;
using synombie::dsp::Wavetable;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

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

// One sine oscillator at full level, no filter, a flat envelope with short ends: a note is a
// plain sine.
VoiceSettings plainSine()
{
    VoiceSettings s;
    s.filter.enabled = false;
    s.oscillators[0].enabled = true;
    s.oscillators[0].table = &sineTable();
    s.oscillators[0].settings.level = 1.0;
    s.amp = { 0.5, 1.0, 1.0, 1.0 };
    return s;
}

struct Stereo
{
    std::vector<float> left, right;
};

Stereo render (VoicePool& voices, const VoiceSettings& s, int numSamples)
{
    Stereo out { std::vector<float> (static_cast<std::size_t> (numSamples)),
                 std::vector<float> (static_cast<std::size_t> (numSamples)) };
    voices.process (s, out.left.data(), out.right.data(), numSamples);
    return out;
}

float peak (const std::vector<float>& x, std::size_t from = 0, std::size_t to = std::numeric_limits<std::size_t>::max())
{
    float p = 0.0f;
    for (auto i = from; i < std::min (to, x.size()); ++i)
        p = std::max (p, std::abs (x[i]));
    return p;
}

double risingCrossingsPerSecond (const std::vector<float>& x)
{
    int crossings = 0;
    for (std::size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            ++crossings;
    return crossings * sampleRate / static_cast<double> (x.size());
}
} // namespace

TEST_CASE ("note numbers map to equal-tempered pitch", "[dsp][voices]")
{
    CHECK_THAT (VoicePool::noteToHertz (69), WithinRel (440.0, 1e-12));
    CHECK_THAT (VoicePool::noteToHertz (81), WithinRel (880.0, 1e-12));
    CHECK_THAT (VoicePool::noteToHertz (60), WithinRel (261.6256, 1e-6));
}

TEST_CASE ("idle voices are silent and add nothing", "[dsp][voices]")
{
    VoicePool voices;
    voices.prepare (sampleRate);
    CHECK (voices.getNumActiveVoices() == 0);

    std::vector<float> left (256, 0.5f), right (256, 0.5f);
    voices.process (plainSine(), left.data(), right.data(), 256);
    CHECK (std::all_of (left.begin(), left.end(), [] (float v) { return v == 0.5f; }));
}

TEST_CASE ("a note plays at its pitch, its level scaled by velocity", "[dsp][voices]")
{
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (69, 1.0f);

    const auto out = render (voices, plainSine(), static_cast<int> (sampleRate));
    CHECK (voices.getNumActiveVoices() == 1);
    CHECK_THAT (risingCrossingsPerSecond (out.left), WithinAbs (440.0, 1.0));
    // One centred voice at level 1: equal-power pan times sqrt 2 is 1 on each side.
    CHECK_THAT (peak (out.left, 1000), WithinRel (1.0f, 1e-3f));
    CHECK (out.left == out.right);

    SECTION ("velocity scales the level as the prototype does: 0.3 + 0.7 velocity")
    {
        VoicePool soft;
        soft.prepare (sampleRate);
        soft.noteOn (69, 0.5f);
        CHECK_THAT (peak (render (soft, plainSine(), 4800).left, 1000), WithinRel (0.65f, 1e-3f));
    }
}

TEST_CASE ("the two oscillators add, and a disabled one is silent", "[dsp][voices]")
{
    auto both = plainSine();
    both.oscillators[1] = both.oscillators[0];
    both.oscillators[1].settings.semitones = 12;
    both.oscillators[1].settings.level = 0.5;

    auto peakOf = [] (const VoiceSettings& s)
    {
        VoicePool voices;
        voices.prepare (sampleRate);
        voices.noteOn (57, 1.0f);
        return peak (render (voices, s, 9600).left, 4800);
    };
    CHECK (peakOf (both) > 1.2f);
    both.oscillators[1].enabled = false;
    CHECK_THAT (peakOf (both), WithinRel (1.0f, 2e-3f));
}

TEST_CASE ("note-off releases to silence and frees the voice", "[dsp][voices]")
{
    VoicePool voices;
    voices.prepare (sampleRate);
    const auto s = plainSine();
    voices.noteOn (60, 1.0f);
    (void) render (voices, s, 4800);

    voices.noteOff (60);
    (void) render (voices, s, 200); // a 1 ms release reaches -80 dB in 64 samples
    CHECK (voices.getNumActiveVoices() == 0);
    CHECK (peak (render (voices, s, 512).left) == 0.0f);

    SECTION ("a zero-velocity note-on is a note-off")
    {
        voices.noteOn (64, 1.0f);
        (void) render (voices, s, 480);
        voices.noteOn (64, 0.0f);
        (void) render (voices, s, 200);
        CHECK (voices.getNumActiveVoices() == 0);
    }
}

TEST_CASE ("polyphony is capped, and the oldest voice is taken", "[dsp][voices]")
{
    VoicePool voices;
    voices.prepare (sampleRate);
    for (int n = 0; n < VoicePool::maxVoices; ++n)
        voices.noteOn (48 + n, 1.0f);
    CHECK (voices.getNumActiveVoices() == VoicePool::maxVoices);

    voices.noteOn (90, 1.0f);
    CHECK (voices.getNumActiveVoices() == VoicePool::maxVoices);

    // Note 48 was the oldest: its voice now plays 90, so releasing 48 changes nothing.
    voices.noteOff (48);
    (void) render (voices, plainSine(), 4800);
    CHECK (voices.getNumActiveVoices() == VoicePool::maxVoices);
}

TEST_CASE ("retriggering a sounding note reuses its voice, without a click", "[dsp][voices]")
{
    VoicePool voices;
    voices.prepare (sampleRate);
    auto s = plainSine();
    s.amp = { 100.0, 1.0, 1.0, 1.0 }; // a slow attack: a restart from zero would show as a drop
    voices.noteOn (60, 1.0f);
    const auto before = render (voices, s, 4800);
    voices.noteOn (60, 0.8f);
    CHECK (voices.getNumActiveVoices() == 1);
    const auto after = render (voices, s, 48);
    CHECK (peak (after.left) > 0.5f * peak (before.left, 4700));
}

TEST_CASE ("reset silences at once and restarts the phases", "[dsp][voices]")
{
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (60, 1.0f);
    voices.noteOn (67, 1.0f);
    const auto first = render (voices, plainSine(), 2048);

    voices.reset();
    CHECK (voices.getNumActiveVoices() == 0);
    CHECK (peak (render (voices, plainSine(), 256).left) == 0.0f);

    voices.reset();
    voices.noteOn (60, 1.0f);
    voices.noteOn (67, 1.0f);
    CHECK (render (voices, plainSine(), 2048).left == first.left); // R37
}

TEST_CASE ("stealing a voice fades it out instead of cutting it (R33)", "[dsp][voices]")
{
    // The same full chord twice; one copy gets a ninth note, which steals note 60. The difference
    // between the two is the steal alone: the new note starting, the stolen one fading out.
    const auto s = plainSine();
    VoicePool plain, stolen;
    for (auto* v : { &plain, &stolen })
    {
        v->prepare (sampleRate);
        for (int n = 0; n < VoicePool::maxVoices; ++n)
            v->noteOn (60 + n, 1.0f);
        (void) render (*v, s, 4800);
    }

    stolen.noteOn (40, 1.0f);
    CHECK (stolen.getNumActiveVoices() == VoicePool::maxVoices);

    const auto a = render (plain, s, 480).left;
    const auto b = render (stolen, s, 480).left;

    // A cut would step the difference by the stolen voice's whole value (up to 1); a fade moves it
    // by one fade step and the two sines' slopes a sample. The new note's 0.5 ms attack adds up to
    // 1/24 a sample.
    const auto fadeStep = static_cast<float> (1.0 / (sampleRate * VoicePool::fadeSeconds));
    const auto slope = static_cast<float> (2.0 * std::numbers::pi
                                           * (VoicePool::noteToHertz (60) + VoicePool::noteToHertz (40)) / sampleRate);
    const auto limit = fadeStep + slope + 1.0f / 24.0f;
    CHECK (std::abs (b[0] - a[0]) <= limit);
    for (std::size_t i = 1; i < a.size(); ++i)
        REQUIRE (std::abs ((b[i] - a[i]) - (b[i - 1] - a[i - 1])) <= limit);
    // After the fade, only the new note is the difference.
    CHECK (peak (b, 300) > 0.5f);
}

TEST_CASE ("a released note is stolen before a held one (R33)", "[dsp][voices]")
{
    VoicePool voices;
    voices.prepare (sampleRate);
    auto s = plainSine();
    s.amp.releaseMs = 500.0; // 63 is still releasing when the ninth note comes
    for (int n = 0; n < VoicePool::maxVoices; ++n)
        voices.noteOn (60 + n, 1.0f);
    (void) render (voices, s, 48);

    voices.noteOff (63);
    voices.noteOn (90, 1.0f);

    // Had 60 been stolen, 63 would go on releasing as a ninth voice; stealing 63 leaves 8 held.
    (void) render (voices, s, 4800);
    CHECK (voices.getNumActiveVoices() == VoicePool::maxVoices);
    voices.noteOff (60);
    (void) render (voices, s, 48000);
    CHECK (voices.getNumActiveVoices() == VoicePool::maxVoices - 1);
}

TEST_CASE ("a burst of steals stays inside the voice pool", "[dsp][voices]")
{
    VoicePool voices;
    voices.prepare (sampleRate);
    for (int n = 0; n < 4 * VoicePool::maxVoices; ++n)
    {
        voices.noteOn (30 + n, 1.0f);
        CHECK (voices.getNumActiveVoices() <= VoicePool::maxVoices);
    }

    const auto out = render (voices, plainSine(), 4800);
    CHECK (voices.getNumActiveVoices() == VoicePool::maxVoices);
    CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v); }));
}

TEST_CASE ("a level change glides over 20 ms, per sample, whatever the block size (R13)", "[dsp][voices]")
{
    auto loud = plainSine();
    auto quiet = plainSine();
    quiet.oscillators[0].settings.level = 0.0;

    auto run = [&] (int block)
    {
        VoicePool voices;
        voices.prepare (sampleRate);
        voices.noteOn (69, 1.0f);
        std::vector<float> left (4800), right (4800);
        for (int at = 0; at < 4800; at += block)
        {
            const auto n = std::min (block, 4800 - at);
            voices.process (at < 960 ? loud : quiet, left.data() + at, right.data() + at, n);
        }
        return left;
    };

    const auto out = run (64);
    // 960 samples to silence: halfway there at 480, silent after.
    CHECK (peak (out, 900, 1000) > 0.9f);
    CHECK_THAT (static_cast<double> (peak (out, 1400, 1460)), WithinAbs (0.5, 0.05));
    CHECK (peak (out, 1960) == 0.0f);
    // The level falls by about 1/960 a sample: no step bigger than that plus the sine's slope.
    const auto slope = static_cast<float> (2.0 * std::numbers::pi * 440.0 / sampleRate);
    for (std::size_t i = 961; i < 1920; ++i)
        REQUIRE (std::abs (out[i] - out[i - 1]) <= slope + 1.5f / 960.0f);
    // With the target seen at the same sample, the glide does not depend on the block size.
    const auto other = run (32);
    for (std::size_t i = 0; i < out.size(); ++i)
        REQUIRE (std::abs (out[i] - other[i]) < 1e-5f);
}

TEST_CASE ("a voice gone non-finite is silenced (R36)", "[dsp][voices]")
{
    auto s = plainSine();
    s.oscillators[0].settings.level = std::numeric_limits<double>::quiet_NaN();
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (60, 1.0f);
    const auto out = render (voices, s, 256);
    CHECK (std::all_of (out.left.begin(), out.left.end(), [] (float v) { return std::isfinite (v); }));
}
