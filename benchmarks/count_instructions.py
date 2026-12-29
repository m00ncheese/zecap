#!/usr/bin/env python3
"""Counts the instructions and branches one iteration of each benchmark executes, user space
only, with perf stat: the length of the call's path, which in cold code decides how much of it
has to be fetched again.

    python3 benchmarks/count_instructions.py build/gcc-release/bin/zecap_benchmarks \
        '^(read|keep|multi|maybe)/' build/bench_results/instructions_gcc.json

Each benchmark runs twice, with N and 2N iterations; the difference over N is what one
iteration costs, with the program's start and Google Benchmark's own work taken out. The
loop's own few instructions stay in, alike for every style. Counts are exact up to a few
instructions of noise, and do not depend on the machine's load, so this may run on any CPU.

Output: {"benchmarks": {name: {"instructions": n, "branches": n}}}.
"""
import argparse
import json
import subprocess
import sys

EVENTS = ["instructions:u", "branches:u"]


def count(binary, name, iterations):
    out = subprocess.run(
        ["perf", "stat", "-x,", "-e", ",".join(EVENTS), binary, f"--benchmark_filter=^{name}$",
         f"--benchmark_min_time={iterations}x"],
        check=True, capture_output=True, text=True).stderr
    values = {}
    for line in out.splitlines():
        fields = line.split(",")
        if len(fields) > 2 and fields[2] in EVENTS:
            values[fields[2].split(":")[0]] = float(fields[0])
    if len(values) != len(EVENTS):
        sys.exit(f"{name}: perf stat gave {out!r}")
    return values


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    parser.add_argument("filter", help="regex of benchmark names, as --benchmark_filter")
    parser.add_argument("out", help="JSON file to write")
    parser.add_argument("--iterations", type=int, default=200000, help="N (default 200000)")
    args = parser.parse_args()

    names = subprocess.run([args.binary, "--benchmark_list_tests", f"--benchmark_filter={args.filter}"],
                           check=True, capture_output=True, text=True).stdout.split()
    result = {}
    for name in names:
        once = count(args.binary, name, args.iterations)
        twice = count(args.binary, name, 2 * args.iterations)
        result[name] = {k: round((twice[k] - once[k]) / args.iterations, 1) for k in once}
    with open(args.out, "w") as f:
        json.dump({"benchmarks": result}, f, indent=1)


if __name__ == "__main__":
    main()
