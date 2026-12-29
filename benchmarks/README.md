# Benchmarks

The benchmarks on which the conclusions of the [main README](../README.md) are based. The results themselves are
summarized there, in sections 4-6; this page says what each benchmark asks and how to run them
again.

One binary, `build/<compiler>-release/bin/zecap_benchmarks` (Google Benchmark).

## What is measured

| group | file | question |
|---|---|---|
| `keep/...` | [bench_keep.cpp](bench_keep.cpp) | keep a string: `StringArg` (`take`, `assign`) against by value, `string_view` + copy, four overloads, template `S&&`, reference-counted model B; into a field that is overwritten again and again, or into a new object |
| `read/...` | [bench_read.cpp](bench_read.cpp) | only read: `StringArg::view()` against `string_view`, `const std::string&`, template |
| `layers/...` | [bench_layers.cpp](bench_layers.cpp) | a string passes through three functions and the last one keeps it: what the extra layers add |
| `long/...` | [bench_long.cpp](bench_long.cpp) | a 200-character string, kept once and then in 4 more places: model A against model B, where B was expected to win |
| `multi/...` | [bench_multi.cpp](bench_multi.cpp) | two or three string parameters of mixed kinds, written each way existing code writes them, against `StringArg` in their place |
| `maybe/...`, `maybe_fresh/...` | [bench_maybe.cpp](bench_maybe.cpp) | a function that always reads the string and keeps it only sometimes (never, 1 in 10, 1 in 2, always): no ordinary signature fits all of these |
| `list_read/...`, `list_keep/...` | [bench_lists.cpp](bench_lists.cpp) | a list of 8 strings as a parameter: `StringListArg` against `const vector<string>&`, `span<const string_view>`, `vector<string>` by value, template |
| `list_any/...` | [bench_list_any.cpp](bench_list_any.cpp) | a list through type erasure: Beman `any_view` 1.1.0, an OpenTelemetry-style callback, `StringListArg`; 8 and 128 elements, to tell the cost per call from the cost per element |
| `field/...` | [bench_field_read.cpp](bench_field_read.cpp) | reading a string already kept in a field, `std::string` against `zecap::String` (literal, owned, mixed at random): one getter call and a loop over 1024 fields |

A benchmark name ends with the way the parameter is written (the style). Before that it names the
kind of string the caller has (literal, view, lvalue, rvalue) and its length (short: 4 characters,
inside `std::string`'s inline buffer; long: 66). Compare styles within one row.

The functions under test are in `sinks.cpp`, `multi_sinks.cpp`, `maybe_sinks.cpp`, `list_sinks.cpp`
and `list_erasure_sinks.cpp`. They are compiled without LTO, so every call crosses a `.cpp` boundary,
as in a real program. `rc_string.hpp` is model B. `string_list_arg.hpp` is the `StringListArg`
prototype, also tested in `tests/`. Beman any_view 1.1.0 (commit `beed5a3`), the version measured, is not
part of the repository: CMake downloads the archive of that commit when it configures the build and checks
its SHA256 (see `CMakeLists.txt`). Its license is Apache 2.0 with LLVM exceptions.

`cold.hpp` adds a cold mode. With `ZECAP_BENCH_COLD=l1` or `l2`, other code and data run before every
call, enough to push it out of L1 (or L2) and out of the branch predictor, and single calls are
timed by hand. Without the variable everything runs hot.

## Running

```bash
./scripts/build.sh && ./scripts/build.sh -c clang   # builds and tests gcc-release and clang-release in the container
sudo scripts/bench_machine.sh on        # isolated CPU, 2.0 GHz, no turbo; "status" checks, "off" restores
for c in gcc clang; do
    python3 benchmarks/run_layouts.py build/$c-release/bin/zecap_benchmarks \
        '^(keep|read|layers|long|multi|maybe|maybe_fresh|list_read|list_keep|list_any|field)/' \
        build/bench_results/$c.json --processes 5
done
sudo scripts/bench_machine.sh off
```

`run_layouts.py` runs every benchmark in 5 processes, each with its own memory layout, pinned to the
isolated CPU. It writes the median over the processes, with the minimum and the maximum. Section 4
of the main README explains why. For a quick look without all that, inside the container:
`scripts/build/run_benchmarks.sh release gcc --benchmark_filter=keep/`.

`build/` is not under git, so `build/bench_results/` is a good place for the JSON.

## From the JSON to the figures

```bash
python3 benchmarks/report.py             build/bench_results/gcc.json build/bench_results/clang.json
python3 benchmarks/report.py --criterion build/bench_results/gcc.json build/bench_results/clang.json
python3 benchmarks/report.py --replace   build/bench_results/gcc.json build/bench_results/clang.json
python3 benchmarks/summary.py            build/bench_results/gcc.json build/bench_results/clang.json
```

| script | what it prints |
|---|---|
| `report.py` | a table per group: a row per case, a column per style, the time in ns and the allocations per call |
| `report.py --criterion` | the success criterion: `StringArg` against the best and the worst ordinary style, case by case |
| `report.py --replace` | `StringArg` against the signature it would replace in existing code: each case marked better, not worse or worse |
| `summary.py` | what the tables do not show: how much each benchmark depends on the memory layout, the cost of the extra layers, `long`, `maybe` against the best ordinary style, `list_any` per element and per call |
| `layout_check.py` | for the benchmarks named on its command line: N processes with ASLR and N without, and in each the time, the store-forwarding stalls and the branch mispredictions per iteration |
| `count_instructions.py` | instructions and branches per call, from `perf stat`: the length of the call's path, which decides how much of it has to be fetched again in cold code |

Measured on an Intel i9-10885H with GCC 15.2 and Clang 21 and libstdc++, in the container that
`./scripts/build.sh` builds.
