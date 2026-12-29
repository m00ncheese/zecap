#pragma once

// Cold mode: what a call costs when its code, its data and the branch predictor's memory of it
// have been pushed out, as in a long function that runs too rarely to stay warm.
//
//   ZECAP_BENCH_COLD=l1 zecap_benchmarks ...   # before every call: ~50 KB of other code with 4K
//                                              # branches, 64 KB of other data: L1 and the
//                                              # branch predictor forget the call
//   ZECAP_BENCH_COLD=l2 zecap_benchmarks ...   # ~400 KB of code with 16K branches, 1 MB of data:
//                                              # L2 forgets it too, L3 (16 MB) still holds it
//
// Unset, the benchmarks run hot, as before. In cold mode every registered benchmark of read,
// keep, multi, maybe and the lists times single calls by hand: evict, then the call between two
// fenced reads of the time-stamp counter. An iteration is 32 such calls; it reports their median,
// less what the two counter reads cost on their own, as the iteration's time (manual time). A
// benchmark runs a fixed 32 iterations, 1024 calls, and reports the mean of the medians.
// The allocs counter is per call, as in the hot runs.
#include <benchmark/benchmark.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#if defined(__x86_64__) || defined(__i386__)
#include <x86intrin.h>
#else
#include <chrono>
#endif

#include "support/allocation_counter.hpp"

namespace bench::cold {

enum class Level { off, l1, l2 };

// From ZECAP_BENCH_COLD, read once; anything other than unset, l1 or l2 stops the program.
Level level() noexcept;
inline bool enabled() noexcept { return level() != Level::off; }

// Runs other code and touches other data, as much as the level says.
void evict() noexcept;

// Calibrated once against steady_clock.
double ns_per_tick() noexcept;
// The least that start() and stop() with nothing between them measured, warm.
std::uint64_t overhead_ticks() noexcept;

inline constexpr std::size_t samples_per_iteration = 32;
inline constexpr benchmark::IterationCount iterations = 32;

inline void configure(benchmark::internal::Benchmark* b) {
    if (enabled()) {
        b->UseManualTime()->Iterations(iterations);
    }
}

#if defined(__x86_64__) || defined(__i386__)
// mfence and lfence: the eviction's stores and loads are done before the clock is read, and
// the call does not start before it.
inline std::uint64_t start() noexcept {
    _mm_mfence();
    _mm_lfence();
    const std::uint64_t t = __rdtsc();
    _mm_lfence();
    return t;
}
// rdtscp waits for the call's instructions to finish; lfence keeps later ones from starting first.
inline std::uint64_t stop() noexcept {
    unsigned aux;
    const std::uint64_t t = __rdtscp(&aux);
    _mm_lfence();
    return t;
}
#else
inline std::uint64_t start() noexcept {
    return static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
}
inline std::uint64_t stop() noexcept { return start(); }
#endif

template <class Op>
void run(benchmark::State& state, Op op) {
    const double tick_ns = ns_per_tick();
    const std::uint64_t overhead = overhead_ticks();
    std::array<std::uint64_t, samples_per_iteration> samples{};
    zecap::testing::AllocationScope scope;
    std::size_t calls = 0;
    for (auto _ : state) {
        for (auto& sample : samples) {
            evict();
            const std::uint64_t t0 = start();
            op();
            const std::uint64_t t1 = stop();
            sample = t1 - t0;
        }
        calls += samples.size();
        const auto mid = samples.begin() + samples.size() / 2;
        std::nth_element(samples.begin(), mid, samples.end());
        const std::uint64_t ticks = *mid > overhead ? *mid - overhead : 0;
        state.SetIterationTime(static_cast<double>(ticks) * tick_ns * 1e-9);
    }
    state.counters["allocs"] = static_cast<double>(scope.allocations()) / static_cast<double>(calls ? calls : 1);
}

} // namespace bench::cold
