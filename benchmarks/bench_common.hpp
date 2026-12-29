#pragma once

#include <benchmark/benchmark.h>

#include <cstddef>
#include <string>
#include <string_view>

#include "cold.hpp"
#include "sinks.hpp"
#include "support/allocation_counter.hpp"

namespace bench {

enum class Length { short_text, long_text };

// The text a caller has, other than a literal: a view into a received message, or a std::string.
// The same characters as the literals, so that every source passes the same text.
inline const std::string& message_buffer() {
    static const std::string buffer = std::string("|") + BENCH_SHORT_LITERAL + "|" + BENCH_LONG_LITERAL + "|";
    return buffer;
}

template <Length L>
std::string_view text_view() {
    constexpr std::size_t short_size = sizeof(BENCH_SHORT_LITERAL) - 1;
    constexpr std::size_t long_size = sizeof(BENCH_LONG_LITERAL) - 1;
    // substr of the string_view, not of the std::string: that one would return a new std::string.
    const std::string_view all = message_buffer();
    std::string_view view = L == Length::short_text ? all.substr(1, short_size) : all.substr(2 + short_size, long_size);
    benchmark::DoNotOptimize(view); // the compiler must not know the text or its size
    return view;
}

template <Length L>
const std::string& text_string() {
    static const std::string string{text_view<L>()};
    return string;
}

// Reports allocations per iteration as the "allocs" column. Exact, unlike the time.
class AllocationReport {
public:
    explicit AllocationReport(benchmark::State& state) noexcept
        : state_(state) {}
    ~AllocationReport() {
        state_.counters["allocs"] =
            benchmark::Counter(static_cast<double>(scope_.allocations()), benchmark::Counter::kAvgIterations);
    }

private:
    benchmark::State& state_;
    zecap::testing::AllocationScope scope_;
};

// Registers a benchmark; in cold mode (cold.hpp) with manual time and a fixed iteration count.
template <class Function>
void register_benchmark(const std::string& name, Function function) {
    cold::configure(benchmark::RegisterBenchmark(name, function));
}

// Only reading: the call returns what it read.
template <class Call>
void run_read(benchmark::State& state, Call call) {
    if (cold::enabled()) {
        cold::run(state, [&] { benchmark::DoNotOptimize(call()); });
        return;
    }
    AllocationReport report(state);
    for (auto _ : state) {
        benchmark::DoNotOptimize(call());
    }
}

// The field is kept between iterations and overwritten: a field updated on every message.
// One call before timing, so the field already holds a value, as it would in steady state.
template <class Holder, class Call>
void run_overwrite(benchmark::State& state, Call call) {
    Holder holder;
    call(holder);
    if (cold::enabled()) {
        cold::run(state, [&] {
            call(holder);
            benchmark::DoNotOptimize(&holder);
            benchmark::ClobberMemory();
        });
        return;
    }
    AllocationReport report(state);
    for (auto _ : state) {
        call(holder);
        benchmark::DoNotOptimize(&holder);
        benchmark::ClobberMemory();
    }
}

// A new object each time, destroyed at the end of the iteration: storing into a fresh record.
// Nothing to reuse.
template <class Holder, class Call>
void run_fresh(benchmark::State& state, Call call) {
    if (cold::enabled()) {
        cold::run(state, [&] {
            Holder holder;
            call(holder);
            benchmark::DoNotOptimize(&holder);
            benchmark::ClobberMemory();
        });
        return;
    }
    AllocationReport report(state);
    for (auto _ : state) {
        Holder holder;
        call(holder);
        benchmark::DoNotOptimize(&holder);
        benchmark::ClobberMemory();
    }
}

template <class Holder, class Call>
void register_keep(const std::string& group, const std::string& name, Call call) {
    register_benchmark(group + "/overwrite/" + name, [call](benchmark::State& state) {
        run_overwrite<Holder>(state, call);
    });
    register_benchmark(group + "/fresh/" + name, [call](benchmark::State& state) {
        run_fresh<Holder>(state, call);
    });
}

} // namespace bench
