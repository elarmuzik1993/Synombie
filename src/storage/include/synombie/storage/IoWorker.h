#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace synombie::storage
{

/** The thread that writes to the disk, so that the message thread never waits for it (TDD "Threads").
    Jobs run one at a time, in order. The thread starts with the first job. */
class IoWorker final
{
public:
    IoWorker() = default;

    /** Finishes every job it was given, then stops. */
    ~IoWorker();

    /** The one every instance in this process shares. */
    static std::shared_ptr<IoWorker> shared();

    /** Any thread but the audio thread; returns at once. A job must not throw. */
    void post (std::function<void()> job);

private:
    void run();

    std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::function<void()>> jobs;
    bool stopping = false;
    std::thread thread;

    IoWorker (const IoWorker&) = delete;
    IoWorker& operator= (const IoWorker&) = delete;
};

} // namespace synombie::storage
