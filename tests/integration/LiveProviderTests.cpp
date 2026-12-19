// Live calls to real providers through the whole chain (ProviderCall, agent, net::JuceHttpClient):
// the M0 gate's "one real turn through OpenRouter and Ollama". Hidden ([.live]): never run by
// ctest or CI, since they need a running Ollama or a paid key. Run them by hand:
//   synombie_engine_tests "[.live]"
// Hosted ones ("[.live][hosted]") run for each key set: OPENROUTER_API_KEY, ANTHROPIC_API_KEY,
// GEMINI_API_KEY, and cost a fraction of a cent each.
#include "synombie/engine/ProviderCall.h"
#include "synombie/net/JuceHttpClient.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <optional>

using synombie::engine::ProviderCall;

namespace
{
struct Outcome
{
    bool ok = false;
    juce::String text;
};

Outcome callLive (const juce::String& presetId, const juce::String& model = {})
{
    ProviderCall call (std::make_unique<synombie::net::JuceHttpClient>());
    std::optional<Outcome> outcome;

    juce::String baseUrl, chosenModel = model;
    for (const auto& c : ProviderCall::choices())
        if (c.id == presetId)
        {
            baseUrl = c.baseUrl;
            if (chosenModel.isEmpty())
                chosenModel = c.model;
        }

    REQUIRE (call.send (presetId, baseUrl, chosenModel, "Reply with exactly one word: ready",
                        [&outcome] (bool ok, const juce::String& text) { outcome = Outcome { ok, text }; }));

    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (200);
    while (! outcome.has_value() && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);

    REQUIRE (outcome.has_value());
    return *outcome;
}
} // namespace

TEST_CASE ("live: one real call to the local Ollama", "[.live][ollama]")
{
    const auto outcome = callLive ("ollama");
    INFO (outcome.text);
    CHECK (outcome.ok);
    CHECK (outcome.text.containsIgnoreCase ("ready"));
}

TEST_CASE ("live: one real call to a hosted provider", "[.live][hosted]")
{
    const auto [presetId, keyVariable] = GENERATE (table<const char*, const char*> ({
        { "openrouter", "OPENROUTER_API_KEY" },
        { "claude", "ANTHROPIC_API_KEY" },
        { "gemini", "GEMINI_API_KEY" },
    }));
    INFO (presetId);

    if (juce::SystemStats::getEnvironmentVariable (keyVariable, {}).isEmpty())
        SKIP (keyVariable << " is not set");

    const auto outcome = callLive (presetId);
    INFO (outcome.text);
    CHECK (outcome.ok);
    CHECK (outcome.text.containsIgnoreCase ("ready"));
}
