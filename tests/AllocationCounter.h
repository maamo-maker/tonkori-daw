#pragma once

#include <atomic>
#include <cstdlib>
#include <new>

/*  Counts heap allocations made on one thread, for tests that hold code to the audio thread's rule (no
    allocation). Replaces the global operator new and delete of the binary that includes it, so it is
    included once, by the self-test's single translation unit (tests/EngineSelfTest.cpp, through the .inc
    files). Every form allocates with malloc and frees with free, as the standard library's do.

        { tonkori::testalloc::Scope counting;  ...  }   then   tonkori::testalloc::count.load()

    Only allocations made on a thread while it is inside a Scope are counted. */

namespace tonkori::testalloc
{
    inline thread_local bool counting = false;
    inline std::atomic<long> count { 0 };

    struct Scope
    {
        Scope()  { counting = true; }
        ~Scope() { counting = false; }
        Scope (const Scope&) = delete;
        Scope& operator= (const Scope&) = delete;
    };

    inline void* allocate (std::size_t n)
    {
        if (counting) count.fetch_add (1, std::memory_order_relaxed);
        return std::malloc (n != 0 ? n : 1);
    }

    inline void* allocateAligned (std::size_t n, std::size_t align)
    {
        if (counting) count.fetch_add (1, std::memory_order_relaxed);
        void* p = nullptr;
        if (align < sizeof (void*)) align = sizeof (void*);
        return posix_memalign (&p, align, n != 0 ? n : 1) == 0 ? p : nullptr;
    }
}

void* operator new (std::size_t n)                                   { if (auto* p = tonkori::testalloc::allocate (n)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n)                                 { if (auto* p = tonkori::testalloc::allocate (n)) return p; throw std::bad_alloc(); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept   { return tonkori::testalloc::allocate (n); }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { return tonkori::testalloc::allocate (n); }
void* operator new (std::size_t n, std::align_val_t a)               { if (auto* p = tonkori::testalloc::allocateAligned (n, (std::size_t) a)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n, std::align_val_t a)             { if (auto* p = tonkori::testalloc::allocateAligned (n, (std::size_t) a)) return p; throw std::bad_alloc(); }
void* operator new (std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept   { return tonkori::testalloc::allocateAligned (n, (std::size_t) a); }
void* operator new[] (std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept { return tonkori::testalloc::allocateAligned (n, (std::size_t) a); }

void operator delete (void* p) noexcept                                   { std::free (p); }
void operator delete[] (void* p) noexcept                                 { std::free (p); }
void operator delete (void* p, std::size_t) noexcept                      { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept                    { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept            { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept          { std::free (p); }
void operator delete (void* p, std::align_val_t) noexcept                 { std::free (p); }
void operator delete[] (void* p, std::align_val_t) noexcept               { std::free (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept    { std::free (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept  { std::free (p); }
void operator delete (void* p, std::align_val_t, const std::nothrow_t&) noexcept   { std::free (p); }
void operator delete[] (void* p, std::align_val_t, const std::nothrow_t&) noexcept { std::free (p); }
