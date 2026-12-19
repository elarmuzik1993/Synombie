#pragma once

#include "synombie/agent/IHttpClient.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <mutex>

namespace synombie::net
{

/** HTTPS POST through juce::WebInputStream: TLS from the OS, libcurl on Linux (NEEDS_CURL),
    timeouts on connect and read (TDD "HTTP"). post() runs on the chat worker; cancel() from any
    thread aborts the request in progress. No process-wide state: one per instance. */
class JuceHttpClient final : public agent::IHttpClient
{
public:
    JuceHttpClient() = default;
    ~JuceHttpClient() override = default;

    agent::HttpResponse post (const agent::HttpRequest& request) override;
    void cancel() override;

private:
    std::mutex mutex;                        // guards `current` between post() and cancel()
    juce::WebInputStream* current = nullptr; // the request in progress, owned by post()
    std::atomic<bool> cancelled { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JuceHttpClient)
};

} // namespace synombie::net
