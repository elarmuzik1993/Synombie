// The provider spike as the editor drives it (RDD PRV-02, CHT-03): the call runs off the message
// thread, the reply comes back on it, and closing the plugin mid-call neither hangs nor crashes.
#include "fakes/FakeHttpClient.h"
#include "synombie/engine/ProviderCall.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <memory>
#include <optional>

using synombie::engine::ProviderCall;
using synombie::test::FakeHttpClient;
using namespace std::chrono_literals;

namespace
{
const auto okReply = R"({"choices": [{"message": {"role": "assistant", "content": "Try a detuned saw."}}]})";

struct Outcome
{
    bool ok = false;
    juce::String text;
    bool onMessageThread = false;
};

/** Runs the message loop until `outcome` is set or the time is up. */
bool waitFor (const std::optional<Outcome>& outcome, std::chrono::milliseconds limit)
{
    const auto until = std::chrono::steady_clock::now() + limit;
    while (! outcome.has_value() && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    return outcome.has_value();
}

ProviderCall::Done recordInto (std::optional<Outcome>& outcome)
{
    return [&outcome] (bool ok, const juce::String& text)
    { outcome = Outcome { ok, text, juce::MessageManager::getInstance()->isThisTheMessageThread() }; };
}
} // namespace

TEST_CASE ("a slow provider never blocks the message thread (CHT-03)", "[engine][providers]")
{
    auto fake = std::make_unique<FakeHttpClient> (synombie::agent::HttpResponse { 200, okReply }, 400ms);
    auto* http = fake.get();
    ProviderCall call (std::move (fake));
    std::optional<Outcome> outcome;

    const auto started = std::chrono::steady_clock::now();
    REQUIRE (
        call.send ("ollama", "http://localhost:11434/v1", "qwen2.5:14b", "a dark reese bass", recordInto (outcome)));
    CHECK (std::chrono::steady_clock::now() - started < 50ms); // RDD: no UI stall over 50 ms
    CHECK (call.isBusy());
    CHECK_FALSE (call.send ("ollama", "x", "y", "one at a time", {}));

    REQUIRE (waitFor (outcome, 5s));
    CHECK (outcome->ok);
    CHECK (outcome->text == "Try a detuned saw.");
    CHECK (outcome->onMessageThread);
    CHECK_FALSE (call.isBusy());
    CHECK (http->requests().size() == 1);
}

TEST_CASE ("a failure arrives as one plain sentence", "[engine][providers]")
{
    ProviderCall call (std::make_unique<FakeHttpClient> (synombie::agent::HttpResponse { 0, {} }));
    std::optional<Outcome> outcome;

    REQUIRE (call.send ("ollama", "http://localhost:11434/v1", "qwen2.5:14b", "hello", recordInto (outcome)));
    REQUIRE (waitFor (outcome, 5s));
    CHECK_FALSE (outcome->ok);
    CHECK_THAT (outcome->text.toStdString(), Catch::Matchers::ContainsSubstring ("Could not reach"));
}

TEST_CASE ("closing mid-call cancels it and drops the late reply", "[engine][providers]")
{
    auto fake = std::make_unique<FakeHttpClient> (synombie::agent::HttpResponse { 200, okReply }, 30s);
    const auto wasCancelled = fake->cancelledFlag(); // the fake dies with `call`
    std::optional<Outcome> outcome;

    auto call = std::make_unique<ProviderCall> (std::move (fake));
    REQUIRE (call->send ("ollama", "http://localhost:11434/v1", "qwen2.5:14b", "hello", recordInto (outcome)));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

    const auto closing = std::chrono::steady_clock::now();
    call.reset(); // the editor or plugin closing: cancels the 30 s call and joins its thread
    CHECK (std::chrono::steady_clock::now() - closing < 1s);

    CHECK (wasCancelled->load());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    CHECK_FALSE (outcome.has_value()); // the owner was gone, so `done` never ran
}

TEST_CASE ("an unknown preset sends nothing; choices list every preset", "[engine][providers]")
{
    auto fake = std::make_unique<FakeHttpClient>();
    auto* http = fake.get();
    ProviderCall call (std::move (fake));

    CHECK_FALSE (call.send ("lmstudio", "x", "y", "hello", {}));
    CHECK (http->requests().empty());

    const auto choices = ProviderCall::choices();
    REQUIRE (choices.size() == 4);
    CHECK (choices[2].id == "claude");
    CHECK (choices[3].keyVariable == "GEMINI_API_KEY");
    CHECK (choices[0].id == "openrouter");
    CHECK (choices[0].keyVariable == "OPENROUTER_API_KEY");
    CHECK (choices[1].id == "ollama");
    CHECK (choices[1].keyVariable.isEmpty());
}
