#include "support/AllocationTracker.h"

#include <cstdlib>
#include <new>

#if defined(__SANITIZE_THREAD__)
#define SYNOMBIE_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define SYNOMBIE_TSAN 1
#endif
#endif

#if SYNOMBIE_TSAN
#include <sanitizer/allocator_interface.h>
#endif

namespace
{
// Plain pointer: no dynamic initialisation, so it is safe to touch from inside operator new.
thread_local std::size_t* activeCounter = nullptr;

#if SYNOMBIE_TSAN
// ThreadSanitizer's runtime defines the global operator new itself, so replacing it does not
// link. Count through the sanitizer allocator's hook instead: it sees every heap allocation,
// malloc included, so this build is stricter than the others.
void countAllocation (const volatile void*, std::size_t)
{
    if (activeCounter != nullptr)
        ++*activeCounter;
}

void ignoreFree (const volatile void*) {}

[[maybe_unused]] const int hooksInstalled = __sanitizer_install_malloc_and_free_hooks (countAllocation, ignoreFree);
#else
void* allocate (std::size_t size)
{
    if (activeCounter != nullptr)
        ++*activeCounter;

    if (auto* p = std::malloc (size == 0 ? 1 : size))
        return p;

    throw std::bad_alloc();
}
#endif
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

#if ! SYNOMBIE_TSAN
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
#endif
