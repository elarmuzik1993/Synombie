#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace synombie::engine::params
{

// Parameter IDs are part of saved state and host automation: never rename or renumber one.
// They follow the schema in the TDD: dotted paths with the unit in the name.
inline const juce::ParameterID masterVolume { "master.volume_db", 1 };

inline constexpr float masterVolumeMinDb = -60.0f;
inline constexpr float masterVolumeMaxDb = 6.0f;
inline constexpr float masterVolumeDefaultDb = -6.0f;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

} // namespace synombie::engine::params
