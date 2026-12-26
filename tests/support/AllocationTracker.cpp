#include "support/AllocationTracker.h"

#include <algorithm>
#include <cstdlib>
#include <new>

#if defined(_WIN32)
#include <malloc.h>
#endif

#if defined(__SANITIZE_THREAD__)
#define SYNOMBIE_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define SYNOMBIE_TSAN 1
#endif
#endif

#if SYNOMBIE_TSAN
#include <pthread.h>
#include <sanitizer/allocator_interface.h>
#endif

namespace
{
#if SYNOMBIE_TSAN
// The hooks run inside malloc, and on macOS a thread's first touch of a thread_local calls malloc: it
// would recurse for ever. Reading a pthread key never allocates.
const pthread_key_t counterKey = []
{
    pthread_key_t key {};
    pthread_key_create (&key, nullptr);
    return key;
}();

synombie::test::HeapCounts* activeCounter() noexcept
{
    return static_cast<synombie::test::HeapCounts*> (pthread_getspecific (counterKey));
}

void setActiveCounter (synombie::test::HeapCounts* counts) noexcept
{
    pthread_setspecific (counterKey, counts);
}
#else
// Plain pointer: no dynamic initialisation, so it is safe to touch from inside operator new.
thread_local synombie::test::HeapCounts* threadCounter = nullptr;

synombie::test::HeapCounts* activeCounter() noexcept
{
    return threadCounter;
}

void setActiveCounter (synombie::test::HeapCounts* counts) noexcept
{
    threadCounter = counts;
}
#endif

void countAllocation() noexcept
{
    if (auto* counts = activeCounter())
        ++counts->allocations;
}

void countFree (const volatile void* p) noexcept
{
    if (auto* counts = activeCounter(); counts != nullptr && p != nullptr)
        ++counts->frees;
}

#if SYNOMBIE_TSAN
// ThreadSanitizer's runtime defines the global operator new itself, so replacing it does not
// link. Count through the sanitizer allocator's hook instead: it sees every heap allocation,
// malloc included, so this build is stricter than the others.
void allocationHook (const volatile void*, std::size_t)
{
    countAllocation();
}

void freeHook (const volatile void* p)
{
    countFree (p);
}

[[maybe_unused]] const int hooksInstalled = __sanitizer_install_malloc_and_free_hooks (allocationHook, freeHook);
#else
void* allocate (std::size_t size)
{
    countAllocation();

    if (auto* p = std::malloc (size == 0 ? 1 : size))
        return p;

    throw std::bad_alloc();
}

void release (void* p) noexcept
{
    countFree (p);
    std::free (p);
}

// Aligned forms (std::align_val_t), used for over-aligned types such as SIMD blocks.
void* allocateAligned (std::size_t size, std::align_val_t alignment)
{
    countAllocation();
    const auto align = std::max (static_cast<std::size_t> (alignment), sizeof (void*));
    const auto rounded = (std::max<std::size_t> (size, 1) + align - 1) / align * align;
#if defined(_WIN32)
    if (auto* p = _aligned_malloc (rounded, align))
        return p;
#else
    void* p = nullptr;
    if (posix_memalign (&p, align, rounded) == 0)
        return p;
#endif
    throw std::bad_alloc();
}

void releaseAligned (void* p) noexcept
{
    countFree (p);
#if defined(_WIN32)
    _aligned_free (p);
#else
    std::free (p);
#endif
}
#endif
} // namespace

namespace synombie::test
{
ScopedAllocationCounter::ScopedAllocationCounter() noexcept
    : previous (activeCounter())
{
    setActiveCounter (&counts);
}

ScopedAllocationCounter::~ScopedAllocationCounter()
{
    setActiveCounter (previous);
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
    release (p);
}
void operator delete[] (void* p) noexcept
{
    release (p);
}
// Sized forms exist only where the compiler calls them (Clang before 19 does not by default).
#if defined(__cpp_sized_deallocation)
void operator delete (void* p, std::size_t) noexcept
{
    release (p);
}
void operator delete[] (void* p, std::size_t) noexcept
{
    release (p);
}
#endif
void* operator new (std::size_t size, std::align_val_t alignment)
{
    return allocateAligned (size, alignment);
}
void* operator new[] (std::size_t size, std::align_val_t alignment)
{
    return allocateAligned (size, alignment);
}
void operator delete (void* p, std::align_val_t) noexcept
{
    releaseAligned (p);
}
void operator delete[] (void* p, std::align_val_t) noexcept
{
    releaseAligned (p);
}
#if defined(__cpp_sized_deallocation)
void operator delete (void* p, std::size_t, std::align_val_t) noexcept
{
    releaseAligned (p);
}
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept
{
    releaseAligned (p);
}
#endif
#endif
