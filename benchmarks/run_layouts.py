#!/usr/bin/env python3
"""Runs every benchmark in several processes, each with its own random memory layout, and
writes Google Benchmark JSON with aggregates over the processes, for report.py.

    taskset is applied here: run it on the isolated CPU (see scripts/bench_machine.sh).

    python3 benchmarks/run_layouts.py build/gcc-release/bin/zecap_benchmarks '^list_' \
        build/bench_results/lists_gcc.json --processes 5

Why: within one process the repetitions of a benchmark agree to fractions of a percent, but
the same benchmark in another process may be steadily slower: by 7-39% in the benchmarks that
layout_check.py looked at on 2026-12-29. ASLR places the stack and the heap at random addresses
in every process; with ASLR off every process gave the same time, so the difference comes from
the placement. Store-forwarding stalls and branch mispredictions did not grow in the slow
processes, so what costs the time is not established (README.md, section 4). Turning ASLR off
does not help: it fixes one placement, fast or slow. A single process can also be a one-off
outlier that does not repeat. So every benchmark runs in N processes, N placements, and the
median over them is reported, which removes both.

Each round runs every benchmark once, in shuffled order, so that slow drift over the run
spreads over all of them alike.

Output: for each benchmark, aggregates "median", "mean", "stddev", "cv", "min" and "max" over
the processes, of the time and of the counters (allocs). report.py reads "median" and "cv":
a cell with cv over 5% is marked ~, which here means that the processes disagree: the layout
matters, or one process was an outlier.
"""
import argparse
import json
import os
import random
import re
import statistics
import subprocess
import sys


def run_one(binary, name, cpu, min_time):
    out = subprocess.run(
        ["taskset", "-c", str(cpu), binary, f"--benchmark_filter=^{name}$",
         f"--benchmark_min_time={min_time}", "--benchmark_format=json"],
        check=True, capture_output=True, text=True).stdout
    data = json.loads(out)
    runs = [b for b in data["benchmarks"] if b.get("run_type", "iteration") == "iteration"]
    if len(runs) != 1:
        sys.exit(f"{name}: expected one run, got {len(runs)}")
    return data["context"], runs[0]


def plain_name(name):
    """The name without the suffixes Google Benchmark adds for options, such as cold mode's
    /iterations:32/manual_time (benchmarks/cold.hpp), so that cold and hot runs compare by name."""
    return re.sub(r"/(iterations:\d+|manual_time)", "", name)


def aggregate(name, samples):
    """samples: the iteration entries of one benchmark, one per process."""
    first = samples[0]
    keys = ["real_time", "cpu_time"] + [k for k in ("allocs", "items_per_second") if k in first]
    entries = []
    stats = {
        "median": statistics.median,
        "mean": statistics.mean,
        "stddev": lambda v: statistics.stdev(v) if len(v) > 1 else 0.0,
        "min": min,
        "max": max,
    }
    for agg, fn in stats.items():
        entry = {"name": f"{name}_{agg}", "run_name": name, "run_type": "aggregate",
                 "aggregate_name": agg, "repetitions": len(samples), "time_unit": first["time_unit"]}
        for k in keys:
            entry[k] = fn([s[k] for s in samples])
        entries.append(entry)
    cv = {"name": f"{name}_cv", "run_name": name, "run_type": "aggregate", "aggregate_name": "cv",
          "aggregate_unit": "percentage", "repetitions": len(samples), "time_unit": first["time_unit"]}
    for k in keys:
        values = [s[k] for s in samples]
        mean = statistics.mean(values)
        cv[k] = (statistics.stdev(values) / mean) if len(values) > 1 and mean else 0.0
    entries.append(cv)
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("filter", help="regex of benchmark names, as --benchmark_filter")
    parser.add_argument("out", help="JSON file to write")
    parser.add_argument("--processes", type=int, default=5, help="memory layouts per benchmark (default 5)")
    parser.add_argument("--cpu", type=int, default=2, help="CPU to pin to (default 2, the isolated one)")
    parser.add_argument("--min-time", default="0.1s", help="per process, as --benchmark_min_time (default 0.1s)")
    parser.add_argument("--seed", type=int, default=1, help="seed for the order of benchmarks in a round")
    args = parser.parse_args()

    names = subprocess.run([args.binary, "--benchmark_list_tests", f"--benchmark_filter={args.filter}"],
                           check=True, capture_output=True, text=True).stdout.split()
    rng = random.Random(args.seed)
    samples = {n: [] for n in names}
    context = None
    for round_ in range(args.processes):
        order = names[:]
        rng.shuffle(order)
        for name in order:
            context, run = run_one(args.binary, name, args.cpu, args.min_time)
            samples[name].append(run)
        print(f"round {round_ + 1}/{args.processes} done", file=sys.stderr)

    context["zecap_method"] = (f"run_layouts.py: {args.processes} processes per benchmark, "
                               f"min_time {args.min_time} each, CPU {args.cpu}")
    benchmarks = []
    cold = os.environ.get("ZECAP_BENCH_COLD", "")
    if cold:
        context["zecap_cold"] = cold
    for name in names:
        benchmarks += aggregate(plain_name(name), samples[name])
    with open(args.out, "w") as f:
        json.dump({"context": context, "benchmarks": benchmarks}, f, indent=1)


if __name__ == "__main__":
    main()
