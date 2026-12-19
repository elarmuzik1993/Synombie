#pragma once

#include "synombie/engine/ProviderCall.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace synombie::ui
{

/** The M0 provider test (RDD PRV-02, CHT-03): pick OpenRouter or Ollama, edit the base URL and
    model, type a prompt, Send, and read the reply. The call runs in the engine, off this thread;
    the M2 chat panel replaces this strip. Children carry component ids (provider, baseUrl, model,
    key, prompt, send, status, reply) for tests and accessibility. Message thread. */
class ProviderPanel : public juce::Component
{
public:
    explicit ProviderPanel (engine::ProviderCall& call);

    static constexpr int preferredHeight = 196;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void choose (int index);
    void send();

    engine::ProviderCall& call;
    std::vector<engine::ProviderCall::Choice> choices = engine::ProviderCall::choices();

    juce::ComboBox provider;
    juce::TextEditor baseUrl, model, prompt, reply;
    juce::Label key, status;
    juce::TextButton sendButton { "Send" };

    JUCE_DECLARE_WEAK_REFERENCEABLE (ProviderPanel)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProviderPanel)
};

} // namespace synombie::ui
