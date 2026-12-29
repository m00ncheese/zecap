// A function that always reads the string and keeps it only sometimes (maybe_sinks.hpp): the
// case where no usual signature fits, and StringArg is meant to be close to the best of them
// for any share of calls that keep.
//
// Names: maybe/<rate>/<length>/<source>/<style>
//   rate:   how often the function keeps: never, 1in10, 1in2, always
//   length: short (4 characters) or long (66 characters), as in bench_keep.cpp
//   source: literal, view (a string_view into a message), lvalue (a const std::string&),
//           rvalue (a temporary std::string, built from the message each iteration)
//   style:  by_view, by_cref, by_value, overloads (the hand-written best), arg (StringArg)
// The field is kept between calls and overwritten when due, like a cache entry or a setter.
//
// maybe_fresh/<rate>/...: the same, into a new object every call, empty, destroyed after it: an
// entry made on a cache miss. Nothing to reuse, so a copy of a long string is a malloc, and
// only a move avoids it.
#include <string>

#include "bench_common.hpp"
#include "maybe_sinks.hpp"

namespace bench {
namespace {

struct Rate {
    const char* name;
    unsigned period;
};
// never: the counter would reach the period after 2^32 calls, far more than a run makes.
constexpr Rate rates[] = {{"never", ~0u}, {"1in10", 10}, {"1in2", 2}, {"always", 1}};

template <class Op>
void run_maybe(benchmark::State& state, Op once) {
    if (cold::enabled()) {
        cold::run(state, once);
        return;
    }
    AllocationReport report(state);
    for (auto _ : state) {
        once();
    }
}

template <class Holder, class Call>
void register_maybe(const std::string& name, Call call) {
    for (const Rate& rate : rates) {
        const unsigned period = rate.period;
        register_benchmark("maybe/" + std::string(rate.name) + "/" + name, [call, period](benchmark::State& state) {
            // One call that keeps before timing, so the field holds the text, as it would in
            // steady state.
            Holder holder;
            call(holder);
            holder.period = period;
            holder.tick = 0;
            run_maybe(state, [&] {
                benchmark::DoNotOptimize(call(holder));
                benchmark::DoNotOptimize(&holder);
                benchmark::ClobberMemory();
            });
        });
        register_benchmark("maybe_fresh/" + std::string(rate.name) + "/" + name,
                           [call, period](benchmark::State& state) {
                               // The count goes on from object to object, as a cache's misses do.
                               unsigned tick = 0;
                               run_maybe(state, [&] {
                                   Holder holder;
                                   holder.period = period;
                                   holder.tick = tick;
                                   benchmark::DoNotOptimize(call(holder));
                                   tick = holder.tick;
                                   benchmark::DoNotOptimize(&holder);
                                   benchmark::ClobberMemory();
                               });
                           });
    }
}

#define BENCH_MAYBE_SOURCE(LEN, SOURCE, ARG, STRING_ARG)                                                  \
    register_maybe<MaybeStdHolder>(LEN "/" SOURCE "/by_view",                                             \
                                   [](MaybeStdHolder& h) { return maybe_keep_by_view(h, ARG); });         \
    register_maybe<MaybeStdHolder>(LEN "/" SOURCE "/by_cref",                                             \
                                   [](MaybeStdHolder& h) { return maybe_keep_by_cref(h, STRING_ARG); });  \
    register_maybe<MaybeStdHolder>(LEN "/" SOURCE "/by_value",                                            \
                                   [](MaybeStdHolder& h) { return maybe_keep_by_value(h, STRING_ARG); }); \
    register_maybe<MaybeStdHolder>(LEN "/" SOURCE "/overloads",                                           \
                                   [](MaybeStdHolder& h) { return maybe_keep_by_overload(h, ARG); });     \
    register_maybe<MaybeZecapHolder>(LEN "/" SOURCE "/arg",                                               \
                                     [](MaybeZecapHolder& h) { return maybe_keep_by_arg(h, ARG); });

// The caller passes what it has. ARG is what the caller writes for a parameter that takes it as
// it is; STRING_ARG for a std::string parameter, where a view has to be converted by hand.
#define BENCH_MAYBE_CASES(LEN, LENGTH, LITERAL)                                                           \
    BENCH_MAYBE_SOURCE(LEN, "literal", LITERAL, LITERAL)                                                  \
    BENCH_MAYBE_SOURCE(LEN, "view", text_view<LENGTH>(), std::string(text_view<LENGTH>()))                \
    BENCH_MAYBE_SOURCE(LEN, "lvalue", text_string<LENGTH>(), text_string<LENGTH>())                       \
    BENCH_MAYBE_SOURCE(LEN, "rvalue", std::string(text_view<LENGTH>()), std::string(text_view<LENGTH>()))

[[maybe_unused]] const bool registered = [] {
    BENCH_MAYBE_CASES("short", Length::short_text, BENCH_SHORT_LITERAL)
    BENCH_MAYBE_CASES("long", Length::long_text, BENCH_LONG_LITERAL)
    return true;
}();

} // namespace
} // namespace bench
