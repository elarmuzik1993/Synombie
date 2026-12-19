#pragma once

#include "synombie/agent/IHttpClient.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace synombie::test
{

/** An IHttpClient that answers with a canned response and records what it was sent. With a delay
    it stands in for a slow provider; cancel() cuts the delay short, as the real client does. */
class FakeHttpClient final : public agent::IHttpClient
{
public:
    explicit FakeHttpClient (agent::HttpResponse cannedResponse = {}, std::chrono::milliseconds replyDelay = {})
        : response (std::move (cannedResponse)),
          delay (replyDelay)
    {
    }

    agent::HttpResponse post (const agent::HttpRequest& request) override
    {
        {
            const std::scoped_lock lock (mutex);
            sent.push_back (request);
        }

        const auto until = std::chrono::steady_clock::now() + delay;
        while (std::chrono::steady_clock::now() < until)
        {
            if (cancelled->load())
                return {};
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }

        return response;
    }

    void cancel() override { cancelled->store (true); }

    std::vector<agent::HttpRequest> requests() const
    {
        const std::scoped_lock lock (mutex);
        return sent;
    }

    bool wasCancelled() const { return cancelled->load(); }

    /** Whether cancel() ran, readable after the client is gone (its owner destroyed it). */
    std::shared_ptr<const std::atomic<bool>> cancelledFlag() const { return cancelled; }

private:
    agent::HttpResponse response;
    std::chrono::milliseconds delay;
    std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>> (false);
    mutable std::mutex mutex;
    std::vector<agent::HttpRequest> sent;
};

} // namespace synombie::test
