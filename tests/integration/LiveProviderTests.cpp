// Live chat turns with real providers through the whole chain (ChatWorker, agent, the tools,
// net::JuceHttpClient): one message that must change the sound. Hidden ([.live]): never run by ctest
// or CI, since they need a running Ollama or a paid key. Run them by hand:
//   synombie_engine_tests "[.live]"
// Hosted ones ("[.live][hosted]") run for each key set: OPENROUTER_API_KEY, ANTHROPIC_API_KEY,
// GEMINI_API_KEY, and cost a few cents at most each.
#include "synombie/engine/Providers.h"
#include "synombie/engine/SynthProcessor.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <optional>

using namespace synombie;

namespace
{
void turnLive (const juce::String& presetId)
{
    engine::SynthProcessor processor;
    std::optional<engine::ChatWorker::Reply> reply;

    for (const auto& c : engine::providerChoices())
        if (c.id == presetId)
            REQUIRE (processor.getChat().send (c.id, c.baseUrl, c.model, "Set the filter cutoff to exactly 900 Hz.",
                                               [&reply] (const engine::ChatWorker::Reply& r) { reply = r; }));

    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (320); // the budget and one more request
    while (! reply && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);

    REQUIRE (reply.has_value());
    INFO (reply->text << " / " << reply->note);
    CHECK (reply->ok);
    CHECK_FALSE (reply->changes.empty());
    CHECK (processor.getPatchBinding().patch().state().value ("filter.cutoff_hz") == Catch::Approx (900.0));
}
} // namespace

TEST_CASE ("live: one chat turn with the local Ollama", "[.live][ollama]")
{
    turnLive ("ollama");
}

TEST_CASE ("live: one chat turn with a hosted provider", "[.live][hosted]")
{
    const auto [presetId, keyVariable] = GENERATE (table<const char*, const char*> ({
        { "openrouter", "OPENROUTER_API_KEY" },
        { "claude", "ANTHROPIC_API_KEY" },
        { "gemini", "GEMINI_API_KEY" },
    }));
    INFO (presetId);

    if (juce::SystemStats::getEnvironmentVariable (keyVariable, {}).isEmpty())
        SKIP (keyVariable << " is not set");

    turnLive (presetId);
}
