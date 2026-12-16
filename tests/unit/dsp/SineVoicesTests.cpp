#include "synombie/dsp/SineVoices.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using synombie::dsp::SineVoices;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
constexpr double sampleRate = 48000.0;

std::vector<float> render (SineVoices& voices, int numSamples)
{
    std::vector<float> out (static_cast<size_t> (numSamples), 0.0f);
    float* channels[] = { out.data() };
    voices.process (channels, 1, numSamples);
    return out;
}

float peak (const std::vector<float>& x, size_t from = 0)
{
    float p = 0.0f;
    for (auto i = from; i < x.size(); ++i)
        p = std::max (p, std::abs (x[i]));
    return p;
}

// Rising zero crossings per second: a pitch estimate good to about 1 Hz over one second.
double risingCrossingsPerSecond (const std::vector<float>& x)
{
    int crossings = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            ++crossings;
    return crossings * sampleRate / static_cast<double> (x.size());
}
} // namespace

TEST_CASE ("note numbers map to equal-tempered pitch", "[dsp][voices]")
{
    CHECK_THAT (SineVoices::noteToHertz (69), WithinRel (440.0, 1e-12));
    CHECK_THAT (SineVoices::noteToHertz (81), WithinRel (880.0, 1e-12));
    CHECK_THAT (SineVoices::noteToHertz (60), WithinRel (261.6256, 1e-6));
}

TEST_CASE ("idle voices are silent", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);

    CHECK (voices.getNumActiveVoices() == 0);
    CHECK (peak (render (voices, 512)) == 0.0f);
}

TEST_CASE ("a note plays at its pitch and level", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);
    voices.noteOn (69, 1.0f);

    const auto out = render (voices, static_cast<int> (sampleRate));
    CHECK (voices.getNumActiveVoices() == 1);
    CHECK_THAT (risingCrossingsPerSecond (out), WithinAbs (440.0, 1.0));
    CHECK_THAT (peak (out, 1000), WithinRel (SineVoices::peakLevel, 1e-3f));

    SECTION ("velocity scales the level")
    {
        SineVoices soft;
        soft.prepare (sampleRate);
        soft.noteOn (69, 0.5f);
        CHECK_THAT (peak (render (soft, 4800), 1000), WithinRel (0.5f * SineVoices::peakLevel, 1e-3f));
    }
}

TEST_CASE ("note-off fades to silence and frees the voice", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);
    voices.noteOn (60, 1.0f);
    (void) render (voices, 4800);

    voices.noteOff (60);
    const auto fadeSamples = static_cast<int> (sampleRate * SineVoices::defaultFadeSeconds);
    (void) render (voices, fadeSamples + 1);

    CHECK (voices.getNumActiveVoices() == 0);
    CHECK (peak (render (voices, 512)) == 0.0f);

    SECTION ("a zero-velocity note-on is a note-off")
    {
        voices.noteOn (64, 1.0f);
        (void) render (voices, 480);
        voices.noteOn (64, 0.0f);
        (void) render (voices, fadeSamples + 1);
        CHECK (voices.getNumActiveVoices() == 0);
    }
}

TEST_CASE ("the fade never jumps more than one step", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);
    voices.noteOn (69, 1.0f);

    // Envelope of the onset: each sample's magnitude can grow by at most the fade step
    // times the peak level, plus the sine's own change.
    const auto out = render (voices, 480);
    const auto maxStep = SineVoices::peakLevel
        * static_cast<float> (1.0 / (sampleRate * SineVoices::defaultFadeSeconds) + 6.283185307 * 440.0 / sampleRate);
    for (size_t i = 1; i < out.size(); ++i)
        REQUIRE (std::abs (out[i] - out[i - 1]) <= maxStep * 1.01f);
}

TEST_CASE ("polyphony is capped, and the oldest voice is taken", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);

    for (int n = 0; n < SineVoices::maxVoices; ++n)
        voices.noteOn (48 + n, 1.0f);
    CHECK (voices.getNumActiveVoices() == SineVoices::maxVoices);

    voices.noteOn (90, 1.0f);
    CHECK (voices.getNumActiveVoices() == SineVoices::maxVoices);

    // Note 48 was the oldest: its voice now plays 90, so releasing 48 changes nothing.
    voices.noteOff (48);
    (void) render (voices, 4800);
    CHECK (voices.getNumActiveVoices() == SineVoices::maxVoices);
}

TEST_CASE ("retriggering a sounding note reuses its voice", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);
    voices.noteOn (60, 1.0f);
    voices.noteOn (60, 0.8f);
    CHECK (voices.getNumActiveVoices() == 1);
}

TEST_CASE ("process adds to what is already in the buffer", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);

    std::vector<float> out (256, 0.5f);
    float* channels[] = { out.data() };
    voices.process (channels, 1, 256);
    CHECK (std::all_of (out.begin(), out.end(), [] (float v) { return v == 0.5f; }));
}

TEST_CASE ("reset silences at once", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);
    voices.noteOn (60, 1.0f);
    voices.noteOn (67, 1.0f);
    voices.reset();
    CHECK (voices.getNumActiveVoices() == 0);
    CHECK (peak (render (voices, 256)) == 0.0f);
}

TEST_CASE ("stealing a voice fades it out instead of cutting it (R33)", "[dsp][voices]")
{
    // The same full chord twice; one copy gets a ninth note, which steals note 60. The difference
    // between the two is the steal alone: the new note fading in, the stolen one fading out.
    SineVoices plain, stolen;
    for (auto* v : { &plain, &stolen })
    {
        v->prepare (sampleRate);
        for (int n = 0; n < SineVoices::maxVoices; ++n)
            v->noteOn (60 + n, 1.0f);
        (void) render (*v, 4800); // note 60 is mid-cycle here, near 0.84 of its peak
    }

    stolen.noteOn (40, 1.0f);
    CHECK (stolen.getNumActiveVoices() == SineVoices::maxVoices);

    const auto a = render (plain, 480);
    const auto b = render (stolen, 480);

    // A cut would make the first sample differ by the stolen voice's whole value (about 0.17);
    // a fade starts the difference at one fade step and grows it by at most a step a sample.
    const auto fadeStep =
        SineVoices::peakLevel * static_cast<float> (1.0 / (sampleRate * SineVoices::defaultFadeSeconds));
    const auto slope = SineVoices::peakLevel
        * static_cast<float> (6.283185307 * (SineVoices::noteToHertz (60) + SineVoices::noteToHertz (40)) / sampleRate);

    CHECK (std::abs (b[0] - a[0]) <= 2.0f * fadeStep);
    for (size_t i = 1; i < a.size(); ++i)
        REQUIRE (std::abs ((b[i] - a[i]) - (b[i - 1] - a[i - 1])) <= 2.0f * fadeStep + slope);
}

TEST_CASE ("a released note is stolen before a held one (R33)", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);

    for (int n = 0; n < SineVoices::maxVoices; ++n)
        voices.noteOn (60 + n, 1.0f);
    (void) render (voices, 48);

    // 63 is released but still fading; 60 is the oldest held note.
    voices.noteOff (63);
    voices.noteOn (90, 1.0f);

    // Had 60 been stolen, 63 would finish its release and leave 7 voices; stealing 63 leaves 8.
    (void) render (voices, 4800);
    CHECK (voices.getNumActiveVoices() == SineVoices::maxVoices);
}

TEST_CASE ("a burst of steals stays inside the voice pool", "[dsp][voices]")
{
    SineVoices voices;
    voices.prepare (sampleRate);

    for (int n = 0; n < 4 * SineVoices::maxVoices; ++n)
    {
        voices.noteOn (30 + n, 1.0f);
        CHECK (voices.getNumActiveVoices() <= SineVoices::maxVoices);
    }

    const auto out = render (voices, 4800);
    CHECK (voices.getNumActiveVoices() == SineVoices::maxVoices);
    CHECK (std::all_of (out.begin(), out.end(), [] (float v) { return std::isfinite (v); }));
}
