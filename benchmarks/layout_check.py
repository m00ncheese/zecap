#!/usr/bin/env python3
"""Checks how much one benchmark's time depends on the memory layout of the process.

    python3 benchmarks/layout_check.py build/gcc-release/bin/zecap_benchmarks \
        'keep/fresh/short/view/arg_assign' --processes 10

Runs the benchmark in N processes with ASLR (each process gets its own random placement of stack and
heap) and in N processes without it (setarch -R: every process gets the same placement). Each process
repeats the benchmark 5 times. For each process it prints:
- the median of the 5 repetitions and their spread (max / min - 1): the noise within one process;
- per benchmark iteration, from perf stat over the whole process: store-forwarding blocks
  (ld_blocks.store_forward) and branch mispredictions. perf counts the whole process, calibration
  included, so these are a little high; compare processes with each other, not with a cycle count.

If the spread between processes is much larger than the spread within one, the time depends on the
layout. Pinned to CPU 2, like run_layouts.py; prepare the machine first (scripts/bench_machine.sh on).
"""
import argparse
import json
import platform
import statistics
import subprocess

EVENTS = ["ld_blocks.store_forward", "branch-misses"]


def run(binary, name, aslr, cpu, min_time):
    cmd = ["taskset", "-c", str(cpu)]
    if not aslr:
        cmd += ["setarch", platform.machine(), "-R"]
    cmd += ["perf", "stat", "-x", ",", "-e", ",".join(EVENTS), "--",
            binary, f"--benchmark_filter=^{name}$", "--benchmark_repetitions=5",
            f"--benchmark_min_time={min_time}", "--benchmark_format=json"]
    out = subprocess.run(cmd, check=True, capture_output=True, text=True)
    runs = [b for b in json.loads(out.stdout)["benchmarks"] if b.get("run_type") == "iteration"]
    times = [b["real_time"] for b in runs]
    iterations = sum(b["iterations"] for b in runs)
    counters = {}
    for line in out.stderr.splitlines():
        fields = line.split(",")
        if len(fields) > 2 and fields[2] in EVENTS and fields[0].strip().isdigit():
            counters[fields[2]] = int(fields[0]) / iterations
    return statistics.median(times), max(times) / min(times) - 1, counters


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    parser.add_argument("names", nargs="+", help="exact benchmark names")
    parser.add_argument("--processes", type=int, default=10)
    parser.add_argument("--cpu", type=int, default=2)
    parser.add_argument("--min-time", default="0.1s")
    args = parser.parse_args()
    for name in args.names:
        print(f"=== {name}")
        for aslr in (True, False):
            results = [run(args.binary, name, aslr, args.cpu, args.min_time) for _ in range(args.processes)]
            medians = [r[0] for r in results]
            print(f"  ASLR {'on ' if aslr else 'off'}: medians {min(medians):.2f}..{max(medians):.2f} ns, "
                  f"between processes {max(medians) / min(medians) - 1:.1%}, "
                  f"within a process at most {max(r[1] for r in results):.1%}")
            for median, spread, counters in results:
                extra = ", ".join(f"{e} {counters.get(e, float('nan')):.2f}" for e in EVENTS)
                print(f"    {median:8.2f} ns  within {spread:5.1%}  per iteration: {extra}")


if __name__ == "__main__":
    main()
