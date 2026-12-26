#include "synombie/dsp/Delay.h"

#include <algorithm>
#include <cmath>

namespace synombie::dsp
{

void Delay::prepare (double rate)
{
    sampleRate = rate > 0.0 ? rate : 48000.0;
    glideSamples = std::max (1, static_cast<int> (std::lround (sampleRate * 0.02)));
    // Two spare: the sample being written, and the neighbour read between samples.
    const auto length = static_cast<std::size_t> (std::ceil (sampleRate * maxDelayMs / 1000.0)) + 2;
    for (auto& line : lines)
        line.assign (length, 0.0f);
    reset();
}

void Delay::reset() noexcept
{
    for (auto& line : lines)
        std::fill (line.begin(), line.end(), 0.0f);
    writeAt = 0;
    started = false;
}

void Delay::process (const DelaySettings& s, float* left, float* right, int numSamples) noexcept
{
    const auto length = lines[0].size();
    if (length < 3 || numSamples <= 0)
        return;

    const auto longest = static_cast<double> (length - 2);
    // The prototype's max(1, int(ms * sr / 1000)).
    const auto samples = std::clamp (std::floor (s.timeMs * sampleRate / 1000.0), 1.0, longest);
    const auto send = [this] (LinearGlide& glide, double target)
    {
        if (started)
            glide.aim (target, glideSamples);
        else
            glide.jump (target);
    };
    send (octaves, std::log2 (samples));
    send (feedback, std::clamp (s.feedback, 0.0, maxDelayFeedback));
    send (mix, std::clamp (s.mix, 0.0, 1.0));
    started = true;

    const std::array<float*, 2> channels { left, right };
    for (int i = 0; i < numSamples; ++i)
    {
        const auto moving = octaves.remaining > 0;
        const auto distance = moving ? std::clamp (std::exp2 (octaves.value), 1.0, longest) : samples;
        const auto whole = std::floor (distance);
        const auto fraction = distance - whole;
        const auto back = static_cast<std::size_t> (whole);
        const auto nearest = writeAt >= back ? writeAt - back : writeAt + length - back;
        const auto next = nearest > 0 ? nearest - 1 : length - 1;

        for (std::size_t ch = 0; ch < 2; ++ch)
        {
            auto& line = lines[ch];
            const auto in = static_cast<double> (channels[ch][i]);
            const auto echo =
                static_cast<double> (line[nearest]) * (1.0 - fraction) + static_cast<double> (line[next]) * fraction;
            const auto kept = in + feedback.value * echo;
            line[writeAt] = std::isfinite (kept) ? static_cast<float> (std::clamp (kept, -1.0e6, 1.0e6)) : 0.0f; // R36
            channels[ch][i] = static_cast<float> (in * (1.0 - 0.5 * mix.value) + echo * mix.value);
        }

        writeAt = writeAt + 1 < length ? writeAt + 1 : 0;
        octaves.advance (1);
        feedback.advance (1);
        mix.advance (1);
    }
}

} // namespace synombie::dsp
