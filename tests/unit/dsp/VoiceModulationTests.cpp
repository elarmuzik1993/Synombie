// The mod matrix in the voice pool (ENG-03 env2, ENG-04, ENG-05): each source moves a target by
// the expected amount, per voice, and nothing clicks when a route or the wheel changes (R13, R26).
#include "synombie/dsp/VoicePool.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

using namespace synombie::dsp;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
constexpr double sampleRate = 48000.0;

/** A full-scale sine, so a note's peak is its oscillator's level times the voice's gain. */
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

VoiceSettings plain (double level = 0.5)
{
    VoiceSettings s;
    s.filter.enabled = false;
    s.oscillators[0].enabled = true;
    s.oscillators[0].table = &sineTable();
    s.oscillators[0].settings.level = level;
    s.amp = { 0.5, 1.0, 1.0, 1.0 };
    return s;
}

std::vector<float> render (VoicePool& voices, const VoiceSettings& s, int numSamples)
{
    std::vector<float> left (static_cast<std::size_t> (numSamples)), right (left.size());
    voices.process (s, left.data(), right.data(), numSamples);
    return left;
}

std::vector<float> renderNote (const VoiceSettings& s, int numSamples, float velocity = 1.0f, int note = 93)
{
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (note, velocity);
    return render (voices, s, numSamples);
}

double peak (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    float p = 0.0f;
    for (auto i = from; i < std::min (to, x.size()); ++i)
        p = std::max (p, std::abs (x[i]));
    return static_cast<double> (p);
}
} // namespace

TEST_CASE ("velocity moves a level by its amount", "[dsp][modulation]")
{
    auto s = plain (0.2);
    s.routes.at (ModSource::velocity, ModTarget::osc1Level) = 0.5;
    // 0.2 + 0.5 * 0.6, times the voice's own velocity gain of 0.3 + 0.7 * 0.6.
    CHECK_THAT (peak (renderNote (s, 9600, 0.6f), 2400, 9600), WithinRel (0.5 * 0.72, 2e-3));

    s.routes.at (ModSource::velocity, ModTarget::osc1Level) = -1.0; // held at the knob's end
    CHECK (peak (renderNote (s, 9600), 2400, 9600) == 0.0);
}

TEST_CASE ("the mod wheel moves a target, gliding over 20 ms (R13)", "[dsp][modulation]")
{
    auto s = plain (0.0);
    s.routes.at (ModSource::modWheel, ModTarget::osc1Level) = 1.0;
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (93, 1.0f);
    CHECK (peak (render (voices, s, 4800), 0, 4800) == 0.0);

    voices.setModWheel (0.5f);
    const auto out = render (voices, s, 4800);
    CHECK_THAT (peak (out, 456, 504), WithinAbs (0.25, 0.02)); // halfway at 10 ms
    CHECK_THAT (peak (out, 1000, 4800), WithinRel (0.5, 2e-3));
}

TEST_CASE ("env2 opens a target and closes it again", "[dsp][modulation]")
{
    auto s = plain (0.0);
    s.routes.at (ModSource::env2, ModTarget::osc1Level) = 1.0;
    s.env2 = { 100.0, 200.0, 0.25, 50.0 };
    const auto out = renderNote (s, 48000);
    CHECK_THAT (peak (out, 2376, 2424), WithinAbs (0.5, 0.02));    // half the attack
    CHECK_THAT (peak (out, 4776, 4824), WithinAbs (1.0, 0.02));    // its top
    CHECK_THAT (peak (out, 40000, 48000), WithinAbs (0.25, 0.01)); // the sustain
}

TEST_CASE ("each LFO and mod envelope moves each target on its own (ENG-13)", "[dsp][modulation]")
{
    using Setting = std::pair<ModSource, int>; // the LFO's index, or -1 for an envelope
    const auto [source, lfo] =
        GENERATE (Setting { ModSource::env2, -1 }, Setting { ModSource::env3, -1 }, Setting { ModSource::lfo1, 0 },
                  Setting { ModSource::lfo2, 1 }, Setting { ModSource::lfo3, 2 }, Setting { ModSource::lfo4, 3 });
    CAPTURE (static_cast<int> (source));

    // Only this source is anything but still: the others' knobs must not matter.
    auto s = plain (0.5);
    s.env2 = s.env3 = { 0.5, 1.0, 0.0, 1.0 };
    for (auto& other : s.lfos)
        other = { LfoShape::sine, 0.01 };
    const auto still = s;
    if (lfo >= 0)
        s.lfos[static_cast<std::size_t> (lfo)] = { LfoShape::square, 5.0 };
    else
        (source == ModSource::env2 ? s.env2 : s.env3) = { 0.5, 1.0, 1.0, 1.0 };

    s.routes.at (source, ModTarget::osc1Level) = 0.4;
    CHECK_THAT (peak (renderNote (s, 48000), 2400, 48000), WithinAbs (0.9, 0.02));

    auto unmoved = still;
    unmoved.routes.at (source, ModTarget::osc1Level) = 0.4;
    CHECK_THAT (peak (renderNote (unmoved, 9600), 2400, 9600), WithinAbs (0.5, 0.05));

    // The filter and both oscillators: the sound is not the one without the route.
    for (const auto target : { ModTarget::osc2Level, ModTarget::cutoff, ModTarget::resonance })
    {
        CAPTURE (static_cast<int> (target));
        auto bare = s;
        bare.routes = {};
        bare.filter = { true, FilterMode::lp24, 1500.0, 0.3 };
        bare.oscillators[1] = bare.oscillators[0];
        bare.oscillators[1].settings.semitones = -12;
        auto routed = bare;
        routed.routes.at (source, target) = target == ModTarget::cutoff ? -2.0 : 0.4;
        const auto a = renderNote (bare, 9600), b = renderNote (routed, 9600);
        double difference = 0.0;
        for (std::size_t i = 0; i < a.size(); ++i)
            difference = std::max (difference, static_cast<double> (std::abs (a[i] - b[i])));
        CHECK (difference > 0.01);
    }
}

TEST_CASE ("an LFO moves a target at its rate, within 1% (ENG-04)", "[dsp][modulation]")
{
    const auto rate = GENERATE (0.5, 5.0, 40.0);
    CAPTURE (rate);
    auto s = plain (0.5);
    s.lfos[0] = { LfoShape::square, rate };
    s.routes.at (ModSource::lfo1, ModTarget::osc1Level) = 0.4;
    const auto out = renderNote (s, 48000 * 4);

    // Loud halves peak at 0.9, soft ones at 0.1: count the loud ones' starts by a 1 ms envelope.
    int starts = 0;
    bool loud = false;
    std::size_t first = 0, last = 0;
    for (std::size_t at = 0; at + 48 <= out.size(); at += 48)
    {
        const auto now = peak (out, at, at + 48) > 0.5;
        if (now && ! loud)
        {
            first = starts == 0 ? at : first;
            last = at;
            ++starts;
        }
        loud = now;
    }
    REQUIRE (starts >= 2);
    const auto measured = (starts - 1) * sampleRate / static_cast<double> (last - first);
    CHECK_THAT (measured, WithinRel (rate, 0.01));
}

TEST_CASE ("a modulated filter is the filter at the modulated knob", "[dsp][modulation]")
{
    // Velocity 1 holds still, so a route from it must equal turning the knob itself.
    const auto mode = GENERATE (FilterMode::lp12, FilterMode::lp24, FilterMode::hp12, FilterMode::bp12);
    auto turned = plain (0.8);
    turned.filter = { true, mode, 800.0, 0.6 };
    auto routed = turned;
    routed.filter.cutoffHz = 200.0;
    routed.filter.resonance = 0.35;
    routed.routes.at (ModSource::velocity, ModTarget::cutoff) = 2.0; // octaves
    routed.routes.at (ModSource::velocity, ModTarget::resonance) = 0.25;

    const auto a = renderNote (turned, 9600, 1.0f, 60);
    const auto b = renderNote (routed, 9600, 1.0f, 60);
    REQUIRE (peak (a, 0, 9600) > 0.0);
    for (std::size_t i = 0; i < a.size(); ++i)
        REQUIRE (std::abs (a[i] - b[i]) < 1e-5f);
}

TEST_CASE ("cutoff modulation stops at the knob's ends", "[dsp][modulation]")
{
    auto open = plain (0.8);
    open.filter = { true, FilterMode::lp12, maxCutoffHz, 0.0 };
    auto routed = open;
    routed.filter.cutoffHz = 5000.0;
    routed.routes.at (ModSource::velocity, ModTarget::cutoff) = 9.0;
    CHECK_THAT (peak (renderNote (routed, 9600), 2400, 9600),
                WithinRel (peak (renderNote (open, 9600), 2400, 9600), 1e-4));
}

TEST_CASE ("each voice has its own sources", "[dsp][modulation]")
{
    // Two notes, the second half a cycle of a square LFO later: they are never loud together.
    auto s = plain (0.5);
    s.lfos[1] = { LfoShape::square, 5.0 };
    s.routes.at (ModSource::lfo2, ModTarget::osc1Level) = 0.5;
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (93, 1.0f);
    (void) render (voices, s, 4800);
    voices.noteOn (81, 1.0f);
    CHECK_THAT (peak (render (voices, s, 48000), 0, 48000), WithinAbs (1.0, 0.02));
}

TEST_CASE ("a route does not wake a disabled oscillator", "[dsp][modulation]")
{
    auto s = plain (0.5);
    s.oscillators[0].enabled = false;
    s.routes.at (ModSource::velocity, ModTarget::osc1Level) = 1.0;
    CHECK (peak (renderNote (s, 9600), 0, 9600) == 0.0);
}

TEST_CASE ("adding and removing a route glides over 20 ms (R26)", "[dsp][modulation]")
{
    const auto bare = plain (0.2);
    auto routed = bare;
    routed.routes.at (ModSource::velocity, ModTarget::osc1Level) = 0.6;

    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (69, 1.0f);
    (void) render (voices, bare, 4800);
    auto out = render (voices, routed, 4800);
    const auto after = render (voices, bare, 4800);
    CHECK_THAT (peak (out, 1000, 4800), WithinRel (0.8, 2e-3));
    CHECK_THAT (peak (after, 1000, 4800), WithinRel (0.2, 2e-3));

    // No step bigger than the loudest sine's slope plus the glide's own 0.6 / 960 a sample.
    out.insert (out.end(), after.begin(), after.end());
    const auto limit = 0.8 * 2.0 * std::numbers::pi * 440.0 / sampleRate + 1.0 / 960.0;
    for (std::size_t i = 1; i < out.size(); ++i)
        REQUIRE (static_cast<double> (std::abs (out[i] - out[i - 1])) <= limit);
}

TEST_CASE ("removing a filter route goes back to the shared filter without a step", "[dsp][modulation]")
{
    auto bare = plain (0.8);
    bare.filter = { true, FilterMode::lp24, 300.0, 0.7 };
    auto routed = bare;
    routed.routes.at (ModSource::velocity, ModTarget::cutoff) = 3.0;
    routed.routes.at (ModSource::velocity, ModTarget::resonance) = -0.5;

    VoicePool changed, still;
    for (auto* v : { &changed, &still })
    {
        v->prepare (sampleRate);
        v->noteOn (69, 1.0f);
        (void) render (*v, bare, 4800);
    }
    (void) render (changed, routed, 4800);
    (void) render (still, bare, 4800);
    const auto a = render (changed, bare, 24000);
    const auto b = render (still, bare, 24000);
    // Once the ringing has died away the two are the same filter again.
    for (std::size_t i = 20000; i < a.size(); ++i)
        REQUIRE (std::abs (a[i] - b[i]) < 1e-5f);
    // And on the way there, no jump.
    const auto limit = 4.0 * peak (a, 0, a.size()) * 2.0 * std::numbers::pi * 440.0 / sampleRate;
    for (std::size_t i = 1; i < a.size(); ++i)
        REQUIRE (static_cast<double> (std::abs (a[i] - a[i - 1])) <= limit);
}

TEST_CASE ("every route at full amount stays finite (R36)", "[dsp][modulation]")
{
    const auto mode = GENERATE (FilterMode::lp12, FilterMode::lp24, FilterMode::hp12, FilterMode::bp12);
    const auto sign = GENERATE (1.0, -1.0);
    auto s = plain (0.7);
    s.filter = { true, mode, 1000.0, 1.0 };
    s.lfos = { LfoSettings { LfoShape::square, 40.0 }, LfoSettings { LfoShape::saw, 37.0 } };
    for (auto& source : s.routes.amounts)
        source.fill (sign * 10.0);
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.setModWheel (1.0f);
    for (int n = 0; n < VoicePool::maxVoices; ++n)
        voices.noteOn (30 + 9 * n, 1.0f);
    const auto out = render (voices, s, 48000);
    CHECK (std::all_of (out.begin(), out.end(), [] (float v) { return std::isfinite (v) && std::abs (v) < 1000.0f; }));
    CHECK (voices.getNumActiveVoices() == VoicePool::maxVoices); // none was silenced for going non-finite
}

namespace
{
/** Two seconds of a note whose level a 1 Hz square LFO moves between 0.1 and 0.9, played this long after the start. */
std::vector<float> chopped (LfoSettings lfo, int noteAt)
{
    auto s = plain (0.5);
    lfo.shape = LfoShape::square;
    s.lfos[0] = lfo;
    s.routes.at (ModSource::lfo1, ModTarget::osc1Level) = 0.4;
    VoicePool voices;
    voices.prepare (sampleRate);
    render (voices, s, noteAt);
    voices.noteOn (93, 1.0f);
    return render (voices, s, 96000);
}

LfoSettings oneHertz (bool free, double phase = 0.0, double fadeSeconds = 0.0)
{
    return { LfoShape::square, 1.0, free ? LfoStart::free : LfoStart::note, phase, fadeSeconds };
}
} // namespace

TEST_CASE ("a free LFO is in the same place for every note, one that starts with the note is not (ENG-18)",
           "[dsp][modulation]")
{
    // Played 0.25 s in, the free one falls at 0.5 s: a quarter of a second into the note.
    const auto free = chopped (oneHertz (true), 12000);
    CHECK_THAT (peak (free, 4800, 11000), WithinRel (0.9, 0.01));
    CHECK_THAT (peak (free, 13000, 35000), WithinRel (0.1, 0.02));
    const auto own = chopped (oneHertz (false), 12000);
    CHECK_THAT (peak (own, 13000, 23000), WithinRel (0.9, 0.01));
    CHECK_THAT (peak (own, 25000, 47000), WithinRel (0.1, 0.02));
}

TEST_CASE ("an LFO starts at its phase and fades in on time (ENG-18)", "[dsp][modulation]")
{
    const auto start = chopped (oneHertz (false, 0.5), 0); // a square's low half first
    CHECK_THAT (peak (start, 2400, 23000), WithinRel (0.1, 0.02));
    CHECK_THAT (peak (start, 25000, 47000), WithinRel (0.9, 0.01));

    const auto faded = chopped (oneHertz (false, 0.0, 0.4), 0);
    CHECK_THAT (peak (faded, 9400, 9600), WithinRel (0.5 + 0.4 * 0.5, 0.01));
    CHECK_THAT (peak (faded, 19400, 23000), WithinRel (0.9, 0.01));
    CHECK_THAT (peak (faded, 200, 400), WithinRel (0.505, 0.02));
}

TEST_CASE ("placing a free LFO elsewhere fades, and a small correction does not", "[dsp][modulation]")
{
    const auto largestStep = [] (double to)
    {
        auto s = plain (0.5);
        s.lfos[0] = { LfoShape::sine, 0.5, LfoStart::free, 0.0, 0.0 };
        s.routes.at (ModSource::lfo1, ModTarget::osc1Level) = 0.4;
        VoicePool voices;
        voices.prepare (sampleRate);
        voices.noteOn (33, 1.0f); // 55 Hz, so a step in the level shows
        auto audio = render (voices, s, 24640);
        voices.placeFreeLfo (0, to);
        const auto after = render (voices, s, 24000);
        audio.insert (audio.end(), after.begin(), after.end());
        double step = 0.0;
        for (std::size_t i = 4801; i < audio.size(); ++i)
            step = std::max (step, static_cast<double> (std::abs (audio[i] - audio[i - 1])));
        return step;
    };
    const auto still = largestStep (0.5 * 24640 / sampleRate); // where it is anyway
    CHECK_THAT (largestStep (0.5 * 24640 / sampleRate + 0.001), WithinRel (still, 0.01));
    // From near its top to its bottom: 0.8 of level in 5 ms is at most 0.0034 a sample on top.
    CHECK (largestStep (0.75) <= still + 0.004);
}

namespace
{
/** The peak of each 100 ms of a second of a note, its level moved by a random LFO at 10 Hz. */
std::vector<double> randomLevels (VoicePool& voices, bool free, int note, double from = 0.0)
{
    auto s = plain (0.5);
    s.lfos[0] = { LfoShape::randomStep, 10.0, free ? LfoStart::free : LfoStart::note, 0.0, 0.0 };
    s.routes.at (ModSource::lfo1, ModTarget::osc1Level) = 0.4;
    if (free)
        voices.placeFreeLfo (0, from);
    voices.noteOn (note, 1.0f);
    const auto audio = render (voices, s, 48000);
    voices.noteOff (note);
    render (voices, s, 48000);
    std::vector<double> levels;
    for (std::size_t i = 0; i < 10; ++i)
        levels.push_back (peak (audio, i * 4800 + 1000, i * 4800 + 4000));
    return levels;
}

double furthest (const std::vector<double>& a, const std::vector<double>& b)
{
    double most = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
        most = std::max (most, std::abs (a[i] - b[i]));
    return most;
}
} // namespace

TEST_CASE ("random LFOs: each note its own levels, a free one the same at each place of the song (ENG-19)",
           "[dsp][modulation]")
{
    VoicePool voices, again;
    voices.prepare (sampleRate);
    again.prepare (sampleRate);

    const auto first = randomLevels (voices, false, 93);
    const auto second = randomLevels (voices, false, 93);
    CHECK (furthest (first, second) > 0.2);
    CHECK (furthest (first, randomLevels (again, false, 93)) == 0.0); // a render repeats

    // The same place, whatever played before; another place, other levels.
    const auto verse = randomLevels (voices, true, 93, 40.0);
    CHECK (furthest (verse, randomLevels (again, true, 93, 40.0)) < 0.01);
    CHECK (furthest (verse, randomLevels (voices, true, 93, 40.0)) < 0.01);
    CHECK (furthest (verse, randomLevels (voices, true, 93, 80.0)) > 0.2);
}

TEST_CASE ("a random LFO moved by whole cycles fades to its new level", "[dsp][modulation]")
{
    auto s = plain (0.5);
    s.lfos[0] = { LfoShape::randomStep, 0.1, LfoStart::free, 0.0, 0.0 };
    s.routes.at (ModSource::lfo1, ModTarget::osc1Level) = 0.4;
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (33, 1.0f);
    auto audio = render (voices, s, 24640);
    const auto stepIn = [] (const std::vector<float>& x, std::size_t from)
    {
        double step = 0.0;
        for (std::size_t i = from + 1; i < x.size(); ++i)
            step = std::max (step, static_cast<double> (std::abs (x[i] - x[i - 1])));
        return step;
    };
    auto still = stepIn (audio, 4800);
    for (int cycle = 1; cycle <= 8; ++cycle)
    {
        voices.placeFreeLfo (0, cycle + 0.05);
        const auto after = render (voices, s, 9600);
        const auto last = audio.back();
        audio = after;
        const auto now = stepIn (after, 480); // once the fade is over
        CHECK (std::max (stepIn (after, 0), static_cast<double> (std::abs (after[0] - last)))
               <= std::max (still, now) + 0.004);
        still = now;
    }
}

namespace
{
struct PitchPoint
{
    double seconds, cents; // the middle of one cycle, and its pitch against the note's
};

/** The pitch of every cycle of a sine, from its interpolated rising zero crossings. */
std::vector<PitchPoint> pitchTrack (const std::vector<float>& x, int note)
{
    std::vector<PitchPoint> track;
    double before = -1.0;
    for (std::size_t i = 1; i < x.size(); ++i)
    {
        if (! (x[i - 1] < 0.0f && x[i] >= 0.0f))
            continue;
        const auto at = static_cast<double> (i) - static_cast<double> (x[i]) / static_cast<double> (x[i] - x[i - 1]);
        if (before >= 0.0)
            track.push_back ({ 0.5 * (before + at) / sampleRate,
                               1200.0 * std::log2 (sampleRate / (at - before) / VoicePool::noteToHertz (note)) });
        before = at;
    }
    return track;
}

constexpr double settled = 0.002; // past the attack, whose slope moves the crossings

/** The largest distance from `expected`, a function of the time in seconds, from `from` seconds on. */
template<typename Expected>
double worstCents (const std::vector<PitchPoint>& track, double from, Expected&& expected)
{
    REQUIRE (track.size() > 100);
    double worst = 0.0;
    for (const auto& p : track)
        if (p.seconds >= from)
            worst = std::max (worst, std::abs (p.cents - expected (p.seconds)));
    return worst;
}
} // namespace

TEST_CASE ("the pitch knobs move either oscillator alike, on top of its own tuning (ENG-22)",
           "[dsp][modulation][pitch]")
{
    const auto o = GENERATE (std::size_t { 0 }, std::size_t { 1 });
    CAPTURE (o);
    auto s = plain();
    std::swap (s.oscillators[0], s.oscillators[o]);
    s.oscillators[o].settings.semitones = 2;
    s.pitchSemitones = -5.0;
    s.tuneCents = 30.0;
    CHECK (worstCents (pitchTrack (renderNote (s, 24000), 93), settled, [] (double) { return -270.0; }) < 1.0);
}

TEST_CASE ("an LFO on the fine tune is a vibrato of its depth and rate (ENG-22)", "[dsp][modulation][pitch]")
{
    const auto blockSize = GENERATE (32, 100, 512);
    CAPTURE (blockSize);
    auto s = plain();
    s.lfos[1] = { LfoShape::sine, 5.0 };
    s.routes.at (ModSource::lfo2, ModTarget::fineTune) = 50.0;
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (93, 1.0f);
    std::vector<float> out;
    while (out.size() < 48000)
    {
        const auto block = render (voices, s, blockSize);
        out.insert (out.end(), block.begin(), block.end());
    }
    const auto vibrato = [] (double seconds) { return 50.0 * std::sin (2.0 * std::numbers::pi * 5.0 * seconds); };
    CHECK (worstCents (pitchTrack (out, 93), settled, vibrato) < 1.0);
}

TEST_CASE ("an envelope on the pitch falls as the envelope does (ENG-22)", "[dsp][modulation][pitch]")
{
    auto s = plain();
    s.env3 = { 0.5, 200.0, 0.0, 1.0 };
    s.routes.at (ModSource::env3, ModTarget::pitch) = 12.0;
    const auto fall = [] (double seconds) { return 1200.0 * std::exp (-5.0 * (seconds - 0.0005) / 0.2); };
    CHECK (worstCents (pitchTrack (renderNote (s, 48000), 93), 0.005, fall) < 1.0);
}

TEST_CASE ("each note has its own pitch, and a route stops at the knob's ends (ENG-22)", "[dsp][modulation][pitch]")
{
    auto s = plain (0.2);
    s.routes.at (ModSource::velocity, ModTarget::pitch) = 12.0;
    CHECK (worstCents (pitchTrack (renderNote (s, 24000, 0.5f), 93), settled, [] (double) { return 600.0; }) < 1.0);

    // A soft and a hard note together: taking the soft one away leaves the hard one's own pitch.
    VoicePool soft, both;
    for (auto* pool : { &soft, &both })
    {
        pool->prepare (sampleRate);
        pool->noteOn (81, 0.5f);
    }
    both.noteOn (93, 1.0f);
    auto hard = render (both, s, 24000);
    const auto alone = render (soft, s, 24000);
    for (std::size_t i = 0; i < hard.size(); ++i)
        hard[i] -= alone[i];
    CHECK (worstCents (pitchTrack (hard, 93), settled, [] (double) { return 1200.0; }) < 1.0);

    s.routes.at (ModSource::velocity, ModTarget::pitch) = 40.0;
    s.routes.at (ModSource::velocity, ModTarget::fineTune) = -150.0;
    s.tuneCents = 20.0;
    CHECK (worstCents (pitchTrack (renderNote (s, 24000, 1.0f, 69), 69), settled, [] (double) { return 2300.0; })
           < 1.0);
}

TEST_CASE ("a pitch that jumps does not click, and no route is no change (ENG-22)", "[dsp][modulation][pitch]")
{
    auto s = plain();
    const auto still = renderNote (s, 48000);
    s.lfos[0] = { LfoShape::square, 7.0 };
    CHECK (renderNote (s, 48000) == still); // bit for bit

    s.routes.at (ModSource::lfo1, ModTarget::pitch) = 12.0;
    const auto jumping = renderNote (s, 48000);
    double largest = 0.0;
    for (std::size_t i = 100; i < jumping.size(); ++i) // past the attack
        largest = std::max (largest, static_cast<double> (std::abs (jumping[i] - jumping[i - 1])));
    // No step beyond the steepest of the sine an octave up.
    CHECK (largest < 0.5 * 2.0 * std::numbers::pi * 2.0 * VoicePool::noteToHertz (93) / sampleRate * 1.01);
}

TEST_CASE ("an LFO's depth scales what it moves, and the others can move the depth (ENG-23)",
           "[dsp][modulation][depth]")
{
    const auto i = GENERATE (std::size_t { 0 }, std::size_t { 1 }, std::size_t { 2 }, std::size_t { 3 });
    CAPTURE (i);
    const auto lfo = static_cast<ModSource> (static_cast<std::size_t> (ModSource::lfo1) + i);
    const auto depth = static_cast<ModTarget> (static_cast<std::size_t> (ModTarget::lfo1Depth) + i);
    auto s = plain();
    s.env2 = s.env3 = { 0.5, 1.0, 1.0, 1.0 };
    s.lfos[i] = { LfoShape::square, 5.0 };
    const auto still = renderNote (s, 24000);
    const auto top = [] (const VoiceSettings& settings, float velocity = 1.0f) {
        return peak (renderNote (settings, 24000, velocity), 2400, 24000)
            / (0.3 + 0.7 * static_cast<double> (velocity));
    };

    s.routes.at (lfo, ModTarget::osc1Level) = 0.4;
    CHECK_THAT (top (s), WithinAbs (0.9, 0.005));
    s.lfos[i].depth = 0.5;
    CHECK_THAT (top (s), WithinAbs (0.7, 0.005));
    s.lfos[i].depth = 0.0;
    CHECK (renderNote (s, 24000) == still); // bit for bit

    for (const auto source : { ModSource::env2, ModSource::env3, ModSource::velocity })
    {
        CAPTURE (static_cast<int> (source));
        auto moved = s;
        moved.routes.at (source, depth) = 0.5;
        CHECK_THAT (top (moved), WithinAbs (0.7, 0.005));
        moved.routes.at (source, depth) = 3.0; // stops at the knob's ends
        CHECK_THAT (top (moved), WithinAbs (0.9, 0.005));
        moved.routes.at (source, depth) = -3.0;
        CHECK (renderNote (moved, 24000) == still);
    }
    auto byVelocity = s;
    byVelocity.routes.at (ModSource::velocity, depth) = 1.0;
    CHECK_THAT (top (byVelocity, 0.5f), WithinAbs (0.7, 0.005));

    s.routes.at (lfo, depth) = 1.0; // refused by the patch, and never read here
    CHECK (renderNote (s, 24000) == still);
}

TEST_CASE ("the wheel brings in a vibrato without a step (ENG-23)", "[dsp][modulation][depth]")
{
    const auto blockSize = GENERATE (32, 100, 512);
    CAPTURE (blockSize);
    auto s = plain();
    s.lfos[1] = { LfoShape::sine, 5.0 };
    s.lfos[1].depth = 0.0;
    s.routes.at (ModSource::lfo2, ModTarget::fineTune) = 100.0;
    s.routes.at (ModSource::modWheel, ModTarget::lfo2Depth) = 1.0;
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (93, 1.0f);
    std::vector<float> out;
    const auto play = [&] (int numSamples)
    {
        for (int done = 0; done < numSamples; done += blockSize)
        {
            const auto block = render (voices, s, std::min (blockSize, numSamples - done));
            out.insert (out.end(), block.begin(), block.end());
        }
    };
    play (24000);
    voices.setModWheel (0.5f); // all at once, where the vibrato is furthest from 0
    play (2400);
    const auto pushed = out.size();
    play (48000);

    double before = 0.0, largestStep = 0.0;
    for (const auto& p : pitchTrack (out, 93))
    {
        CAPTURE (p.seconds);
        if (p.seconds > settled && p.seconds < 0.5)
            CHECK (std::abs (p.cents) < 1.0);
        if (p.seconds * sampleRate > static_cast<double> (pushed))
            CHECK_THAT (p.cents, WithinAbs (50.0 * std::sin (2.0 * std::numbers::pi * 5.0 * p.seconds), 1.0));
        if (p.seconds > settled)
            largestStep = std::max (largestStep, std::abs (p.cents - before));
        before = p.cents;
    }
    // 50 cents over the wheel's 20 ms glide is 1.4 a cycle, and the vibrato itself moves 0.9.
    CHECK (largestStep < 3.0);
}

TEST_CASE ("turning the depth knob glides (ENG-23)", "[dsp][modulation][depth]")
{
    auto s = plain();
    s.lfos[0] = { LfoShape::square, 0.01 };
    s.routes.at (ModSource::lfo1, ModTarget::osc1Level) = 0.4;
    VoicePool voices;
    voices.prepare (sampleRate);
    voices.noteOn (93, 1.0f);
    CHECK_THAT (peak (render (voices, s, 4800), 2400, 4800), WithinAbs (0.9, 0.005));
    s.lfos[0].depth = 0.0;
    const auto out = render (voices, s, 4800);
    CHECK_THAT (peak (out, 456, 504), WithinAbs (0.7, 0.02)); // halfway at 10 ms
    CHECK_THAT (peak (out, 1000, 4800), WithinAbs (0.5, 0.005));
}
