#include "support/AllocationTracker.h"

#include <cstdlib>
#include <new>

namespace
{
// Plain pointer: no dynamic initialisation, so it is safe to touch from inside operator new.
thread_local std::size_t* activeCounter = nullptr;

void* allocate (std::size_t size)
{
    if (activeCounter != nullptr)
        ++*activeCounter;

    if (auto* p = std::malloc (size == 0 ? 1 : size))
        return p;

    throw std::bad_alloc();
}
} // namespace

namespace synombie::test
{
ScopedAllocationCounter::ScopedAllocationCounter() noexcept
    : previous (activeCounter)
{
    activeCounter = &allocations;
}

ScopedAllocationCounter::~ScopedAllocationCounter()
{
    activeCounter = previous;
}
} // namespace synombie::test

// Replacements for the global allocation functions. The library's array and nothrow forms
// forward to these, so they are covered too.
void* operator new (std::size_t size)
{
    return allocate (size);
}
void* operator new[] (std::size_t size)
{
    return allocate (size);
}
void operator delete (void* p) noexcept
{
    std::free (p);
}
void operator delete[] (void* p) noexcept
{
    std::free (p);
}
// Sized forms exist only where the compiler calls them (Clang before 19 does not by default).
#if defined(__cpp_sized_deallocation)
void operator delete (void* p, std::size_t) noexcept
{
    std::free (p);
}
void operator delete[] (void* p, std::size_t) noexcept
{
    std::free (p);
}
#endif
