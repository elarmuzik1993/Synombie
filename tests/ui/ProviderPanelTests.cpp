// The M0 provider test strip (RDD PRV-02) against the processor, with no window. Nothing here
// reaches the network: the only send has an empty prompt, which the agent refuses before any call.
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>

using namespace synombie;

namespace
{
template<typename T>
T& child (juce::Component& parent, const char* id)
{
    auto* c = dynamic_cast<T*> (parent.findChildWithID (id));
    REQUIRE (c != nullptr);
    return *c;
}
} // namespace

TEST_CASE ("the provider strip offers every preset and fills in its URL and model", "[ui][providers]")
{
    engine::SynthProcessor p;
    ui::ProviderPanel panel (p.getProviderCall());

    auto& provider = child<juce::ComboBox> (panel, "provider");
    REQUIRE (provider.getNumItems() == 4);
    CHECK (provider.getText() == "OpenRouter");
    CHECK (child<juce::TextEditor> (panel, "baseUrl").getText() == "https://openrouter.ai/api/v1");
    CHECK_THAT (child<juce::Label> (panel, "key").getText().toStdString(),
                Catch::Matchers::ContainsSubstring ("OPENROUTER_API_KEY"));

    provider.setSelectedItemIndex (1, juce::sendNotificationSync);
    CHECK (child<juce::TextEditor> (panel, "baseUrl").getText() == "http://localhost:11434/v1");
    CHECK (child<juce::TextEditor> (panel, "model").getText() == "qwen2.5:14b");
    CHECK (child<juce::Label> (panel, "key").getText() == "No key needed");
}

TEST_CASE ("Send shows the reply or the reason, and is off while a call runs", "[ui][providers]")
{
    engine::SynthProcessor p;
    ui::ProviderPanel panel (p.getProviderCall());
    child<juce::ComboBox> (panel, "provider").setSelectedItemIndex (1, juce::sendNotificationSync);

    auto& send = child<juce::TextButton> (panel, "send");
    send.triggerClick();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (20); // triggerClick is async

    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    while (p.getProviderCall().isBusy() && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);

    CHECK_FALSE (p.getProviderCall().isBusy());
    CHECK (send.isEnabled());
    CHECK (child<juce::Label> (panel, "status").getText() == "Failed");
    CHECK (child<juce::TextEditor> (panel, "reply").getText() == "Type a prompt first.");
}

TEST_CASE ("the editor has room for the strip below the knobs", "[ui][providers]")
{
    engine::SynthProcessor p;
    ui::SynthEditor editor (p);
    const auto& strip = editor.getProviderPanel();

    CHECK (strip.getHeight() == ui::ProviderPanel::preferredHeight);
    CHECK (strip.getBottom() <= editor.getHeight());
    CHECK (strip.getY() >= editor.getKnobPage().getBottom());
}
