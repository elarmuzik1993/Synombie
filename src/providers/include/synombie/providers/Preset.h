#pragma once

#include <span>
#include <string_view>

namespace synombie::providers
{

/** The wire format a provider speaks (TDD "Agent loop and provider adapters"). M0 builds the
    OpenAI-compatible one; the Anthropic Messages adapter (PRV-01) follows in M2. */
enum class Wire
{
    openAiChat
};

/** A provider preset (RDD PRV-02): where to send a chat and which model to ask. The base URL and
    the model are defaults the user may edit. Immutable; any thread. */
struct Preset
{
    std::string_view id;   // stable: settings and turn logs name presets by it
    std::string_view name; // shown in the provider menu
    Wire wire = Wire::openAiChat;
    std::string_view baseUrl; // without a trailing slash; the adapter adds its path
    std::string_view defaultModel;
    std::string_view keyVariable; // M0: the environment variable holding the API key; empty when none is needed
    int timeoutSeconds = 60;      // per request. Local models get longer: the first call loads the model
};

/** Every preset, in menu order: OpenRouter, Ollama. LM Studio, Gemini and Claude join in M2. */
std::span<const Preset> presets() noexcept;

/** The preset with this id, or nullptr. */
const Preset* findPreset (std::string_view id) noexcept;

} // namespace synombie::providers
