#!/usr/bin/env python3
"""Turns Google Benchmark JSON (run with --benchmark_repetitions and aggregates) into the
markdown tables.

    python3 benchmarks/report.py build/bench_results/gcc.json build/bench_results/clang.json

With --criterion first, prints instead the check against the success criterion: StringArg
against the best and the worst ordinary way of writing the parameter, case by case.

    python3 benchmarks/report.py --criterion build/bench_results/gcc.json build/bench_results/clang.json

With --replace first, prints the check against the signature StringArg replaces in existing
code (const std::string&, string_view, std::string by value), each on its own: is the call no
worse than before the replacement, or better.

    python3 benchmarks/report.py --replace build/bench_results/gcc.json build/bench_results/clang.json

Each cell is the median time in ns over the repetitions, then the allocations per iteration
in brackets when there are any. A cell is marked with ~ when the repetitions spread by more
than 5% (coefficient of variation): read it as noisy.
"""
import json
import sys
from collections import OrderedDict

KEEP_STYLES = ["by_value", "by_view", "overloads", "forward", "arg_take", "arg_assign", "rc"]
LAYER_STYLES = ["by_value", "by_view", "forward", "arg_take", "arg_assign", "rc_move", "rc_copy"]
READ_STYLES = ["view", "cref", "forward", "arg", "rc"]
LIST_READ_STYLES = ["vector_cref", "span", "forward", "arg_for_each"]
LIST_KEEP_STYLES = ["by_value", "span", "forward", "arg_take", "arg_take_strings"]
# Benchmark 11 (bench_list_any.cpp): the same against two type erasures, 8 and 128 elements.
LIST_ANY_READ_STYLES = ["vector_cref", "span", "forward", "arg_for_each", "callback", "any_view", "any_view_ref"]
LIST_ANY_KEEP_STYLES = ["by_value", "span", "forward", "arg_take_strings", "callback", "any_view"]
LIST_ANY_SIZES = ["8", "128"]
SOURCES = ["literal", "view", "lvalue", "rvalue"]


def load(path):
    with open(path) as f:
        data = json.load(f)
    runs = {}
    for b in data["benchmarks"]:
        if b.get("run_type") != "aggregate":
            continue
        entry = runs.setdefault(b["run_name"], {})
        entry[b["aggregate_name"]] = b
    return data["context"], runs


def cell(runs, name, unit="ns"):
    entry = runs.get(name)
    if not entry or "median" not in entry:
        return "-"
    median = entry["median"]
    value = median["real_time"]
    if median.get("time_unit", "ns") != "ns":
        scale = {"us": 1e3, "ms": 1e6, "s": 1e9}[median["time_unit"]]
        value *= scale
    items = median.get("items_per_second")
    if items:  # map/insert: one iteration builds a whole map; report the time per key
        value = 1e9 / items
    text = f"{value:.1f}" if value < 100 else f"{value:.0f}"
    cv = entry.get("cv", {}).get("real_time")
    if cv is not None and cv > 0.05:
        text = "~" + text
    allocs = median.get("allocs")
    if allocs is None:
        allocs = median.get("allocs_per_key")
    if allocs:
        text += f" ({allocs:.3g})"
    return text


def table(header, rows):
    out = ["| " + " | ".join(header) + " |", "|" + "|".join("---" for _ in header) + "|"]
    for row in rows:
        out.append("| " + " | ".join(row) + " |")
    return "\n".join(out)


def styled_tables(runs, group, styles, scenarios, lengths):
    parts = []
    for scenario in scenarios:
        for length in lengths:
            prefix = f"{group}/{scenario}/{length}" if scenario else f"{group}/{length}"
            rows = []
            for source in SOURCES:
                if not any(f"{prefix}/{source}/{s}" in runs for s in styles):
                    continue
                rows.append([source] + [cell(runs, f"{prefix}/{source}/{s}") for s in styles])
            if rows:
                title = f"`{prefix}`"
                parts.append(f"{title}\n\n" + table(["source"] + styles, rows))
    return "\n\n".join(parts)


def map_tables(runs):
    parts = []
    for op in ["find", "insert"]:
        names = sorted({n.split("/")[3] for n in runs if n.startswith(f"map/{op}/")})
        order = ["std_string_build_key", "std_string", "zecap_string", "rc_string"]
        names = [n for n in order if n in names] + [n for n in names if n not in order]
        rows = []
        for length in ["short", "long"]:
            rows.append([length] + [cell(runs, f"map/{op}/{length}/{n}") for n in names])
        parts.append(f"`map/{op}` (ns per {'lookup' if op == 'find' else 'key'})\n\n" + table(["keys"] + names, rows))
    return "\n\n".join(parts)


def long_tables(runs):
    names = ["std_string", "zecap_string", "rc_string"]
    rows = []
    for op in ["store", "fan_out"]:
        rows.append([op] + [cell(runs, f"long/{op}/{n}") for n in names])
    return table(["operation"] + names, rows)


# --- The success criterion ----------------------------------------------------------------------
# StringArg against the ordinary ways of writing the parameter, in every case:
#   not worse than the best of them:   at most max(5%, 0.5 ns) slower, and no more allocations;
#   much better than the worst of them: fewer allocations, or at least 25% faster.
# The thresholds are proposed, not settled: see README.md, section 4.
NOT_WORSE_PCT = 0.05
NOT_WORSE_NS = 0.5
MUCH_BETTER_PCT = 0.25

ORDINARY = {
    "keep": ["by_value", "by_view", "overloads", "forward"],
    "layers": ["by_value", "by_view", "forward"],
    "read": ["view", "cref", "forward"],
    "list_read": ["vector_cref", "span", "forward"],
    "list_keep": ["by_value", "span", "forward"],
    "list_any/read": ["vector_cref", "span", "forward"],
    "list_any/keep": ["by_value", "span", "forward"],
}
ARG = {"keep": "arg_assign", "layers": "arg_assign", "read": "arg",
       "list_read": "arg_for_each", "list_keep": "arg_take",
       "list_any/read": "arg_for_each", "list_any/keep": "arg_take_strings"}


def median_and_allocs(runs, name):
    entry = runs.get(name)
    if not entry or "median" not in entry:
        return None
    median = entry["median"]
    return median["real_time"], median.get("allocs") or 0


def compare(runs, prefix, group):
    arg = median_and_allocs(runs, f"{prefix}/{ARG[group]}")
    ordinary = {s: median_and_allocs(runs, f"{prefix}/{s}") for s in ORDINARY[group]}
    ordinary = {s: v for s, v in ordinary.items() if v}
    if not arg or not ordinary:
        return None
    best = min(ordinary, key=lambda s: ordinary[s][0])
    worst = max(ordinary, key=lambda s: (ordinary[s][1], ordinary[s][0]))
    return arg, best, ordinary[best], worst, ordinary[worst]


def percent(a, b):
    return f"{100 * (a / b - 1):+.0f}%"


def criterion_cell(result):
    (t, allocs), best, (bt, ballocs), worst, (wt, wallocs) = result
    not_worse = allocs <= ballocs and t - bt <= max(NOT_WORSE_PCT * bt, NOT_WORSE_NS)
    much_better = allocs < wallocs or t <= (1 - MUCH_BETTER_PCT) * wt
    vs_best = f"{t:.1f} / {bt:.1f} {best} {percent(t, bt)}"
    if allocs != ballocs:
        vs_best += f" ({allocs:.3g} / {ballocs:.3g} malloc)"
    vs_worst = f"{percent(t, wt)} vs {worst}"
    if allocs != wallocs:
        vs_worst += f" ({allocs:.3g} / {wallocs:.3g} malloc)"
    return ("yes" if not_worse else "NO") + " " + vs_best, ("yes" if much_better else "NO") + " " + vs_worst


def criterion_tables(compilers):
    """compilers: [(label, runs)]. One table per group, one row per case."""
    parts = []
    for group, scenarios in [("keep", ["overwrite", "fresh"]), ("layers", ["overwrite", "fresh"]), ("read", [None]),
                             ("list_read", [None]), ("list_keep", ["fresh"]),
                             ("list_any/read", LIST_ANY_SIZES), ("list_any/keep", LIST_ANY_SIZES)]:
        header = ["case"]
        for label, _ in compilers:
            header += [f"{label}: not worse than the best", f"{label}: better than the worst"]
        rows = []
        for scenario in scenarios:
            for length in ["short", "long"]:
                for source in SOURCES:
                    prefix = "/".join(p for p in [group, scenario, length, source] if p)
                    row = [f"`{prefix}`"]
                    for _, runs in compilers:
                        result = compare(runs, prefix, group)
                        row += list(criterion_cell(result)) if result else ["-", "-"]
                    if any(c != "-" for c in row[1:]):
                        rows.append(row)
        if rows:  # a run may hold only some of the groups
            parts.append(f"### {group}\n\n" + table(header, rows))
    return "\n\n".join(parts)


# --- Against the replaced signature ------------------------------------------------------------
# For each case and each signature that existing code has, StringArg in its place:
#   better:     fewer allocations, or at least 25% faster;
#   ok:         at most max(5%, 0.5 ns) slower, and no more allocations;
#   WORSE:      anything else.
# A std::string by value is replaced by the body that takes every argument first (arg_take):
# it keeps the by-value behaviour when an argument refers to a field (StringArgAliasingTest),
# and what it keeps can be captured by a deferred lambda. const std::string& and string_view
# are replaced by field.assign() (arg_assign), which they already behaved like.
# group: (scenarios, sources, {replaced signature: (its style, the StringArg style)})
REPLACED = {
    "read": ([None], SOURCES, {"const std::string&": ("cref", "arg"), "string_view": ("view", "arg")}),
    "keep": (["overwrite", "fresh"], SOURCES,
             {"string_view": ("by_view", "arg_assign"), "std::string": ("by_value", "arg_take")}),
    "multi": (["read", "overwrite", "fresh"], None,
              {"const std::string&": ("cref", "arg_assign"), "string_view": ("view", "arg_assign"),
               "std::string": ("value", "arg_take")}),
    # Reads always, keeps every N-th call (bench_maybe.cpp). "overloads" is the hand-written best,
    # one overload per kind of source: not a signature anyone replaces, a bound.
    "maybe": (["never", "1in10", "1in2", "always"], SOURCES,
              {"const std::string&": ("by_cref", "arg"), "string_view": ("by_view", "arg"),
               "std::string": ("by_value", "arg"), "overloads": ("overloads", "arg")}),
    # The same into a new, empty object every call: a cache entry made on a miss.
    "maybe_fresh": (["never", "1in10", "1in2", "always"], SOURCES,
                    {"const std::string&": ("by_cref", "arg"), "string_view": ("by_view", "arg"),
                     "std::string": ("by_value", "arg"), "overloads": ("overloads", "arg")}),
    # A list of strings: StringListArg in place of a vector, a span, or a type erasure. The keep
    # side is take_strings(), into the same std::vector<std::string> field as the others.
    "list_read": ([None], SOURCES, {"const std::vector<std::string>&": ("vector_cref", "arg_for_each"),
                                    "span<const string_view>": ("span", "arg_for_each")}),
    "list_keep": (["fresh"], SOURCES, {"std::vector<std::string>": ("by_value", "arg_take_strings"),
                                       "span<const string_view>": ("span", "arg_take_strings")}),
    "list_any/read": (LIST_ANY_SIZES, SOURCES,
                      {"const std::vector<std::string>&": ("vector_cref", "arg_for_each"),
                       "span<const string_view>": ("span", "arg_for_each"),
                       "callback": ("callback", "arg_for_each"), "any_view": ("any_view", "arg_for_each")}),
    "list_any/keep": (LIST_ANY_SIZES, SOURCES,
                      {"std::vector<std::string>": ("by_value", "arg_take_strings"),
                       "span<const string_view>": ("span", "arg_take_strings"),
                       "callback": ("callback", "arg_take_strings"), "any_view": ("any_view", "arg_take_strings")}),
}
MULTI_ARITIES = ["2args", "3args"]
# Groups whose scenarios get a table and a summary line each; keep sums overwrite and fresh.
SPLIT_BY_SCENARIO = {"multi", "maybe", "maybe_fresh", "list_any/read", "list_any/keep"}


def replace_mark(new, old):
    (t, allocs), (ot, oallocs) = new, old
    pct = percent(t, ot)
    if allocs < oallocs or (allocs == oallocs and t <= (1 - MUCH_BETTER_PCT) * ot):
        mark = "better"
    elif allocs <= oallocs and t - ot <= max(NOT_WORSE_PCT * ot, NOT_WORSE_NS):
        mark = "ok"
    else:
        mark = "WORSE"
    text = f"{mark} {pct}"
    if allocs != oallocs:
        text += f" ({allocs:.3g}/{oallocs:.3g} malloc)"
    return mark, text


def replace_prefixes(runs, group, scenario):
    """The case prefixes of a group, in a stable order: sources as listed, or as found."""
    _, sources, _ = REPLACED[group]
    out = []
    for length in ["short", "long"]:
        if group == "multi":
            for arity in MULTI_ARITIES:
                base = f"multi/{scenario}/{arity}/{length}/"
                found = []
                for name in runs:
                    if name.startswith(base):
                        case = name[len(base):].rsplit("/", 1)[0]
                        if case not in found:
                            found.append(case)
                out += [base + c for c in found]
        else:
            out += ["/".join(p for p in [group, scenario, length, src] if p) for src in sources]
    return out


def replace_tables(compilers):
    parts = []
    summary = {}
    for group, (scenarios, _, signatures) in REPLACED.items():
        for scenario in scenarios:
            if group == "multi":
                styles = {sig: ("arg" if scenario == "read" else arg) for sig, (_, arg) in signatures.items()}
            else:
                styles = {sig: arg for sig, (_, arg) in signatures.items()}
            header = ["case"] + [f"{label}: instead of {sig}" for label, _ in compilers for sig in signatures]
            rows = []
            for prefix in replace_prefixes(compilers[0][1], group, scenario):
                row = [f"`{prefix}`"]
                for label, runs in compilers:
                    for sig, (old_style, _) in signatures.items():
                        new = median_and_allocs(runs, f"{prefix}/{styles[sig]}")
                        old = median_and_allocs(runs, f"{prefix}/{old_style}")
                        if not new or not old:
                            row.append("-")
                            continue
                        mark, text = replace_mark(new, old)
                        row.append(text)
                        key = (f"{group}/{scenario}" if group in SPLIT_BY_SCENARIO else group, label, sig)
                        summary.setdefault(key, {"better": 0, "ok": 0, "WORSE": 0})[mark] += 1
                if any(c != "-" for c in row[1:]):
                    rows.append(row)
            if rows:
                title = f"{group}/{scenario}" if group in SPLIT_BY_SCENARIO else group
                parts.append(f"### {title}\n\n" + table(header, rows))
    if summary:
        rows = [[f"`{g}`", label, sig, str(c["better"]), str(c["ok"]), str(c["WORSE"])]
                for (g, label, sig), c in summary.items()]
        parts.insert(0, "### Total\n\n" + table(["group", "compiler", "instead of", "better", "ok", "WORSE"], rows))
    return "\n\n".join(parts)


def main(paths):
    if paths and paths[0] == "--replace":
        compilers = []
        for path in paths[1:]:
            context, runs = load(path)
            compilers.append((path.rsplit("/", 1)[-1].removesuffix(".json"), runs))
        print(replace_tables(compilers))
        return
    if paths and paths[0] == "--criterion":
        compilers = []
        for path in paths[1:]:
            context, runs = load(path)
            compilers.append((path.rsplit("/", 1)[-1].removesuffix(".json"), runs))
        print(criterion_tables(compilers))
        return
    for path in paths:
        context, runs = load(path)
        print(f"### {path}\n")
        print(f"{context.get('date', '?')}, {context.get('num_cpus')} CPUs, "
              f"CPU scaling {'on' if context.get('cpu_scaling_enabled') else 'off'}\n")
        print("#### keep\n")
        print(styled_tables(runs, "keep", KEEP_STYLES, ["overwrite", "fresh"], ["short", "long"]) + "\n")
        print("#### read\n")
        print(styled_tables(runs, "read", READ_STYLES, [None], ["short", "long"]) + "\n")
        print("#### layers\n")
        print(styled_tables(runs, "layers", LAYER_STYLES, ["overwrite", "fresh"], ["short", "long"]) + "\n")
        if any(n.startswith("map/") for n in runs):
            print("#### map\n")
            print(map_tables(runs) + "\n")
        if any(n.startswith("long/") for n in runs):
            print("#### long\n")
            print(long_tables(runs) + "\n")
        print("#### list_read\n")
        print(styled_tables(runs, "list_read", LIST_READ_STYLES, [None], ["short", "long"]) + "\n")
        print("#### list_keep\n")
        print(styled_tables(runs, "list_keep", LIST_KEEP_STYLES, ["fresh"], ["short", "long"]) + "\n")
        if any(n.startswith("list_any/") for n in runs):
            print("#### list_any/read\n")
            print(styled_tables(runs, "list_any/read", LIST_ANY_READ_STYLES, LIST_ANY_SIZES, ["short", "long"]) + "\n")
            print("#### list_any/keep\n")
            print(styled_tables(runs, "list_any/keep", LIST_ANY_KEEP_STYLES, LIST_ANY_SIZES, ["short", "long"]) + "\n")


if __name__ == "__main__":
    main(sys.argv[1:])
