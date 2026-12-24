#pragma once

#include <juce_events/juce_events.h>

#include <optional>

// On Linux a VST3 with no editor open runs its timers on a message thread of its own, so the host's
// main thread is just another thread. That message thread never waits for the host, so taking its
// lock cannot deadlock. Elsewhere the message thread is the host's own and may be waiting for the
// thread that calls us: no lock there. The tests set this to 1, to check it on every platform.
#ifndef SYNOMBIE_LOCKS_HOST_CALLS
#if JUCE_LINUX || JUCE_BSD
#define SYNOMBIE_LOCKS_HOST_CALLS 1
#else
#define SYNOMBIE_LOCKS_HOST_CALLS 0
#endif
#endif

namespace synombie::engine
{

/** Keeps the message thread out of the patch model while the host saves, loads or deletes the
    instance (AUDIO-THREAD.md R11). Does nothing on the message thread itself, or
    under a lock this thread already holds. */
class HostCallLock
{
public:
    HostCallLock()
    {
#if SYNOMBIE_LOCKS_HOST_CALLS
        // Not when this thread has it already: JUCE's lock then leaves an inner mutex locked for good.
        if (juce::MessageManager::getInstanceWithoutCreating() != nullptr
            && ! juce::MessageManager::existsAndIsLockedByCurrentThread())
            lock.emplace();
#endif
    }

private:
    std::optional<juce::MessageManagerLock> lock;

    JUCE_DECLARE_NON_COPYABLE (HostCallLock)
};

} // namespace synombie::engine
