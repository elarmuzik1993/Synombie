// The network, its lengths, gains and damping are Reverb2.h's of sst-effects (Copyright 2018-2023,
// various authors, GPL-3.0-or-later; https://github.com/surge-synthesizer/sst-effects), rewritten
// for this engine: see NOTICE.
#include "synombie/dsp/Reverb.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace synombie::dsp
{

namespace
{
// Milliseconds at size 0.5, where the original's room size is 0.
constexpr std::array<double, 4> diffuserMs { 4.76, 6.81, 10.13, 16.72 };
constexpr std::array<std::array<double, 2>, 4> allPassMs {
    { { 38.2, 53.4 }, { 44.0, 41.0 }, { 48.3, 60.5 }, { 38.9, 42.2 } }
};
constexpr std::array<double, 4> delayMs { 178.8, 126.5, 106.1, 139.4 };
constexpr std::array<double, 4> leftTapMs { 80.3, 59.3, 97.7, 122.6 };
constexpr std::array<double, 4> rightTapMs { 35.5, 101.6, 73.9, 80.3 };
constexpr std::array<float, 4> tapGain { 1.5f / 4.0f, 1.2f / 4.0f, 1.0f / 4.0f, 0.8f / 4.0f };

constexpr double largestScale = 2.0;
// Once round at size 0.5: the delays' 0.5508 s and the all-passes' 0.3665 s. The original counts
// the delays alone, so its decay knob rings about 1.7 times longer than it says.
constexpr double loopSeconds = 0.9173;
constexpr float diffusion = 0.7f;
constexpr double modulationMs = 2.5, modulationHz = 0.25;
constexpr double lowDamping = 0.04;

/** A one-pole's coefficient, given at 48 kHz, for the same cutoff at another rate. */
double poleAt (double pole, double sampleRate)
{
    return std::pow (pole, 48000.0 / sampleRate);
}
} // namespace

void Reverb::Line::prepare (double longest)
{
    const auto size = std::bit_ceil (static_cast<std::size_t> (std::ceil (longest)) + 4);
    data.assign (size, 0.0f);
    mask = size - 1;
}

float Reverb::Line::whole (std::size_t at, double back) const noexcept
{
    return data[(at - static_cast<std::size_t> (back)) & mask];
}

float Reverb::Line::between (std::size_t at, double back) const noexcept
{
    const auto steps = static_cast<std::size_t> (back);
    const auto fraction = static_cast<float> (back - static_cast<double> (steps));
    return data[(at - steps) & mask] * (1.0f - fraction) + data[(at - steps - 1) & mask] * fraction;
}

void Reverb::prepare (double rate)
{
    sampleRate = rate > 0.0 ? rate : 48000.0;
    glideSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.02)));
    sizeSamples = 10 * glideSamples;
    const auto samples = [this] (double ms) { return ms * sampleRate / 1000.0; };

    preDelay.prepare (samples (preDelayMs));
    preDelay.from = preDelay.to = std::max (1.0, std::floor (samples (preDelayMs)));
    for (std::size_t i = 0; i < diffusers.size(); ++i)
        diffusers[i].prepare (samples (diffuserMs[i] * largestScale));
    for (std::size_t b = 0; b < blocks.size(); ++b)
    {
        for (std::size_t i = 0; i < 2; ++i)
            blocks[b].allPasses[i].prepare (samples (allPassMs[b][i] * largestScale));
        blocks[b].delay.prepare (samples (delayMs[b] * largestScale + modulationMs));
    }

    const auto turn = 2.0 * std::numbers::pi * modulationHz / sampleRate;
    turnSine = std::sin (turn);
    turnCosine = std::cos (turn);
    lowPole = static_cast<float> (poleAt (1.0 - lowDamping, sampleRate));
    reset();
}

void Reverb::reset() noexcept
{
    const auto clear = [] (Line& line) { std::fill (line.data.begin(), line.data.end(), 0.0f); };
    clear (preDelay);
    for (auto& line : diffusers)
        clear (line);
    for (auto& block : blocks)
    {
        for (auto& line : block.allPasses)
            clear (line);
        clear (block.delay);
        block.high = block.low = 0.0f;
    }
    now = 0;
    loop = 0.0f;
    sine = 0.0;
    cosine = 1.0;
    started = false;
}

double Reverb::ringMs (const ReverbSettings& s) noexcept
{
    constexpr double longestAllPassMs = 60.5;
    const auto scale = std::exp2 (2.0 * std::clamp (s.size, 0.0, 1.0) - 1.0);
    return std::max (s.decayMs,
                     longestAllPassMs * scale * std::log (0.001) / std::log (static_cast<double> (diffusion)));
}

void Reverb::aimLengths (double scale) noexcept
{
    // From wherever a change under way has got to, to whole samples.
    const auto at = moved.value;
    const auto aim = [&] (auto& length, double ms)
    {
        length.from = length.length (at);
        length.to = std::max (1.0, std::floor (ms * scale * sampleRate / 1000.0));
    };
    for (std::size_t i = 0; i < diffusers.size(); ++i)
        aim (diffusers[i], diffuserMs[i]);
    for (std::size_t b = 0; b < blocks.size(); ++b)
    {
        for (std::size_t i = 0; i < 2; ++i)
            aim (blocks[b].allPasses[i], allPassMs[b][i]);
        aim (blocks[b].delay, delayMs[b]);
        aim (blocks[b].left, leftTapMs[b]);
        aim (blocks[b].right, rightTapMs[b]);
    }
    moved.jump (0.0);
    moved.aim (1.0, sizeSamples);
}

float Reverb::allPass (Line& line, std::size_t at, double through, bool moving, float in, float coefficient) noexcept
{
    const auto back = line.length (through);
    const auto old = moving ? line.between (at, back) : line.whole (at, back);
    const auto kept = in - coefficient * old;
    line.data[at & line.mask] = kept;
    return old + coefficient * kept;
}

void Reverb::process (const ReverbSettings& s, float* left, float* right, int numSamples) noexcept
{
    if (preDelay.data.empty() || numSamples <= 0)
        return;

    const auto size = std::clamp (s.size, 0.0, 1.0);
    const auto scale = std::exp2 (2.0 * size - 1.0);
    const auto send = [this] (LinearGlide& glide, double target)
    {
        if (started)
            glide.aim (target, glideSamples);
        else
            glide.jump (target);
    };
    // Each block turns the loop down by a quarter of what one time round has to.
    send (decay, std::pow (0.001, loopSeconds * scale / (4.0 * std::max (s.decayMs, 1.0) / 1000.0)));
    send (highPole, poleAt (std::clamp (0.8 * s.damping, 0.01, 0.99), sampleRate));
    send (mix, std::clamp (s.mix, 0.0, 1.0));
    if (! started || size < sizeTarget || size > sizeTarget)
    {
        sizeTarget = size;
        aimLengths (scale);
        if (! started)
            moved.jump (1.0);
    }
    started = true;

    const auto depth = modulationMs * sampleRate / 1000.0;
    for (int i = 0; i < numSamples; ++i)
    {
        const auto moving = moved.remaining > 0;
        const auto through = moved.value;

        auto in = 0.5f * (left[i] + right[i]);
        in = std::isfinite (in) ? std::clamp (in, -1.0e6f, 1.0e6f) : 0.0f; // R36: nothing bad goes round
        preDelay.data[now & preDelay.mask] = in;
        in = preDelay.whole (now, preDelay.to);
        for (auto& line : diffusers)
            in = allPass (line, now, through, moving, in, diffusion);

        const std::array<double, 4> sway { sine, -cosine, -sine, cosine };
        const auto high = static_cast<float> (highPole.value), turnDown = static_cast<float> (decay.value);
        auto x = loop;
        float wetLeft = 0.0f, wetRight = 0.0f;
        for (std::size_t b = 0; b < blocks.size(); ++b)
        {
            auto& block = blocks[b];
            x += in;
            for (auto& line : block.allPasses)
                x = allPass (line, now, through, moving, x, diffusion);

            block.high = block.high * high + x * (1.0f - high);
            block.low = block.low * lowPole + block.high * (1.0f - lowPole);
            x = block.high - block.low;

            const auto tap = [&] (const Tap& t)
            {
                const auto back = t.length (through);
                return moving ? block.delay.between (now, back) : block.delay.whole (now, back);
            };
            wetLeft += tap (block.left) * tapGain[b];
            wetRight += tap (block.right) * tapGain[b];

            const auto out = block.delay.between (now, block.delay.length (through) - depth * sway[b]);
            block.delay.data[now & block.delay.mask] = x;
            x = out * turnDown;
        }
        loop = x;

        const auto wet = static_cast<float> (mix.value), dry = 1.0f - 0.5f * wet;
        left[i] = left[i] * dry + wetLeft * wet;
        right[i] = right[i] * dry + wetRight * wet;

        ++now;
        const auto turned = sine * turnCosine + cosine * turnSine;
        cosine = cosine * turnCosine - sine * turnSine;
        sine = turned;
        decay.advance (1);
        highPole.advance (1);
        mix.advance (1);
        moved.advance (1);
    }

    // The turning pair stays on its circle, whatever rounding does over hours.
    const auto radius = std::sqrt (sine * sine + cosine * cosine);
    sine /= radius;
    cosine /= radius;
}

} // namespace synombie::dsp
