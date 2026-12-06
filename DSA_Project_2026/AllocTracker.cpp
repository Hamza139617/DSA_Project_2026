#include "AllocTracker.h"
#include <cstdlib>
#include <new>
#include <iostream>
#include <cstddef>

static long made = 0, freed = 0;

void* operator new(std::size_t size) {
    void* p = std::malloc(size ? size : 1);
    if (!p) throw std::bad_alloc();
    ++made;
    return p;
}
void operator delete(void* p) noexcept {
    if (p) { ++freed; std::free(p); }
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete[](p); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    try { return ::operator new(size); }
    catch (...) { return nullptr; }
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    try { return ::operator new[](size); }
    catch (...) { return nullptr; }
}
void operator delete(void* p, const std::nothrow_t&) noexcept { ::operator delete(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { ::operator delete[](p); }

#if defined(__cpp_aligned_new)
#ifdef _MSC_VER
#include <malloc.h>
#endif
void* operator new(std::size_t size, std::align_val_t alignment) {
    std::size_t a = static_cast<std::size_t>(alignment);
    if (size == 0) size = 1;
#ifdef _MSC_VER
    void* p = _aligned_malloc(size, a);
#else
    std::size_t remainder = size % a;
    if (remainder != 0) {
        if (size > static_cast<std::size_t>(-1) - (a - remainder)) throw std::bad_alloc();
        size += a - remainder;
    }
    void* p = std::aligned_alloc(a, size);
#endif
    if (!p) throw std::bad_alloc();
    ++made;
    return p;
}
void operator delete(void* p, std::align_val_t) noexcept {
    if (!p) return;
    ++freed;
#ifdef _MSC_VER
    _aligned_free(p);
#else
    std::free(p);
#endif
}
void* operator new[](std::size_t size, std::align_val_t a) { return ::operator new(size, a); }
void operator delete[](void* p, std::align_val_t a) noexcept { ::operator delete(p, a); }
void operator delete(void* p, std::size_t, std::align_val_t a) noexcept { ::operator delete(p, a); }
void operator delete[](void* p, std::size_t, std::align_val_t a) noexcept { ::operator delete[](p, a); }
void* operator new(std::size_t size, std::align_val_t a, const std::nothrow_t&) noexcept {
    try { return ::operator new(size, a); }
    catch (...) { return nullptr; }
}
void* operator new[](std::size_t size, std::align_val_t a, const std::nothrow_t&) noexcept {
    try { return ::operator new[](size, a); }
    catch (...) { return nullptr; }
}
void operator delete(void* p, std::align_val_t a, const std::nothrow_t&) noexcept { ::operator delete(p, a); }
void operator delete[](void* p, std::align_val_t a, const std::nothrow_t&) noexcept { ::operator delete[](p, a); }
#endif

long allocMade() { return made; }
long allocFreed() { return freed; }
int printAllocReport() {
    if (made == freed) {
        std::cout << "allocations: " << made << " made, " << freed << " freed, 0 live\n";
        return 0;
    }
    std::cout << "LEAK: " << (made - freed) << " live allocations\n";
    return 1;
}
