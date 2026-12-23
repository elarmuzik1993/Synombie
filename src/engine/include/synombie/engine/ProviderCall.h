#pragma once

#include "synombie/agent/Connection.h"
#include "synombie/agent/IHttpClient.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace synombie::engine
{

/** The M0 provider spike (RDD PRV-02, CHT-03): sends one prompt to a provider preset on a thread
    of its own and hands the reply to the message thread. Never blocks the message or audio
    thread. The editor's test panel drives it; the M2 chat worker replaces it.

    Message thread: send(), isBusy(), the constructor and the destructor. The destructor cancels a
    call in progress and waits for its thread; a reply that arrives after it is dropped. */
class ProviderCall
{
public:
    /** A preset as the editor shows it. */
    struct Choice
    {
        juce::String id, name, baseUrl, model;
        juce::String keyVariable; // empty when the preset needs no key
        bool keyIsSet = false;    // M0: the key comes from this environment variable
    };

    /** Who to ask: the preset with this id, the URL and model as typed, and its key. No preset when the
        id is unknown. */
    static agent::Connection connectionTo (const juce::String& presetId, const juce::String& baseUrl,
                                           const juce::String& model);

    /** ok: `text` is the reply. Otherwise `text` is one plain sentence saying what went wrong. */
    using Done = std::function<void (bool ok, const juce::String& text)>;

    explicit ProviderCall (std::unique_ptr<agent::IHttpClient> client);
    ~ProviderCall();

    /** Every preset, in menu order, with whether its key is set. */
    static std::vector<Choice> choices();

    /** Starts a call; `done` runs later on the message thread. False, and nothing sent, while a
        call is still in progress or the preset id is unknown. */
    bool send (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model,
               const juce::String& prompt, Done done);

    bool isBusy() const noexcept { return busy.load(); }

private:
    std::unique_ptr<agent::IHttpClient> http;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::atomic<bool> busy { false };
    std::thread worker;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProviderCall)
};

} // namespace synombie::engine
