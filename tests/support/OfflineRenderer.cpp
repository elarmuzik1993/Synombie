#include "support/OfflineRenderer.h"
#include "support/AllocationTracker.h"

#include <algorithm>
#include <chrono>

namespace synombie::test
{

RenderResult renderOffline (juce::AudioProcessor& processor, const juce::AudioBuffer<float>& input,
                            const RenderSettings& settings)
{
    jassert (! settings.blockSizes.empty());

    const auto maxBlock = *std::max_element (settings.blockSizes.begin(), settings.blockSizes.end());
    const auto numIn = processor.getTotalNumInputChannels();
    const auto numOut = processor.getTotalNumOutputChannels();
    const auto numChannels = std::max (numIn, numOut);
    const auto numSamples = input.getNumSamples();

    processor.setRateAndBufferSizeDetails (settings.sampleRate, maxBlock);
    processor.prepareToPlay (settings.sampleRate, maxBlock);

    RenderResult result;
    result.output.setSize (numOut, numSamples);
    result.output.clear();

    juce::AudioBuffer<float> block (numChannels, maxBlock);
    juce::MidiBuffer midi;
    midi.ensureSize (256);

    std::size_t blockIndex = 0;

    for (int start = 0; start < numSamples;)
    {
        const auto size = std::min (settings.blockSizes[blockIndex++ % settings.blockSizes.size()], numSamples - start);

        if (settings.beforeBlock)
            settings.beforeBlock (start);

        block.setSize (numChannels, size, false, false, true); // never reallocates
        block.clear();

        for (int ch = 0; ch < std::min (numIn, input.getNumChannels()); ++ch)
            block.copyFrom (ch, 0, input, ch, start, size);

        for (const auto& event : settings.midi)
            if (event.sample >= start && event.sample < start + size)
                midi.addEvent (event.message, event.sample - start);

        std::chrono::duration<double> blockTime {};
        {
            ScopedAllocationCounter allocations;
            const auto began = std::chrono::steady_clock::now();
            processor.processBlock (block, midi);
            blockTime = std::chrono::steady_clock::now() - began;
            result.allocationsInProcessBlock += allocations.count() + allocations.frees();
        }

        result.blockSeconds.push_back (blockTime.count());
        midi.clear();

        for (int ch = 0; ch < numOut; ++ch)
            result.output.copyFrom (ch, start, block, ch, 0, size);

        start += size;
    }

    processor.releaseResources();
    return result;
}

juce::AudioBuffer<float> silence (int numSamples)
{
    juce::AudioBuffer<float> buffer (2, numSamples);
    buffer.clear();
    return buffer;
}

} // namespace synombie::test
