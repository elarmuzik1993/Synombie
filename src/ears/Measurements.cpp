#include "synombie/ears/Measurements.h"

#include "synombie/dsp/Fft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <iomanip>
#include <locale>
#include <numbers>
#include <sstream>
#include <vector>

namespace synombie::ears
{

namespace
{
constexpr std::size_t frameSize = 2048, hopSize = 512; // of the spectrum, as the prototype's

double decibels (double x)
{
    return 20.0 * std::log10 (std::max (x, 1e-12));
}

std::size_t samples (double seconds, double sampleRate)
{
    return static_cast<std::size_t> (std::max (0.0, seconds * sampleRate));
}

double mean (std::span<const double> x)
{
    double sum = 0.0;
    for (const auto v : x)
        sum += v;
    return x.empty() ? 0.0 : sum / static_cast<double> (x.size());
}

double rms (std::span<const double> x)
{
    double sum = 0.0;
    for (const auto v : x)
        sum += v * v;
    return x.empty() ? 0.0 : std::sqrt (sum / static_cast<double> (x.size()));
}

double median (std::vector<double> x)
{
    if (x.empty())
        return 0.0;
    std::sort (x.begin(), x.end());
    const auto middle = x.size() / 2;
    return x.size() % 2 == 1 ? x[middle] : 0.5 * (x[middle - 1] + x[middle]);
}

/** Standard deviation over mean. */
double spread (std::span<const double> x)
{
    const auto m = mean (x);
    double sum = 0.0;
    for (const auto v : x)
        sum += (v - m) * (v - m);
    return x.empty() ? 0.0 : std::sqrt (sum / static_cast<double> (x.size())) / std::max (m, 1e-9);
}

/** A symmetric Hann window's value at n of `size`. */
double hann (std::size_t n, std::size_t size)
{
    return size < 2
        ? 1.0
        : 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (n) / static_cast<double> (size - 1));
}

std::vector<double> mix (StereoView sound, double rightSign)
{
    std::vector<double> out (std::min (sound.left.size(), sound.right.size()));
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = 0.5 * (static_cast<double> (sound.left[i]) + rightSign * static_cast<double> (sound.right[i]));
    return out;
}

/** Attack and release from a 5 ms RMS envelope, one value a millisecond. */
void measureTiming (std::span<const double> mono, std::size_t gate, double sampleRate, Measurements& m)
{
    const auto window = std::max<std::size_t> (1, samples (0.005, sampleRate));
    const auto hop = std::max<std::size_t> (1, samples (0.001, sampleRate));

    std::vector<double> envelope;
    std::vector<double> energy (mono.size() + 1, 0.0); // running sum of squares
    for (std::size_t i = 0; i < mono.size(); ++i)
        energy[i + 1] = energy[i] + mono[i] * mono[i];
    for (std::size_t start = 0; start + window < mono.size(); start += hop)
        envelope.push_back (
            std::sqrt (std::max (0.0, energy[start + window] - energy[start]) / static_cast<double> (window)));
    if (envelope.empty())
        return;

    const auto held = std::min (envelope.size(), std::max<std::size_t> (1, gate / hop));
    const auto peak = *std::max_element (envelope.begin(), envelope.begin() + static_cast<std::ptrdiff_t> (held));
    const auto firstAbove = [&] (double level)
    {
        for (std::size_t i = 0; i < held; ++i)
            if (envelope[i] > level)
                return static_cast<double> (i);
        return 0.0;
    };
    m.attackMs = std::max (0.0, firstAbove (0.9 * peak) - firstAbove (peak * 1e-3));

    const auto off = std::min (envelope.size() - 1, gate / hop);
    m.releaseTruncated = true;
    m.releaseMs = static_cast<double> (envelope.size() - off);
    for (auto i = off; i < envelope.size(); ++i)
        if (envelope[i] < envelope[off] * 0.01)
        {
            m.releaseTruncated = false;
            m.releaseMs = static_cast<double> (i - off);
            break;
        }
}

/** Brightness, noisiness and movement from the spectrum of each frame of the held note. */
void measureSpectrum (std::span<const double> mono, std::size_t gate, double sampleRate, Measurements& m)
{
    std::vector<double> window (frameSize);
    for (std::size_t i = 0; i < frameSize; ++i)
        window[i] = hann (i, frameSize);

    constexpr auto bins = frameSize / 2 + 1;
    const auto binHz = sampleRate / static_cast<double> (frameSize);
    std::vector<double> centroid, energy, flatness, rolloff;
    std::vector<std::complex<double>> spectrum (frameSize);
    std::vector<double> magnitude (bins);

    for (std::size_t start = 0; start + frameSize < std::min (gate, mono.size()); start += hopSize)
    {
        for (std::size_t i = 0; i < frameSize; ++i)
            spectrum[i] = mono[start + i] * window[i];
        dsp::fft (spectrum, false);

        double sum = 0.0, weighted = 0.0, logPower = 0.0, power = 0.0;
        for (std::size_t k = 0; k < bins; ++k)
        {
            magnitude[k] = std::abs (spectrum[k]);
            sum += magnitude[k];
            weighted += magnitude[k] * static_cast<double> (k) * binHz;
            const auto p = magnitude[k] * magnitude[k] + 1e-20;
            logPower += std::log (p);
            power += p;
        }
        energy.push_back (sum);
        centroid.push_back (weighted / std::max (sum, 1e-12));
        flatness.push_back (std::exp (logPower / static_cast<double> (bins)) / (power / static_cast<double> (bins)));

        double running = 0.0;
        std::size_t k = 0;
        for (; k + 1 < bins; ++k)
            if ((running += magnitude[k]) >= 0.85 * sum)
                break;
        rolloff.push_back (static_cast<double> (k) * binHz);
    }
    if (energy.empty())
        return;

    const auto loudest = *std::max_element (energy.begin(), energy.end());
    const auto loud = [&] (std::size_t i) { return energy[i] > loudest * 0.01; };
    const auto loudFrom = [&] (const std::vector<double>& values, std::size_t first)
    {
        std::vector<double> kept;
        for (auto i = first; i < values.size(); ++i)
            if (loud (i))
                kept.push_back (values[i]);
        return kept;
    };
    m.centroidHz = median (loudFrom (centroid, 0));
    m.rolloff85Hz = median (loudFrom (rolloff, 0));
    m.noisiness = median (loudFrom (flatness, 0));

    // Movement of the brightness and the level once the attack is over.
    const auto first = std::min (energy.size(), samples (0.25, sampleRate) / hopSize);
    auto brightness = loudFrom (centroid, first);
    if (brightness.size() <= 8)
        brightness.assign (centroid.begin() + static_cast<std::ptrdiff_t> (first), centroid.end());
    std::vector<double> level (energy.begin() + static_cast<std::ptrdiff_t> (first), energy.end());
    m.brightnessMovement = spread (brightness);
    m.levelMovement = spread (level);

    auto& track = m.brightnessMovement >= m.levelMovement ? brightness : level;
    if (track.size() < 16 || std::max (m.brightnessMovement, m.levelMovement) <= 0.03)
        return;
    std::vector<std::complex<double>> movement (4096);
    const auto average = mean (track);
    for (std::size_t i = 0; i < std::min (track.size(), movement.size()); ++i)
        movement[i] = (track[i] - average) * hann (i, track.size());
    dsp::fft (movement, false);
    const auto stepHz = sampleRate / static_cast<double> (hopSize) / static_cast<double> (movement.size());
    double strongest = -1.0;
    for (std::size_t k = 0; k <= movement.size() / 2; ++k)
    {
        const auto hz = static_cast<double> (k) * stepHz;
        if (hz > 0.2 && hz < 20.0 && std::abs (movement[k]) > strongest)
        {
            strongest = std::abs (movement[k]);
            m.movementRateHz = hz;
        }
    }
}

/** Power spectra of the held note, one value a bin up to half the sample rate. */
struct LongSpectrum
{
    double binHz = 0.0;
    std::vector<double> mid, side;
};

/** Summed over long frames that overlap by half: fine enough to tell low partials apart. */
LongSpectrum longSpectrum (std::span<const double> mid, std::span<const double> side, std::size_t gate,
                           double sampleRate)
{
    constexpr std::size_t longest = 16384, points = 32768;
    LongSpectrum out { sampleRate / static_cast<double> (points), std::vector<double> (points / 2 + 1),
                       std::vector<double> (points / 2 + 1) };

    const auto start = gate > samples (0.2, sampleRate) ? samples (0.1, sampleRate) : 0;
    const auto size = std::min (longest, gate - start);
    std::vector<double> window (size);
    for (std::size_t i = 0; i < size; ++i)
        window[i] = hann (i, size);

    std::vector<std::complex<double>> frame;
    for (auto from = start; size > 0 && from + size <= gate; from += std::max<std::size_t> (1, size / 2))
    {
        // Two real signals in one transform: the mid as its real part, the side as its imaginary.
        frame.assign (points, {});
        for (std::size_t i = 0; i < size; ++i)
            frame[i] = { mid[from + i] * window[i], side[from + i] * window[i] };
        dsp::fft (frame, false);
        for (std::size_t k = 0; k < out.mid.size(); ++k)
        {
            const auto mirrored = std::conj (frame[(points - k) % points]);
            out.mid[k] += 0.25 * std::norm (frame[k] + mirrored);
            out.side[k] += 0.25 * std::norm (frame[k] - mirrored);
        }
    }
    return out;
}

/** How much of the held note is lows and highs, both channels. */
void measureBalance (const LongSpectrum& spectrum, Measurements& m)
{
    double total = 0.0, low = 0.0, high = 0.0;
    for (std::size_t k = 0; k < spectrum.mid.size(); ++k)
    {
        const auto hz = static_cast<double> (k) * spectrum.binHz;
        if (hz < 20.0)
            continue;
        const auto power = spectrum.mid[k] + spectrum.side[k];
        total += power;
        low += hz < 150.0 ? power : 0.0;
        high += hz >= 800.0 ? power : 0.0;
    }
    const auto share = [total] (double part)
    { return std::max (-60.0, 10.0 * std::log10 (std::max (part / std::max (total, 1e-20), 1e-12))); };
    m.lowEndDb = share (low);
    m.highEndDb = share (high);
}

/** The lowest partial within 18 dB of the strongest. Movement smears a partial into a cluster of
    peaks, so it is the strongest peak up to 1.4 times the lowest one. */
std::optional<double> lowestPartial (std::span<const double> power, double binHz)
{
    const auto first = static_cast<std::size_t> (25.0 / binHz);
    const auto limit =
        *std::max_element (power.begin() + static_cast<std::ptrdiff_t> (first), power.end()) * std::pow (10.0, -1.8);
    if (limit <= 0.0)
        return {};
    for (auto k = first; k + 1 < power.size(); ++k)
        if (power[k] >= limit && power[k] >= power[k - 1] && power[k] > power[k + 1])
        {
            const auto end = std::min (power.size(), static_cast<std::size_t> (1.4 * static_cast<double> (k)) + 1);
            const auto cluster = power.subspan (k, end - k);
            const auto strongest = std::max_element (cluster.begin(), cluster.end()) - cluster.begin();
            return static_cast<double> (k + static_cast<std::size_t> (strongest)) * binHz;
        }
    return {};
}

/** The fundamental by autocorrelation, 0.4 s into the note, checked against the whole note. */
std::optional<double> measurePitch (std::span<const double> mono, const LongSpectrum& spectrum, double sampleRate)
{
    const auto from = samples (0.4, sampleRate);
    if (mono.size() < from + 2)
        return {};
    const auto part = mono.subspan (from, std::min<std::size_t> (4096, mono.size() - from));

    const auto shortest = samples (1.0 / 2000.0, sampleRate);
    const auto longest = std::min (samples (1.0 / 40.0, sampleRate), part.size() - 1);
    std::vector<double> correlation (longest + 1, 0.0);
    for (std::size_t lag = 0; lag <= longest; ++lag)
        for (std::size_t i = 0; i + lag < part.size(); ++i)
            correlation[lag] += part[i] * part[i + lag];

    // The correlation shrinks as the lag grows; undo that before asking whether it is a tone.
    const auto isTone = [&] (std::size_t lag)
    {
        const auto size = static_cast<double> (part.size());
        return correlation[lag] * size / (size - static_cast<double> (lag)) > 0.3 * correlation[0];
    };
    // Between lags: whole samples alone are 1 % coarse at 1.7 kHz.
    const auto refined = [&] (std::size_t lag)
    {
        const auto before = correlation[lag - 1], at = correlation[lag], after = correlation[lag + 1];
        const auto curve = before - 2.0 * at + after;
        return sampleRate / (static_cast<double> (lag) + (curve < 0.0 ? 0.5 * (before - after) / curve : 0.0));
    };

    // Search only past the first dip below zero: before it the correlation is still falling from
    // its peak at lag 0, so for a low tone the shortest lag in range would always win. Only true
    // peaks count, not a slope cut off by the end of the range.
    std::size_t dip = 1;
    while (dip < longest && correlation[dip] >= 0.0)
        ++dip;
    std::size_t lag = 0;
    for (auto i = std::max (shortest, dip); i < longest; ++i)
        if (correlation[i] >= correlation[i - 1] && correlation[i] >= correlation[i + 1]
            && (lag == 0 || correlation[i] > correlation[lag]))
            lag = i;
    if (lag == 0)
        return {};

    // A tone repeats after two of its cycles as well as after one: when half the lag is as good, that is it.
    const auto unbiased = [&] (std::size_t i) { return correlation[i] / static_cast<double> (part.size() - i); };
    for (bool halved = true; halved;)
    {
        halved = false;
        const auto middle = 0.5 * static_cast<double> (lag), reach = std::max (1.0, 0.015 * static_cast<double> (lag));
        std::size_t best = 0;
        for (auto i = std::max (shortest, dip); static_cast<double> (i) <= middle + reach && i < lag; ++i)
            if (static_cast<double> (i) >= middle - reach && correlation[i] >= correlation[i - 1]
                && correlation[i] >= correlation[i + 1] && (best == 0 || correlation[i] > correlation[best]))
                best = i;
        if (best != 0 && unbiased (best) >= 0.9 * unbiased (lag))
        {
            lag = best;
            halved = true;
        }
    }

    // Nothing sounds far below a fundamental. Detuned voices cancel theirs for a moment, and a
    // resonant harmonic then wins this one instant: a strong partial below it is the pitch.
    // A sub-oscillator's may lie below the range: then it is an octave of it.
    if (auto partial = lowestPartial (spectrum.mid, spectrum.binHz))
    {
        while (sampleRate / *partial >= static_cast<double> (longest))
            *partial *= 2.0;
        if (*partial < 0.75 * sampleRate / static_cast<double> (lag))
        {
            auto near = samples (0.97 / *partial, sampleRate);
            const auto end = std::min (longest, samples (1.03 / *partial, sampleRate) + 2);
            for (auto i = near; i < end; ++i)
                if (correlation[i] > correlation[near])
                    near = i;
            if (near < end && isTone (near))
                return refined (near);
        }
    }
    return isTone (lag) ? std::optional (refined (lag)) : std::nullopt;
}

/** Where the pitch is while the note is held, every 2.5 ms. */
struct PitchTrack
{
    std::vector<double> cents;  // from the mean
    std::vector<double> weight; // how much each counts; they add up to 1
    std::vector<double> level;
    double stepSeconds = 0.0, windowSeconds = 0.0;
};

/** The fundamental is turned down to 0 Hz and averaged over about three of its cycles, which leaves the
    other partials out: how fast it still turns is how far off the pitch is. */
std::optional<PitchTrack> trackPitch (std::span<const double> held, double pitch, double sampleRate)
{
    constexpr std::size_t fewest = 100; // steps, a quarter of a second
    const auto size = samples (std::max (3.0 / pitch, 0.004), sampleRate);
    const auto hop = std::max<std::size_t> (1, samples (0.0025, sampleRate));
    if (size < 3 || held.size() <= size + fewest * hop)
        return {};
    const auto steps = (held.size() - size - 1) / hop; // between the windows

    std::vector<double> window (size);
    double sum = 0.0;
    for (std::size_t i = 0; i < size; ++i)
        sum += window[i] = hann (i, size);

    PitchTrack track;
    track.stepSeconds = static_cast<double> (hop) / sampleRate;
    track.windowSeconds = static_cast<double> (size) / sampleRate;
    std::vector<std::complex<double>> turned (held.size());
    std::vector<double> hertz (steps);
    auto centre = pitch; // read at one instant, so maybe at the end of a swing: the second pass has the mean
    for (int pass = 0; pass < 2; ++pass)
    {
        for (std::size_t i = 0; i < held.size(); ++i)
            turned[i] = held[i]
                * std::polar (1.0,
                              -2.0 * std::numbers::pi * std::fmod (centre * static_cast<double> (i) / sampleRate, 1.0));
        const auto part = [&] (std::size_t step)
        {
            std::complex<double> total;
            for (std::size_t i = 0; i < size; ++i)
                total += turned[step * hop + i] * window[i];
            return total / sum;
        };

        track.weight.assign (steps, 0.0);
        hertz.assign (steps, 0.0);
        auto before = part (0);
        for (std::size_t k = 0; k < steps; ++k)
        {
            const auto after = part (k + 1);
            const auto step = after * std::conj (before);
            track.weight[k] = std::abs (step);
            hertz[k] = centre + std::arg (step) / (2.0 * std::numbers::pi * track.stepSeconds);
            before = after;
        }

        // 40 dB down the note is over.
        const auto quiet = 1e-4 * *std::max_element (track.weight.begin(), track.weight.end());
        auto end = steps;
        while (end > 0 && track.weight[end - 1] <= quiet)
            --end;
        if (end <= fewest)
            return {};
        track.weight.resize (end);
        hertz.resize (end);

        double total = 0.0, weighted = 0.0;
        for (std::size_t k = 0; k < end; ++k)
        {
            total += track.weight[k];
            weighted += track.weight[k] * hertz[k];
        }
        centre = weighted / total;
        if (! (centre > 0.0))
            return {};
    }

    for (const auto w : track.weight)
        track.level.push_back (std::sqrt (w));
    const auto usual = median (track.weight); // a loud start does not outweigh the rest
    double total = 0.0, average = 0.0;
    for (auto& w : track.weight)
        total += w = std::min (w, usual);
    for (std::size_t k = 0; k < hertz.size(); ++k)
    {
        track.weight[k] /= total;
        track.cents.push_back (1200.0 * std::log2 (std::max (hertz[k] / centre, 0.1)));
        average += track.cents[k] * track.weight[k];
    }
    for (auto& c : track.cents)
        c -= average;
    return track;
}

/** The strongest rate the pitch moves at, between 0.2 and 20 Hz. */
double strongestSwing (const PitchTrack& track)
{
    constexpr std::size_t points = 16384;
    std::vector<std::complex<double>> swing (points);
    for (std::size_t i = 0; i < std::min (track.cents.size(), points); ++i)
        swing[i] = hann (i, track.cents.size()) * track.cents[i] * track.weight[i];
    dsp::fft (swing, false);
    double strongest = -1.0, rate = 0.0;
    for (std::size_t k = 0; k <= points / 2; ++k)
    {
        const auto hz = static_cast<double> (k) / (static_cast<double> (points) * track.stepSeconds);
        if (hz > 0.2 && hz < 20.0 && std::abs (swing[k]) > strongest)
        {
            strongest = std::abs (swing[k]);
            rate = hz;
        }
    }
    return rate;
}

/** Whether the level beats at `rate` or twice that, as two or three detuned voices do. */
bool levelBeats (const PitchTrack& track, double rate)
{
    const auto average = mean (track.level);
    double fade = 0.0;
    std::complex<double> once, twice;
    for (std::size_t i = 0; i < track.level.size(); ++i)
    {
        const auto h = hann (i, track.level.size());
        const auto angle = 2.0 * std::numbers::pi * rate * static_cast<double> (i) * track.stepSeconds;
        fade += h;
        once += std::polar (h, -angle) * (track.level[i] - average);
        twice += std::polar (h, -2.0 * angle) * (track.level[i] - average);
    }
    return 2.0 * std::hypot (std::abs (once), std::abs (twice)) / fade > 0.2 * average;
}

/** How far the pitch swings each way and how often a second: the sine that fits it best. */
void measurePitchMovement (std::span<const double> held, double pitch, double sampleRate, Measurements& m)
{
    const auto track = trackPitch (
        held.subspan (held.size() > samples (0.5, sampleRate) ? samples (0.25, sampleRate) : 0), pitch, sampleRate);
    if (! track)
        return;
    const auto rate = strongestSwing (*track);
    const auto count = track->cents.size();

    std::vector<double> sine (count), cosine (count);
    double sineMean = 0.0, cosineMean = 0.0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto angle = 2.0 * std::numbers::pi * rate * static_cast<double> (i) * track->stepSeconds;
        sine[i] = std::sin (angle);
        cosine[i] = std::cos (angle);
        sineMean += sine[i] * track->weight[i];
        cosineMean += cosine[i] * track->weight[i];
    }
    double ss = 0.0, cc = 0.0, sc = 0.0, ys = 0.0, yc = 0.0, yy = 0.0; // least squares, weighted
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto w = track->weight[i], y = track->cents[i], s = sine[i] - sineMean, c = cosine[i] - cosineMean;
        ss += w * s * s;
        cc += w * c * c;
        sc += w * s * c;
        ys += w * y * s;
        yc += w * y * c;
        yy += w * y * y;
    }
    const auto determinant = ss * cc - sc * sc;
    if (! (determinant > 1e-9))
        return;
    const auto a = (ys * cc - yc * sc) / determinant, b = (yc * ss - ys * sc) / determinant;

    // What averaging over the window took off a swing this fast: the window is far shorter than its cycle.
    const auto u = rate * track->windowSeconds;
    const auto kept = std::sin (std::numbers::pi * u) / (std::numbers::pi * u) / (1.0 - u * u);
    const auto depth = std::hypot (a, b) / kept;
    if (depth < 3.0)
    {
        m.pitchMovementCents = 0.0;
        return;
    }

    // Detuned voices swing the pitch too. Many do it without a pattern, so one sine is a small share of
    // it; two or three have one, but their level beats along with it.
    const auto share = (a * ys + b * yc) / std::max (yy, 1e-12);
    const auto cycles = rate * static_cast<double> (count) * track->stepSeconds;
    if (share < 0.75 || cycles < 2.0 || levelBeats (*track, rate))
        return;
    m.pitchMovementCents = depth;
    m.pitchMovementHz = rate;
}

/** At most `places` decimals, without trailing zeros. */
std::string number (double value, int places)
{
    std::ostringstream out;
    out.imbue (std::locale::classic());
    out << std::fixed << std::setprecision (places) << value;
    auto text = out.str();
    if (text.find ('.') != std::string::npos)
    {
        text.erase (text.find_last_not_of ('0') + 1);
        if (text.back() == '.')
            text.pop_back();
    }
    return text;
}

std::string summarise (const Measurements& m)
{
    const auto c = m.centroidHz, a = m.attackMs, w = m.stereoWidth;
    std::string text = c < 400 ? "very dark"
        : c < 900              ? "dark"
        : c < 1800             ? "warm"
        : c < 4000             ? "bright"
                               : "very bright";
    text += " (centroid " + number (c, 0) + " Hz), ";
    text += a < 10 ? "instant attack" : a < 60 ? "fast attack" : a < 300 ? "soft attack" : "slow swell";
    text += " (" + number (a, 0) + " ms), ";
    text += w < 0.05 ? "mono" : w < 0.3 ? "slightly wide" : w < 0.7 ? "wide" : "very wide";
    text += " (side/mid " + number (w, 3) + "), ";

    if (m.movementRateHz)
    {
        const auto depth = std::max (m.brightnessMovement, m.levelMovement);
        text += depth < 0.1 ? "subtle " : depth < 0.4 ? "moderate " : "strong ";
        text += m.brightnessMovement >= m.levelMovement ? "brightness" : "level";
        text += " movement at ~" + number (*m.movementRateHz, 2) + " Hz";
    }
    else if (! m.pitchMovementHz)
        text += "static";
    if (m.pitchMovementHz)
        text += (m.movementRateHz ? ", " : "") + ("pitch moving " + number (m.pitchMovementCents.value_or (0.0), 0))
            + " cents each way at ~" + number (*m.pitchMovementHz, 2) + " Hz";

    if (m.noisiness > 0.3)
        text += ", noisy";
    text += ", release ~" + number (m.releaseMs, 0) + " ms";
    if (m.clipping)
        text += ", CLIPPING (peak " + number (m.peakDbfs, 1) + " dBFS)";
    return text;
}
} // namespace

Measurements measure (StereoView sound, double holdSeconds, double sampleRate, StereoView timing)
{
    Measurements m;
    double peak = 0.0;
    for (const auto channel : { sound.left, sound.right })
        for (const auto v : channel)
            peak = std::max (peak, std::abs (static_cast<double> (v)));
    if (peak < 1e-6)
    {
        m.silent = true;
        m.summary = "Silent: no audible output. Check oscillator enabled/level, filter cutoff, volume.";
        return m;
    }
    m.peakDbfs = decibels (peak);
    m.clipping = peak > 1.0;

    const auto mid = mix (sound, 1.0), side = mix (sound, -1.0);
    const auto gate = std::min (samples (holdSeconds, sampleRate), mid.size());
    const auto held = std::span (mid).first (gate);

    const auto settled = gate > samples (0.35, sampleRate) ? samples (0.3, sampleRate) : 0;
    m.rmsDb = decibels (rms (held.subspan (settled)));
    m.stereoWidth = rms (std::span (side).first (gate)) / std::max (rms (held), 1e-12);

    measureTiming (timing.left.empty() ? mid : mix (timing, 1.0), gate, sampleRate, m);
    measureSpectrum (mid, gate, sampleRate, m);
    const auto spectrum = longSpectrum (mid, side, gate, sampleRate);
    measureBalance (spectrum, m);
    m.pitchHz = measurePitch (mid, spectrum, sampleRate);
    if (m.pitchHz)
        measurePitchMovement (held, *m.pitchHz, sampleRate, m);
    m.summary = summarise (m);
    return m;
}

} // namespace synombie::ears
