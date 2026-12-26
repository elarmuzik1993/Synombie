#include "synombie/engine/Parameters.h"

#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"
#include "synombie/schema/ValueText.h"

#include <memory>

namespace synombie::engine::params
{

namespace
{
juce::String toString (std::string_view s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}

std::unique_ptr<juce::RangedAudioParameter> makeParameter (const schema::ParamSpec& spec)
{
    const auto id = idFor (spec.id);
    const auto name = toString (schema::fullName (spec)); // what automation lanes show; the id is what they save

    // The table outlives every parameter, so the lambdas hold a pointer to its row. Text both ways
    // is the schema's (`8.00 kHz`, `2.1k`), the same in hosts and on the knob page; it carries
    // the unit, so there is no separate label. Text that is no value gives the default.
    const auto* row = &spec;
    const auto toText = [row] (double v) { return toString (schema::formatValue (*row, v)); };
    const auto fromText = [row] (const juce::String& typed)
    { return schema::parseValue (*row, typed.toStdString()).value_or (row->defaultValue); };

    switch (spec.kind)
    {
        case schema::Kind::boolean:
            return std::make_unique<juce::AudioParameterBool> (
                id, name, spec.defaultValue >= 0.5,
                juce::AudioParameterBoolAttributes {}
                    .withStringFromValueFunction ([toText] (bool v, int) { return toText (v ? 1.0 : 0.0); })
                    .withValueFromStringFunction ([fromText] (const juce::String& s) { return fromText (s) >= 0.5; }));

        case schema::Kind::choice:
        {
            juce::StringArray options;
            for (std::size_t i = 0; i < spec.options.size(); ++i)
                options.add (toString (schema::optionName (spec, i)));
            return std::make_unique<juce::AudioParameterChoice> (
                id, name, options, static_cast<int> (spec.defaultValue),
                juce::AudioParameterChoiceAttributes {}
                    .withStringFromValueFunction ([toText] (int v, int) { return toText (v); })
                    .withValueFromStringFunction ([fromText] (const juce::String& s)
                                                  { return static_cast<int> (fromText (s)); }));
        }

        case schema::Kind::integer:
            return std::make_unique<juce::AudioParameterInt> (
                id, name, static_cast<int> (spec.minimum), static_cast<int> (spec.maximum),
                static_cast<int> (spec.defaultValue),
                juce::AudioParameterIntAttributes {}
                    .withStringFromValueFunction ([toText] (int v, int) { return toText (v); })
                    .withValueFromStringFunction ([fromText] (const juce::String& s)
                                                  { return static_cast<int> (fromText (s)); }));

        case schema::Kind::floating:
            break;
    }

    // The schema's own mapping, so host automation, the knob page and modulation agree on what
    // 0..1 means (log for frequencies and times).
    juce::NormalisableRange<float> range {
        static_cast<float> (spec.minimum), static_cast<float> (spec.maximum),
        [row] (float, float, float normalised) { return static_cast<float> (row->fromNormalised (normalised)); },
        [row] (float, float, float value) { return static_cast<float> (row->toNormalised (value)); },
        [row] (float, float, float value) { return static_cast<float> (row->snap (value)); }
    };

    return std::make_unique<juce::AudioParameterFloat> (
        id, name, range, static_cast<float> (spec.defaultValue),
        juce::AudioParameterFloatAttributes {}
            .withStringFromValueFunction ([toText] (float v, int) { return toText (v); })
            .withValueFromStringFunction ([fromText] (const juce::String& s)
                                          { return static_cast<float> (fromText (s)); }));
}
} // namespace

juce::ParameterID idFor (std::string_view schemaId)
{
    return { toString (schemaId), 1 };
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    std::unique_ptr<juce::AudioProcessorParameterGroup> group;

    auto flush = [&]
    {
        if (group != nullptr)
            layout.add (std::move (group));
    };

    for (const auto& spec : schema::parameters())
    {
        const auto groupId = toString (spec.group());

        if (group == nullptr || group->getID() != groupId)
        {
            flush();
            group = std::make_unique<juce::AudioProcessorParameterGroup> (
                groupId, toString (schema::groupName (spec.group())), " ");
        }

        group->addChild (makeParameter (spec));
    }

    flush();
    return layout;
}

} // namespace synombie::engine::params
