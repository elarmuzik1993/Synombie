#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstddef>
#include <functional>
#include <vector>

namespace synombie::test
{

struct RenderSettings
{
    double sampleRate = 48000.0;

    /** Block sizes used in turn, cycling, so a render also covers hosts with irregular
        blocks. The largest is passed to prepareToPlay(). */
    std::vector<int> blockSizes { 512 };

    /** Called before each block with the index of its first sample, outside the audio callback:
        automate parameters from here. */
    std::function<void (int firstSample)> beforeBlock;
};

struct RenderResult
{
    juce::AudioBuffer<float> output;

    /** Heap allocations made inside processBlock(); a real-time-safe processor makes none. */
    std::size_t allocationsInProcessBlock = 0;
};

/** Faster-than-real-time, deterministic offline render: prepares the processor, pushes `input`
    through processBlock() in blocks, then releases it. No audio device, no host, no threads. */
RenderResult renderOffline (juce::AudioProcessor& processor, const juce::AudioBuffer<float>& input,
                            const RenderSettings& settings = {});

} // namespace synombie::test
