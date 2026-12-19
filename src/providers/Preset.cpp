#include "synombie/providers/Preset.h"

#include <array>

namespace synombie::providers
{

namespace
{
// Models are defaults the user edits: openrouter/auto lets OpenRouter pick, so the default never
// names a model that has been retired. Ollama's default is one that handles tool calls (M2).
// Timeouts: the TDD's 60 s for hosted providers; 180 s for Ollama, whose first call after an idle
// spell loads the model (42 s for qwen2.5:14b on a machine that offloads part of it to the CPU).
constexpr std::array table {
    Preset { "openrouter", "OpenRouter", Wire::openAiChat, "https://openrouter.ai/api/v1", "openrouter/auto",
             "OPENROUTER_API_KEY", 60 },
    Preset { "ollama", "Ollama (local)", Wire::openAiChat, "http://localhost:11434/v1", "qwen2.5:14b", {}, 180 },
};
} // namespace

std::span<const Preset> presets() noexcept
{
    return table;
}

const Preset* findPreset (std::string_view id) noexcept
{
    for (const auto& p : table)
        if (p.id == id)
            return &p;

    return nullptr;
}

} // namespace synombie::providers
