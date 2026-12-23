#!/usr/bin/env python3
"""Compare two perf results.json files and say what changed.

usage: perf/compare.py NEW.json [OLD.json] [--cpu-limit 25] [--rss-limit 15]
                       [--fail-on-regression]

Prints a markdown table (fit for the GitHub step summary). Exit status is 1 when
the new run is illegal, or, with --fail-on-regression, when CPU time or memory
grew by more than the limits. A change in overflow or wirelength is reported as
a behaviour change but never fails the job: it is often intended.
"""
import argparse
import json
import sys


def pct(new, old):
    """The growth from old to new, in percent."""
    return 100.0 * (new - old) / old if old else 0.0


COSTS = (("cpu_s", "CPU seconds"), ("wall_s", "wall seconds"), ("rss_mb", "peak memory MB"))
RESULTS = (("overflow", "total overflow"), ("wirelength", "scored wirelength"))


def parse_args():
    """The command line."""
    ap = argparse.ArgumentParser()
    ap.add_argument("new")
    ap.add_argument("old", nargs="?")
    ap.add_argument("--cpu-limit", type=float, default=25.0, help="percent CPU growth that counts as a regression")
    ap.add_argument("--rss-limit", type=float, default=15.0, help="percent peak-memory growth that counts as a regression")
    ap.add_argument("--fail-on-regression", action="store_true")
    return ap.parse_args()


def print_first(nb):
    """Prints this run's figures when there is no earlier result."""
    print("No earlier result to compare with; this run becomes the first data point.")
    print()
    print("| metric | this run |")
    print("|---|---|")
    for k, label in COSTS + RESULTS:
        print("| %s | %s |" % (label, nb[k]))


def print_changes(ob, nb):
    """Prints the table of the earlier run's figures against this one's."""
    print("| metric | before | now | change |")
    print("|---|---|---|---|")
    for k, label in COSTS:
        print("| %s | %s | %s | %+.1f%% |" % (label, ob[k], nb[k], pct(nb[k], ob[k])))
    for k, label in RESULTS:
        print("| %s | %s | %s | %s |" % (label, ob[k], nb[k], "same" if ob[k] == nb[k] else "CHANGED"))
    print()


def growth_problems(old, new, a):
    """The CPU time and memory that grew past their limits, where the two runs can be compared strictly."""
    ob, nb = old["best"], new["best"]
    if any(old.get(k) != new.get(k) for k in ("platform", "compiler", "cpu")):
        print("The earlier run used a different compiler or platform, or CPU, so timings are not compared strictly.")
        return []
    problems = []
    if pct(nb["cpu_s"], ob["cpu_s"]) > a.cpu_limit:
        problems.append("CPU time grew %.1f%% (limit %.0f%%)" % (pct(nb["cpu_s"], ob["cpu_s"]), a.cpu_limit))
    if pct(nb["rss_mb"], ob["rss_mb"]) > a.rss_limit:
        problems.append("peak memory grew %.1f%% (limit %.0f%%)" % (pct(nb["rss_mb"], ob["rss_mb"]), a.rss_limit))
    if (nb["overflow"], nb["wirelength"]) != (ob["overflow"], ob["wirelength"]):
        print("Behaviour change: the routes differ from the earlier run (overflow or wirelength moved).")
        print()
    return problems


def read_old(path):
    """The earlier result, or None if there is none or it cannot be read."""
    if not path:
        return None
    try:
        return json.load(open(path))
    except (OSError, ValueError):
        return None


def main():
    """The command line: compares two result files and prints the changes."""
    a = parse_args()
    new = json.load(open(a.new))
    print("### Router timing: %s" % new["router"])
    print()
    print("%s, %s, %s" % (new["compiler"], new["platform"], new.get("cpu", "unknown CPU")))
    print()
    hard = []
    if not new["legal"]:
        hard.append("the routed output is not legal (see verify*.txt)")
    if not new["repeatable"]:
        hard.append("repeat runs gave different overflow or wirelength: the router is not deterministic here")
    old = read_old(a.old)
    soft = []
    if old is None:
        print_first(new["best"])
    else:
        print_changes(old["best"], new["best"])
        soft = growth_problems(old, new, a)
    if hard or soft:
        print("**Problems:**")
        for p in hard + soft:
            print("- " + p)
    else:
        print("No problems found.")
    return 1 if hard or (soft and a.fail_on_regression) else 0


if __name__ == "__main__":
    sys.exit(main())
