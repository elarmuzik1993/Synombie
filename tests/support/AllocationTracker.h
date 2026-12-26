#pragma once

#include <cstddef>

namespace synombie::test
{

struct HeapCounts
{
    std::size_t allocations = 0;
    std::size_t frees = 0;
};

/** Counts heap allocations and frees made by the current thread while it is alive
    (AUDIO-THREAD.md R01: the audio thread neither allocates nor frees).

    The test executable replaces the global operator new and delete, plain, aligned
    (std::align_val_t) and nothrow, to do the counting, so this sees everything that goes through them,
    including the standard library's. Not counted: plain malloc and free, which JUCE's own
    containers (HeapBlock, Array, String) use; RealtimeSanitizer covers those (R91).
    Under ThreadSanitizer, whose runtime owns operator new, it counts through the sanitizer
    allocator's hooks instead, which see malloc and free too. */
class ScopedAllocationCounter
{
public:
    ScopedAllocationCounter() noexcept;
    ~ScopedAllocationCounter();

    ScopedAllocationCounter (const ScopedAllocationCounter&) = delete;
    ScopedAllocationCounter& operator= (const ScopedAllocationCounter&) = delete;

    [[nodiscard]] std::size_t count() const noexcept { return counts.allocations; }
    [[nodiscard]] std::size_t frees() const noexcept { return counts.frees; }

private:
    HeapCounts counts;
    HeapCounts* previous = nullptr;
};

} // namespace synombie::test
