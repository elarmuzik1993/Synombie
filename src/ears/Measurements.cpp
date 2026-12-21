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

/** The fundamental by autocorrelation, 0.4 s into the note. */
std::optional<double> measurePitch (std::span<const double> mono, double sampleRate)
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

    // Search only past the first dip below zero: before it the correlation is still falling from
    // its peak at lag 0, so for a low tone the shortest lag in range would always win.
    std::size_t dip = 1;
    while (dip < longest && correlation[dip] >= 0.0)
        ++dip;
    const auto start = std::max (shortest, dip);
    if (start >= longest)
        return {};
    auto lag = start;
    for (auto i = start; i < longest; ++i)
        if (correlation[i] > correlation[lag])
            lag = i;

    // The correlation shrinks as the lag grows; undo that before asking whether it is a tone.
    const auto size = static_cast<double> (part.size());
    if (correlation[lag] * size / (size - static_cast<double> (lag)) <= 0.3 * correlation[0])
        return {};

    // Between lags: whole samples alone are 1 % coarse at 1.7 kHz.
    const auto before = correlation[lag - 1], at = correlation[lag], after = correlation[lag + 1];
    const auto curve = before - 2.0 * at + after;
    return sampleRate / (static_cast<double> (lag) + (curve < 0.0 ? 0.5 * (before - after) / curve : 0.0));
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
    else
        text += "static";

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
    m.pitchHz = measurePitch (mid, sampleRate);
    m.summary = summarise (m);
    return m;
}

} // namespace synombie::ears
