#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <optional>

namespace synombie::test
{

/** 32-bit float WAV, so reference renders keep full precision and open in any audio editor. */
bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate);
std::optional<juce::AudioBuffer<float>> readWav (const juce::File& file);

} // namespace synombie::test
