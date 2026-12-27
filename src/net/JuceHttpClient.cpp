#include "synombie/net/JuceHttpClient.h"

namespace synombie::net
{

agent::HttpResponse JuceHttpClient::post (const agent::HttpRequest& request)
{
    cancelled = false;

    juce::String headers;
    for (const auto& [name, value] : request.headers)
        headers << juce::String (name) << ": " << juce::String (value) << "\r\n";

    const auto url =
        juce::URL (juce::String (request.url))
            .withPOSTData (juce::String::fromUTF8 (request.body.data(), static_cast<int> (request.body.size())));
    juce::WebInputStream stream (url, true);
    stream.withExtraHeaders (headers).withConnectionTimeout (request.timeoutMs).withCustomRequestCommand ("POST");
    stream.withNumRedirectsToFollow (0); // the headers, and the key in them, would go along to any host (NFR-06)

    {
        const std::scoped_lock lock (mutex);
        if (cancelled || (request.cancelled != nullptr && *request.cancelled))
            return {};
        current = &stream;
    }

    const auto started = juce::Time::getMillisecondCounter();
    agent::HttpResponse response;

    if (stream.connect (nullptr))
    {
        response.status = stream.getStatusCode();
        juce::MemoryOutputStream body;
        body.writeFromInputStream (stream, -1); // the error body too: it carries the provider's message
        response.body = body.toString().toStdString();
    }

    {
        const std::scoped_lock lock (mutex);
        current = nullptr;
    }

    // JUCE reports a timeout as a failed connection; the clock tells the two apart.
    const auto elapsed = static_cast<int> (juce::Time::getMillisecondCounter() - started);
    response.timedOut = ! cancelled && response.status == 0 && elapsed >= request.timeoutMs;

    if (cancelled)
        return {};

    return response;
}

void JuceHttpClient::cancel()
{
    const std::scoped_lock lock (mutex);
    cancelled = true;
    if (current != nullptr)
        current->cancel();
}

} // namespace synombie::net
