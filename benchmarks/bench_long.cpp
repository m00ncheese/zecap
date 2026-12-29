// long: a long string (200 characters) that is kept, and then kept again elsewhere.
// Names: long/<operation>/<type>
//   store:   one string from a view into a new object; every model copies it once here
//   fan_out: a string already kept is kept in 4 more places (a record, a log entry, an index,
//            a reply), and they die at the end of the iteration. Model A copies the text each
//            time; model B shares one block and bumps an atomic count.
// The prediction in the research was that this is where model B wins; the question is by how much.
#include "bench_common.hpp"

#include <array>

namespace bench {
namespace {

constexpr std::size_t fan_out = 4;

std::string_view long_view() {
    static const std::string text = [] {
        std::string t;
        while (t.size() < 200) {
            t += "ORD-2026-12-21-XNAS-0000000001;";
        }
        t.resize(200);
        return t;
    }();
    std::string_view view = text;
    benchmark::DoNotOptimize(view);
    return view;
}

template <class T>
void store(benchmark::State& state) {
    AllocationReport report(state);
    for (auto _ : state) {
        T kept{long_view()};
        benchmark::DoNotOptimize(&kept);
        benchmark::ClobberMemory();
    }
}

template <class T>
void fan_out_copies(benchmark::State& state) {
    const T original{long_view()};
    AllocationReport report(state);
    for (auto _ : state) {
        std::array<T, fan_out> copies{original, original, original, original};
        benchmark::DoNotOptimize(copies.data());
        benchmark::ClobberMemory();
    }
}

[[maybe_unused]] const bool registered = [] {
    benchmark::RegisterBenchmark("long/store/std_string", store<std::string>);
    benchmark::RegisterBenchmark("long/store/zecap_string", store<zecap::String>);
    benchmark::RegisterBenchmark("long/store/rc_string", store<RcString>);
    benchmark::RegisterBenchmark("long/fan_out/std_string", fan_out_copies<std::string>);
    benchmark::RegisterBenchmark("long/fan_out/zecap_string", fan_out_copies<zecap::String>);
    benchmark::RegisterBenchmark("long/fan_out/rc_string", fan_out_copies<RcString>);
    return true;
}();

} // namespace
} // namespace bench
