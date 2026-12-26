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

    /** MIDI to play, each event at its absolute sample position. The renderer hands every block
        the events that fall inside it, at their offset in that block. */
    struct MidiEvent
    {
        int sample = 0;
        juce::MidiMessage message;
    };
    std::vector<MidiEvent> midi;
};

struct RenderResult
{
    juce::AudioBuffer<float> output;

    /** Heap allocations and frees made inside processBlock(); a real-time-safe processor makes
        none (AUDIO-THREAD.md R01, R90). */
    std::size_t allocationsInProcessBlock = 0;

    /** How long each processBlock() took, in seconds. */
    std::vector<double> blockSeconds;
};

/** Faster-than-real-time, deterministic offline render: prepares the processor, pushes `input`
    through processBlock() in blocks, then releases it. No audio device, no host, no threads.
    For an instrument, `input` only sets the length: see silence(). */
RenderResult renderOffline (juce::AudioProcessor& processor, const juce::AudioBuffer<float>& input,
                            const RenderSettings& settings = {});

/** A silent stereo buffer: the input for rendering an instrument, which has no input bus. */
juce::AudioBuffer<float> silence (int numSamples);

} // namespace synombie::test
