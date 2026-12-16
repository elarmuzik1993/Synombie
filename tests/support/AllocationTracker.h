#pragma once

#include <cstddef>

namespace synombie::test
{

/** Counts heap allocations made by the current thread while it is alive.

    The test executable replaces the global operator new to do the counting, so this sees
    every allocation made through operator new, including the standard library's.
    Not counted: aligned operator new (std::align_val_t) and plain malloc, which JUCE's own
    containers (HeapBlock, Array, String) use. RealtimeSanitizer covers those (roadmap menu).
    Under ThreadSanitizer, whose runtime owns operator new, it counts through the sanitizer
    allocator's hook instead, which sees malloc too. */
class ScopedAllocationCounter
{
public:
    ScopedAllocationCounter() noexcept;
    ~ScopedAllocationCounter();

    ScopedAllocationCounter (const ScopedAllocationCounter&) = delete;
    ScopedAllocationCounter& operator= (const ScopedAllocationCounter&) = delete;

    [[nodiscard]] std::size_t count() const noexcept { return allocations; }

private:
    std::size_t allocations = 0;
    std::size_t* previous = nullptr;
};

} // namespace synombie::test
