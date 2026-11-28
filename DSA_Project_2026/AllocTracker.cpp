#include "AllocTracker.h"
#include <cstdlib>
#include <new>
#include <iostream>

static long made = 0, freed = 0;

void* operator new(std::size_t size) {
    made++;
    void* p = std::malloc(size ? size : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept {
    if (p) { freed++; std::free(p); }
}
void* operator new[](std::size_t size) { return operator new(size); }
void operator delete[](void* p) noexcept { operator delete(p); }

long allocMade() { return made; }
long allocFreed() { return freed; }

int printAllocReport() {
    if (made == freed) {
        std::cout << "allocations: " << made << " made, "
            << freed << " freed, 0 live\n";
        return 0;
    }
    std::cout << "LEAK: " << (made - freed) << " live allocations\n";
    return 1;
}