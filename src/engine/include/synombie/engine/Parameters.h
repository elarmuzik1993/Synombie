#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace synombie::engine::params
{

// Parameter IDs are part of saved state and host automation: never rename or renumber one.
inline const juce::ParameterID gain { "gain", 1 };

inline constexpr float gainMinDb = -60.0f;
inline constexpr float gainMaxDb = 12.0f;
inline constexpr float gainDefaultDb = 0.0f;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

} // namespace synombie::engine::params
