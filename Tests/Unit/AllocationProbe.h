#pragma once
#include <cstdlib>
#include <new>
#include <cstddef>
#if defined(_WIN32)
#include <malloc.h>
#endif
namespace allocation_probe {
inline thread_local bool active = false;
inline thread_local std::size_t allocations = 0, deallocations = 0;
struct Guard {
    Guard() { allocations = deallocations = 0; active = true; }
    ~Guard() { active = false; }
};
}
void* operator new(std::size_t n) {
    if (allocation_probe::active) ++allocation_probe::allocations;
    if (auto* p = std::malloc(n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept {
    if (p && allocation_probe::active) ++allocation_probe::deallocations;
    std::free(p);
}
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
void* operator new(std::size_t n, std::align_val_t alignment) {
    if (allocation_probe::active) ++allocation_probe::allocations;
    void* p{};
#if defined(_WIN32)
    p = _aligned_malloc(n == 0 ? 1 : n, static_cast<std::size_t>(alignment));
    if (!p) throw std::bad_alloc();
#else
    if (posix_memalign(&p, static_cast<std::size_t>(alignment), n == 0 ? 1 : n) != 0) throw std::bad_alloc();
#endif
    return p;
}
void* operator new[](std::size_t n, std::align_val_t a) { return ::operator new(n, a); }
void operator delete(void* p, std::align_val_t) noexcept {
#if defined(_WIN32)
    if (p && allocation_probe::active) ++allocation_probe::deallocations;
    _aligned_free(p);
#else
    ::operator delete(p);
#endif
}
void operator delete[](void* p, std::align_val_t a) noexcept { ::operator delete(p, a); }
void operator delete(void* p, std::size_t, std::align_val_t a) noexcept { ::operator delete(p, a); }
void operator delete[](void* p, std::size_t, std::align_val_t a) noexcept { ::operator delete(p, a); }
