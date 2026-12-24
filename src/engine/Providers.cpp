#include "synombie/engine/Providers.h"

#include "synombie/providers/Preset.h"

#include <string_view>

namespace synombie::engine
{

namespace
{
juce::String toString (std::string_view s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}

juce::String keyFrom (std::string_view variable)
{
    return variable.empty() ? juce::String() : juce::SystemStats::getEnvironmentVariable (toString (variable), {});
}
} // namespace

std::vector<ProviderChoice> providerChoices()
{
    std::vector<ProviderChoice> out;
    for (const auto& p : providers::presets())
        out.push_back ({ toString (p.id), toString (p.name), toString (p.baseUrl), toString (p.defaultModel),
                         toString (p.keyVariable), keyFrom (p.keyVariable).isNotEmpty() });
    return out;
}

agent::Connection connectionTo (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model)
{
    const auto* preset = providers::findPreset (presetId.toStdString());
    if (preset == nullptr)
        return {};
    return { preset, baseUrl.trim().toStdString(), model.trim().toStdString(),
             keyFrom (preset->keyVariable).toStdString() };
}

} // namespace synombie::engine
