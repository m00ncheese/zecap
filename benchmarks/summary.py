#!/usr/bin/env python3
"""Prints the summary figures quoted in README.md from the JSON that run_layouts.py writes.

    python3 benchmarks/summary.py build/bench_results/gcc.json build/bench_results/clang.json

report.py prints the per-case tables; this script prints what those tables do not show:
- how much the time of each benchmark depends on the memory layout (min and max over processes);
- the cost of two extra layers (layers minus keep, same case);
- the long-string benchmark (model A against model B);
- "reads always, keeps sometimes": each style against the best of the three ordinary signatures;
- lists through type erasure: cost per element and per call, from 8 and 128 elements.

Times are the medians over processes, in ns.
"""
import json
import statistics
import sys
from collections import defaultdict


def load(path):
    rows = defaultdict(dict)
    for b in json.load(open(path))["benchmarks"]:
        agg = b.get("aggregate_name")
        if agg in ("median", "min", "max"):
            rows[b["run_name"]][agg] = b["real_time"]
            if agg == "median":
                rows[b["run_name"]]["allocs"] = b.get("allocs", 0)
    return rows


def pct(x):
    return f"{x * 100:+.0f}%"


def layout_spread(rows):
    spreads = sorted(((r["max"] / r["min"] - 1, n) for n, r in rows.items() if r.get("min")), reverse=True)
    n = len(spreads)
    if n == 0:
        print("  no min and max in this file: it was not written by run_layouts.py")
        return
    print(f"  cells: {n}")
    for limit in (0.05, 0.10, 0.30):
        k = sum(s > limit for s, _ in spreads)
        print(f"  worst layout slower than best by more than {limit:.0%}: {k} ({k / n:.1%})")
    print(f"  median spread: {statistics.median(s for s, _ in spreads):.1%}")
    print("  largest:")
    for s, name in spreads[:12]:
        r = rows[name]
        print(f"    {name}: {r['min']:.1f}..{r['max']:.1f} ns, {pct(s)}")


def layers(rows):
    styles = ["by_value", "by_view", "forward", "arg_take", "arg_assign", "rc_move", "rc_copy"]
    for src in ("literal", "view", "lvalue", "rvalue"):
        cells = []
        for st in styles:
            one = rows.get(f"keep/overwrite/long/{src}/{st}", {}).get("median")
            three = rows.get(f"layers/overwrite/long/{src}/{st}", {}).get("median")
            if three is not None:
                extra = f" (+{three - one:.1f})" if one is not None else ""
                cells.append(f"{st} {three:.1f}{extra}")
        print(f"  overwrite/long/{src}: " + ", ".join(cells))


def long_strings(rows):
    for op in ("store", "fan_out"):
        cells = [f"{t} {rows[f'long/{op}/{t}']['median']:.1f} ({rows[f'long/{op}/{t}']['allocs']:.0f} malloc)"
                 for t in ("std_string", "zecap_string", "rc_string") if f"long/{op}/{t}" in rows]
        print(f"  {op}: " + ", ".join(cells))


def maybe(rows):
    ordinary = ("by_view", "by_cref", "by_value")
    for group in ("maybe", "maybe_fresh"):
        cases = defaultdict(dict)
        for name, r in rows.items():
            parts = name.split("/")
            if parts[0] == group:
                cases["/".join(parts[1:-1])][parts[-1]] = r["median"]
        if not cases:
            continue
        print(f"  {group}: {len(cases)} cases; each style against the best of {', '.join(ordinary)}")
        for style in ("by_view", "by_cref", "by_value", "overloads", "arg"):
            ratios = [c[style] / min(c[o] for o in ordinary) - 1 for c in cases.values() if style in c]
            print(f"    {style:10} median {pct(statistics.median(ratios))}, worst {pct(max(ratios))}, "
                  f"worse than +25% in {sum(x > 0.25 for x in ratios)}")
        if group == "maybe":
            for share in ("never", "1in10", "1in2", "always"):
                ratios = [c["arg"] / min(c[o] for o in ordinary) - 1
                          for k, c in cases.items() if k.split("/")[0] == share]
                print(f"    arg, keeps {share}: median {pct(statistics.median(ratios))}, worst {pct(max(ratios))}")


def list_any(rows):
    styles = ["vector_cref", "span", "forward", "arg_for_each", "callback", "any_view", "any_view_ref"]
    print("  read, short strings: per element = (t128 - t8) / 120, per call = t8 - 8 * element")
    for src in ("view", "lvalue", "rvalue"):
        for st in styles:
            t8 = rows.get(f"list_any/read/8/short/{src}/{st}", {}).get("median")
            t128 = rows.get(f"list_any/read/128/short/{src}/{st}", {}).get("median")
            if t8 is None or t128 is None:
                continue
            element = (t128 - t8) / 120
            print(f"    {src:7} {st:13} element {element:5.2f}  call {t8 - 8 * element:5.1f}")
    cells = [f"{st} {rows[f'list_any/read/8/short/literal/{st}']['median']:.1f}"
             for st in styles if f"list_any/read/8/short/literal/{st}" in rows]
    print("  read, 8 short braced literals: " + ", ".join(cells))
    print("  keep:")
    for name in sorted(n for n in rows if n.startswith("list_any/keep/")):
        r = rows[name]
        print(f"    {name}: {r['median']:.1f} ({r['allocs']:.1f} malloc)")


def main():
    for path in sys.argv[1:]:
        rows = load(path)
        print(f"=== {path}")
        print("layout spread:")
        layout_spread(rows)
        print("three layers (in brackets: the extra over keep, same case):")
        layers(rows)
        print("long strings, 200 characters:")
        long_strings(rows)
        print("reads always, keeps sometimes:")
        maybe(rows)
        print("lists through type erasure:")
        list_any(rows)


if __name__ == "__main__":
    main()
