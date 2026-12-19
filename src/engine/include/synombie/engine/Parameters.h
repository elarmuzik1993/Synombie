#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <string_view>

namespace synombie::engine::params
{

/** The host parameter for a schema id. Ids are part of saved state and host automation: never
    rename or renumber one (they live only in `schema`, RDD SCH-01). */
juce::ParameterID idFor (std::string_view schemaId);

/** One host parameter per schema row, in table order and grouped by the id's group (osc1, filter,
    master...), each with the row's range, scale, unit and default. Message thread. */
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

} // namespace synombie::engine::params
