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
} // namespace

juce::String keyFromEnvironment (std::string_view variable)
{
    return variable.empty() ? juce::String() : juce::SystemStats::getEnvironmentVariable (toString (variable), {});
}

std::vector<ProviderChoice> providerChoices()
{
    std::vector<ProviderChoice> out;
    for (const auto& p : providers::presets())
        out.push_back ({ toString (p.id), toString (p.name), toString (p.baseUrl), toString (p.defaultModel),
                         toString (p.keyVariable), keyFromEnvironment (p.keyVariable).isNotEmpty() });
    return out;
}

agent::Connection connectionTo (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model)
{
    const auto* preset = providers::findPreset (presetId.toStdString());
    if (preset == nullptr)
        return {};
    return { preset, baseUrl.trim().toStdString(), model.trim().toStdString() };
}

} // namespace synombie::engine
