#include "allocation_counter.hpp"

#include <cstdlib>
#include <new>

// Replacements of the global allocation functions ([replacement.functions]). They allocate with
// malloc and free as the default ones do, and count every allocation. Sanitizers intercept malloc
// and free underneath, so ASan and TSan keep working.

namespace {

thread_local std::size_t allocations = 0;
thread_local bool fail_allocations = false;

[[maybe_unused]] void* allocate(std::size_t size) {
    if (fail_allocations) {
        throw std::bad_alloc{};
    }
    ++allocations;
    if (void* p = std::malloc(size == 0 ? 1 : size)) {
        return p;
    }
    throw std::bad_alloc{};
}

[[maybe_unused]] void* allocate_aligned(std::size_t size, std::align_val_t alignment) {
    if (fail_allocations) {
        throw std::bad_alloc{};
    }
    ++allocations;
    const auto align = static_cast<std::size_t>(alignment);
    // aligned_alloc wants the size to be a multiple of the alignment.
    const std::size_t rounded = (size + align - 1) / align * align;
    if (void* p = std::aligned_alloc(align, rounded == 0 ? align : rounded)) {
        return p;
    }
    throw std::bad_alloc{};
}

} // namespace

namespace zecap::testing {
std::size_t allocation_count() noexcept { return allocations; }
AllocationFailure::AllocationFailure() noexcept { fail_allocations = true; }
AllocationFailure::~AllocationFailure() { fail_allocations = false; }
} // namespace zecap::testing

#ifndef ZECAP_TESTING_NO_ALLOCATION_COUNTER

void* operator new(std::size_t size) { return allocate(size); }
void* operator new[](std::size_t size) { return allocate(size); }
void* operator new(std::size_t size, std::align_val_t alignment) { return allocate_aligned(size, alignment); }
void* operator new[](std::size_t size, std::align_val_t alignment) { return allocate_aligned(size, alignment); }

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    try {
        return allocate(size);
    } catch (...) {
        return nullptr;
    }
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    try {
        return allocate(size);
    } catch (...) {
        return nullptr;
    }
}
void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
    try {
        return allocate_aligned(size, alignment);
    } catch (...) {
        return nullptr;
    }
}
void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
    try {
        return allocate_aligned(size, alignment);
    } catch (...) {
        return nullptr;
    }
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept { std::free(p); }

#endif // ZECAP_TESTING_NO_ALLOCATION_COUNTER
