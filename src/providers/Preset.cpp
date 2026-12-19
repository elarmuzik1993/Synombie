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
// Claude gets 120 s: Opus thinks before it answers. Gemini goes through Google's OpenAI-compatible
// endpoint, so it needs no adapter of its own.
constexpr std::array table {
    Preset { "openrouter", "OpenRouter", Wire::openAiChat, "https://openrouter.ai/api/v1", "openrouter/auto",
             "OPENROUTER_API_KEY", 60 },
    Preset { "ollama", "Ollama (local)", Wire::openAiChat, "http://localhost:11434/v1", "qwen2.5:14b", {}, 180 },
    Preset { "claude", "Claude", Wire::anthropicMessages, "https://api.anthropic.com/v1", "claude-opus-5-5",
             "ANTHROPIC_API_KEY", 120 },
    Preset { "gemini", "Gemini", Wire::openAiChat, "https://generativelanguage.googleapis.com/v1beta/openai",
             "gemini-3.8-flash", "GEMINI_API_KEY", 60 },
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
