#include "synombie/storage/IoWorker.h"

#include <juce_core/juce_core.h>

#include <utility>

namespace synombie::storage
{

IoWorker::~IoWorker()
{
    {
        const std::lock_guard lock (mutex);
        stopping = true;
    }
    wake.notify_one();
    if (thread.joinable())
        thread.join();
}

std::shared_ptr<IoWorker> IoWorker::shared()
{
    // As UserSettings::shared(): JUCE counts the holders under a lock.
    const auto holder = std::make_shared<juce::SharedResourcePointer<IoWorker>>();
    return { holder, &holder->get() };
}

void IoWorker::post (std::function<void()> job)
{
    {
        const std::lock_guard lock (mutex);
        jobs.push_back (std::move (job));
        if (! thread.joinable())
            thread = std::thread ([this] { run(); });
    }
    wake.notify_one();
}

void IoWorker::run()
{
    std::unique_lock lock (mutex);
    for (;;)
    {
        wake.wait (lock, [this] { return stopping || ! jobs.empty(); });
        if (jobs.empty())
            return;
        const auto job = std::move (jobs.front());
        jobs.pop_front();
        lock.unlock();
        job();
        lock.lock();
    }
}

} // namespace synombie::storage
