#include "synombie/engine/ProviderCall.h"

#include "synombie/agent/PromptCall.h"
#include "synombie/providers/Preset.h"

#include <juce_events/juce_events.h>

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

ProviderCall::ProviderCall (std::unique_ptr<agent::IHttpClient> client)
    : http (std::move (client))
{
    jassert (http != nullptr);
}

ProviderCall::~ProviderCall()
{
    alive->store (false); // a reply already posted to the message thread is dropped

    if (worker.joinable())
    {
        http->cancel();
        worker.join();
    }
}

std::vector<ProviderCall::Choice> ProviderCall::choices()
{
    std::vector<Choice> out;

    for (const auto& p : providers::presets())
        out.push_back ({ toString (p.id), toString (p.name), toString (p.baseUrl), toString (p.defaultModel),
                         toString (p.keyVariable), keyFrom (p.keyVariable).isNotEmpty() });

    return out;
}

agent::Connection ProviderCall::connectionTo (const juce::String& presetId, const juce::String& baseUrl,
                                              const juce::String& model)
{
    const auto* preset = providers::findPreset (presetId.toStdString());
    if (preset == nullptr)
        return {};
    return { preset, baseUrl.trim().toStdString(), model.trim().toStdString(),
             keyFrom (preset->keyVariable).toStdString() };
}

bool ProviderCall::send (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model,
                         const juce::String& prompt, Done done)
{
    JUCE_ASSERT_MESSAGE_THREAD

    auto connection = connectionTo (presetId, baseUrl, model);
    if (connection.preset == nullptr || busy.exchange (true))
        return false;

    if (worker.joinable()) // the last call has finished: busy was false
        worker.join();

    agent::PromptRequest request { std::move (connection), prompt.trim().toStdString() };

    worker = std::thread (
        [this, call = std::move (request), onDone = std::move (done), token = alive]() mutable
        {
            const auto result = agent::sendPrompt (*http, call);
            call.connection.apiKey.assign (call.connection.apiKey.size(), '\0'); // cleared once the call is done

            juce::MessageManager::callAsync (
                [this, result, finish = std::move (onDone), token]
                {
                    if (! token->load())
                        return; // the owner is gone
                    busy = false;
                    if (finish)
                        finish (result.ok,
                                juce::String::fromUTF8 (result.ok ? result.text.c_str() : result.error.c_str()));
                });
        });

    return true;
}

} // namespace synombie::engine
