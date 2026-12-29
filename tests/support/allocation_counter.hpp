#pragma once

#include <cstddef>

// Counts heap allocations made through operator new on the calling thread.
//
// allocation_counter.cpp replaces the global operator new and delete (every form), so linking
// it into a test or benchmark binary is enough. The count is exact and deterministic: unlike
// nanoseconds, it does not depend on the machine or on noise, so it is what tests assert on
// and what benchmarks report next to the time.
//
// Thread-local, so that counting costs one increment and is never shared between threads.
// Clang's TSan runtime defines operator new and delete itself, in a static archive, so they
// cannot be replaced there: the replacements are left out and the count stays 0. GCC links a
// shared TSan runtime, and the replacements still take precedence over it.
#if defined(__clang__) && defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define ZECAP_TESTING_NO_ALLOCATION_COUNTER 1
#endif
#endif

namespace zecap::testing {

// False where allocations are not counted; tests that assert on counts skip themselves.
#ifdef ZECAP_TESTING_NO_ALLOCATION_COUNTER
inline constexpr bool allocations_counted = false;
#else
inline constexpr bool allocations_counted = true;
#endif

// Allocations made on this thread since it started.
std::size_t allocation_count() noexcept;

// Allocations made on this thread while the object lives.
class AllocationScope {
public:
    AllocationScope() noexcept
        : start_(allocation_count()) {}

    std::size_t allocations() const noexcept { return allocation_count() - start_; }

private:
    std::size_t start_;
};

// While the object lives, every allocation through operator new on this thread throws
// std::bad_alloc: to test what code does when memory runs out. Keep the scope to the call
// under test, as anything else that allocates in it fails too. Has no effect where allocations
// are not counted.
class AllocationFailure {
public:
    AllocationFailure() noexcept;
    ~AllocationFailure();
    AllocationFailure(const AllocationFailure&) = delete;
    AllocationFailure& operator=(const AllocationFailure&) = delete;
};

} // namespace zecap::testing
