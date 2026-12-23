#!/usr/bin/env python3
"""search_bidir_sim.py -- two-ended search on real region-stage searches (HISTORY_COST_SWEEP.md Part 196).
Standard library only.

  python3 gr/search_bidir_sim.py 'PREFIX.*.bin' [--out table.tsv]

Reads pd39route's search dumps (PD39ROUTE_SEARCH_DUMP) with search_bound_sim.load. For each instance, exact
bidirectional Dijkstra: one search from the sources, one from the sinks, the side with fewer settled nodes expanded
next (so the work is about twice the cheaper side's, whichever that is); mu is the cheapest meeting seen when an
edge is relaxed onto a node the other side has reached; stop when the two queue tops sum to at least mu. Exact: mu
must equal the dumped found cost. Reported: settled nodes (both sides) against the router's own expansions, and the
one-ended counts for reference: forward = count{g* < C}, backward = count{h* < C}.
"""
import argparse
import glob
import heapq
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from search_bound_sim import INF, dijkstra, load, neighbours, outside, stage_of, tiles_box


class TwoEnded:
    """An exact search from both ends at once, always growing the side with fewer settled nodes. key(side, d, v) is a
    node's place in the queue at distance d; the search stops when the two queue tops sum to the cheapest meeting
    plus `off`."""

    def __init__(self, box, S, T, key, off):
        """Starts one queue at the sources S and one at the sinks T; box is (w, h, horizontal costs, vertical costs)."""
        n = box[0] * box[1]
        self.box, self.key, self.off = box, key, off
        self.dist = [INF] * n, [INF] * n
        self.done = [False] * n, [False] * n
        self.pq = [], []
        self.settled = [0, 0]
        for side, starts in ((0, S), (1, T)):
            for v in starts:
                self.dist[side][v] = 0.0
                self.pq[side].append((key(side, 0.0, v), v))
            heapq.heapify(self.pq[side])
        self.mu = 0.0 if any(self.dist[1][v] == 0.0 for v in S) else INF  # the cheapest meeting so far

    def expand(self, side, u):
        """Settles node u from one side: relaxes its edges and notes any cheaper meeting."""
        self.done[side][u] = True
        self.settled[side] += 1
        D, orig = self.dist[side], self.dist[1 - side]
        for v, c in neighbours(*self.box, u):
            nd = D[u] + c
            if nd < D[v]:
                D[v] = nd
                heapq.heappush(self.pq[side], (self.key(side, nd, v), v))
            if orig[v] < INF and nd + orig[v] < self.mu:
                self.mu = nd + orig[v]

    def run(self):
        """Searches until no cheaper meeting is possible: (its cost, the nodes settled from each side)."""
        pq = self.pq
        while pq[0] and pq[1] and pq[0][0][0] + pq[1][0][0] < self.mu + self.off:
            side = 0 if self.settled[0] <= self.settled[1] else 1
            _, u = heapq.heappop(pq[side])
            if not self.done[side][u]:
                self.expand(side, u)
        return self.mu, self.settled


def bidir(w, h, hc, vc, S, T):
    """Bidirectional Dijkstra from S and T, always growing the side with fewer settled nodes."""
    return TwoEnded((w, h, hc, vc), S, T, lambda side, d, v: d, 0.0).run()


def bidir_astar(w, h, hc, vc, S, T, hs):
    """Part 199: bidirectional A* with consistent average potentials. h_t(v) = hs x Manhattan distance to the sinks'
    bounding box, h_s(v) likewise to the sources'; p = (h_t - h_s) / 2 changes by at most hs per step and every edge
    costs at least hs, so the reduced costs c - p(u) + p(v) are >= 0. A super source at p_S = min over sources of p
    and a super sink at p_T = max over sinks keep the zero-cost entry edges non-negative. Keys: forward
    d + p(v) - p_S, backward d - p(v) + p_T; stop when the tops sum to mu + p_T - p_S."""
    tb, sb = tiles_box(w, T), tiles_box(w, S)

    def pot(v):
        """The potential of node v: half the difference of its distances to the two boxes, scaled."""
        x, y = v % w, v // w
        to_sinks, to_sources = (outside(x, b[0], b[1]) + outside(y, b[2], b[3]) for b in (tb, sb))
        return 0.5 * hs * (to_sinks - to_sources)

    pS = min(pot(v) for v in S)
    pT = max(pot(v) for v in T)

    def key(side, d, v):
        """A node's place in its side's queue: its distance by reduced costs."""
        return d + pot(v) - pS if side == 0 else d - pot(v) + pT
    return TwoEnded((w, h, hc, vc), S, T, key, pT - pS).run()


def med(xs):
    """The median of xs, 0 if empty."""
    xs = sorted(xs)
    return xs[len(xs) // 2] if xs else 0.0


STAGES = {2: 'slow tier', 1: 'region stage', 0: 'elsewhere (refinement, reclaim, rebuild)', -1: 'untagged'}


def measure(p, astar):
    """Simulates one dumped search: its row of the table, or None without a source or sink."""
    w, h, hc, vc, S, T, C, pops, hs = load(p)
    if not S or not T:
        return None
    mu, st = bidir(w, h, hc, vc, S, T)
    mua, sta = bidir_astar(w, h, hc, vc, S, T, hs) if astar else (mu, st)
    g = dijkstra(w, h, hc, vc, S)
    hb = dijkstra(w, h, hc, vc, T)
    Cs = min(g[t] for t in T)
    tol = 1e-12 * max(1.0, Cs)
    return {'file': os.path.basename(p), 'box': sum(1 for d in g if d < INF), 'pops': pops,
            'ok': abs(mu - C) <= 1e-9 * max(1.0, abs(C)), 'f': st[0], 'b': st[1], 'both': st[0] + st[1],
            'fwd': sum(1 for d in g if d < Cs - tol), 'bwd': sum(1 for v in range(w * h) if g[v] < INF and hb[v] < Cs - tol),
            'ns': len(S), 'nt': len(T), 'stage': stage_of(p), 'af': sta[0], 'ab': sta[1],
            'aok': abs(mua - C) <= 1e-9 * max(1.0, abs(C))}


def write_table(path, rows):
    """Writes one line per instance."""
    with open(path, 'w') as f:
        f.write('file\tbox\trouter_pops\tok\tbidir_fwd\tbidir_bwd\tone_ended_fwd\tone_ended_bwd\tsources\tsinks\tstage\tastar_fwd\tastar_bwd\n')
        f.writelines(f"{r['file']}\t{r['box']}\t{r['pops']:.0f}\t{int(r['ok'])}\t{r['f']}\t{r['b']}\t{r['fwd']}\t{r['bwd']}\t{r['ns']}\t{r['nt']}\t{r['stage']}\t{r['af']}\t{r['ab']}\n" for r in rows)


def print_totals(rows, P, B):
    """Prints the work of every search together: the router's expansions P, the two-ended search's B, the one-ended ones."""
    n = len(rows)
    print(f"{n} instances, {sum(r['ok'] for r in rows)} reproduce the found cost (bidirectional)")
    print(f"router expansions {P:.0f}; one-ended forward {sum(r['fwd'] for r in rows)}; one-ended backward {sum(r['bwd'] for r in rows)} "
          f"({100 * sum(r['bwd'] for r in rows) / P:.1f}% of the router's); the smaller of the two per instance "
          f"{sum(min(r['fwd'], r['bwd']) for r in rows)} ({100 * sum(min(r['fwd'], r['bwd']) for r in rows) / P:.1f}%)")
    print(f"bidirectional settled {B} ({100 * B / P:.2f}% of the router's): {P / B:.1f}x fewer; forward side {sum(r['f'] for r in rows)}, backward {sum(r['b'] for r in rows)}")
    ratios = sorted(r['pops'] / max(1, r['both']) for r in rows)
    print(f"per instance, router / bidirectional: min {ratios[0]:.1f}x, 10th percentile {ratios[n // 10]:.1f}x, median {med(ratios):.1f}x, "
          f"90th {ratios[(9 * n) // 10]:.1f}x, max {ratios[-1]:.0f}x; instances under 2x: {sum(1 for x in ratios if x < 2)}")


def print_by_stage(rows, P):
    """Prints each stage's share of the router's expansions P and what the two-ended search saves there."""
    print('by stage (a uniform sample of searches estimates each stage\'s share of all expansions):')
    for st, name in STAGES.items():
        rs = [r for r in rows if r['stage'] == st]
        if not rs:
            continue
        p_, b_ = sum(r['pops'] for r in rs), sum(r['both'] for r in rs)
        rr = sorted(r['pops'] / max(1, r['both']) for r in rs)
        worse = sum(1 for x in rr if x < 1)
        print(f"  {name}: {len(rs)} searches, router expansions {p_:.0f} ({100 * p_ / P:.1f}% of the sample's), "
              f"bidirectional {b_} -> {p_ / max(1, b_):.1f}x fewer; median search {med(rr):.1f}x; "
              f"{worse} searches ({100 * worse / len(rs):.0f}%) need more, costing {sum(r['both'] - r['pops'] for r in rs if r['both'] > r['pops']):.0f} extra")


def print_policies(rows):
    """Part 199: the expansions of each search policy per stage -- what a per-search choice could add."""
    print(f"bidirectional A* (average potentials): {sum(r['aok'] for r in rows)} of {len(rows)} reproduce the found cost")
    groups = [(name, [r for r in rows if r['stage'] == st]) for st, name in STAGES.items()]
    groups = [(name, rs) for name, rs in groups if rs] + [('all', rows)]
    policies = [('one-ended A* (the router)', lambda r: r['pops']),
                ('bidirectional Dijkstra (PD39ROUTE_SEARCH_BIDIR)', lambda r: r['both']),
                ('bidirectional A*', lambda r: r['af'] + r['ab']),
                ('the better of one-ended and bidirectional, per search (oracle)', lambda r: min(r['pops'], r['both']))]
    policies += [(f'one-ended up to {N} expansions, then restart two-ended', lambda r, N=N: r['pops'] if r['pops'] <= N else N + r['both'])
                 for N in (250, 500, 1000, 2000, 4000, 8000)]
    print('\t'.join(['policy'] + [name for name, _ in groups]))
    for label, work in policies:
        print('\t'.join([label] + [f'{sum(work(r) for r in rs):.0f}' for _, rs in groups]))


def main():
    """The command line: simulates every dumped search and prints the table."""
    ap = argparse.ArgumentParser()
    ap.add_argument('pattern')
    ap.add_argument('--out')
    ap.add_argument('--astar', action='store_true', help='also bidirectional A* and the hybrid policies (Part 199)')
    a = ap.parse_args()
    files = sorted(glob.glob(a.pattern), key=lambda p: (len(p), p))
    rows = [r for r in (measure(p, a.astar) for p in files) if r]
    if a.out:
        write_table(a.out, rows)
    P = sum(r['pops'] for r in rows)
    B = sum(r['both'] for r in rows)
    print_totals(rows, P, B)
    if any(r['stage'] >= 0 for r in rows):
        print_by_stage(rows, P)
    if a.astar:
        print_policies(rows)
    top = sorted(rows, key=lambda r: -r['both'])[:10]
    print('largest bidirectional instances: ' + '; '.join(f"{r['file']} {r['both']} of box {r['box']} ({r['ns']} sources, {r['nt']} sinks)" for r in top[:5]))
    print(f"share of bidirectional work in the 10 largest instances: {100 * sum(r['both'] for r in top) / B:.1f}%")


if __name__ == '__main__':
    main()
