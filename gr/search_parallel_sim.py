#!/usr/bin/env python3
"""search_parallel_sim.py -- the ceiling of parallel search inside one net, measured on real region-stage searches
(HISTORY_COST_SWEEP.md Part 153). Standard library only.

  python3 gr/search_parallel_sim.py 'PREFIX.*.bin' [--threads 8] [--sync-us 2] [--edge-ns 60] [--pop-ns 150]

Each file is one search dumped by pd39route (PD39ROUTE_SEARCH_DUMP): the box, its 2D edge costs as the search saw
them (negative = no edge in that direction), sources, sinks, the cost the search found, its pops (A* expansions)
and its heuristic scale. For each:

  1. Dijkstra on the dumped costs must reproduce the found cost -- the check that the dump is the real instance;
  2. delta-stepping (Meyer and Sanders) is simulated for several bucket widths Delta: nodes are settled bucket by
     bucket; inside a bucket, light edges (cost <= Delta) are relaxed in phases until the bucket stays empty, then
     heavy edges once. Every phase is one parallel step ended by a barrier. Recorded: phases, edges scanned, nodes
     settled -- stopping once the cheapest sink is settled, as the router does;
  3. a time model: sequential = A* pops x pop-ns (the router's measured cost per expansion); parallel = per phase,
     edges / threads x edge-ns (a relaxation with an atomic minimum) plus sync-us. The speedup is their ratio.

Exact in cost (delta-stepping is an exact shortest-path method); the route among equal-cost ones may differ.
"""
import argparse
import glob
import heapq
import math

from search_dump import read_dump


def load(path):
    """Reads a search dump as a graph of (neighbour, cost) lists."""
    x0, y0, w, h, src, snk, hc, vc, C, pops, hs = read_dump(path)
    nodes_src = [(x - x0) + (y - y0) * w for x, y in src if x0 <= x < x0 + w and y0 <= y < y0 + h]
    nodes_snk = {(x - x0) + (y - y0) * w for x, y in snk if x0 <= x < x0 + w and y0 <= y < y0 + h}
    # adjacency as (neighbour, cost) lists
    adj = [[] for _ in range(w * h)]
    for y in range(h):
        for x in range(w - 1):
            c = hc[y * (w - 1) + x]
            if c >= 0:
                a, z = x + y * w, x + 1 + y * w
                adj[a].append((z, c))
                adj[z].append((a, c))
    for y in range(h - 1):
        for x in range(w):
            c = vc[y * w + x]
            if c >= 0:
                a, z = x + y * w, x + (y + 1) * w
                adj[a].append((z, c))
                adj[z].append((a, c))
    return dict(w=w, h=h, src=nodes_src, snk=nodes_snk, adj=adj, C=C, pops=int(pops), hs=hs,
                costs=[c for c in hc if c >= 0] + [c for c in vc if c >= 0])


def dijkstra(inst):
    """Dijkstra's search of the instance, up to its cheapest sink."""
    dist = {}
    q = [(0.0, s) for s in inst['src']]
    heapq.heapify(q)
    best = {s: 0.0 for s in inst['src']}
    pops = 0
    while q:
        d, v = heapq.heappop(q)
        if v in dist:
            continue
        dist[v] = d
        pops += 1
        if v in inst['snk']:
            return d, pops
        for u, c in inst['adj'][v]:
            nd = d + c
            if u not in dist and nd < best.get(u, math.inf):
                best[u] = nd
                heapq.heappush(q, (nd, u))
    return math.inf, pops


class DeltaStepping:
    """One simulated delta-stepping search: nodes are settled bucket by bucket, each `delta` wide."""

    def __init__(self, inst, delta):
        """Starts with the sources in the first bucket."""
        self.adj, self.delta = inst['adj'], delta
        self.dist, self.buckets = {}, {}
        self.phases = []  # edges scanned in each parallel phase
        for s in inst['src']:
            self.relax(s, 0.0)

    def relax(self, u, d):
        """Lowers node u's distance to d, moving it to its new bucket."""
        old = self.dist.get(u, math.inf)
        if d < old:
            if old < math.inf:
                self.buckets.get(int(old // self.delta), set()).discard(u)
            self.dist[u] = d
            self.buckets.setdefault(int(d // self.delta), set()).add(u)

    def scan(self, nodes, light):
        """One phase: relaxes the light (cost at most delta) or the heavy edges of the nodes."""
        scanned = 0
        for v in nodes:
            dv = self.dist[v]
            for u, c in self.adj[v]:
                if (c <= self.delta) == light:
                    scanned += 1
                    self.relax(u, dv + c)
        self.phases.append(scanned)

    def settle(self, i):
        """Empties bucket i: light edges until it stays empty, then the heavy edges once; returns the nodes settled."""
        S = set()
        while self.buckets.get(i):
            R = self.buckets.pop(i)
            S |= R
            self.scan(R, True)
        self.scan(S, False)
        self.buckets = {k: v for k, v in self.buckets.items() if v}
        return S


def delta_stepping(inst, delta):
    """Simulates delta-stepping: edges scanned per phase, their sum, nodes settled, and the cost found."""
    search = DeltaStepping(inst, delta)
    settled, best_sink = 0, math.inf
    while search.buckets:
        i = min(search.buckets)
        if best_sink < i * delta:  # the cheapest sink is settled: stop, as the router does
            break
        S = search.settle(i)
        settled += len(S)
        best_sink = min([best_sink] + [search.dist[v] for v in S if v in inst['snk']])
    return search.phases, sum(search.phases), settled, best_sink


def parse_args():
    """The command line."""
    ap = argparse.ArgumentParser()
    ap.add_argument('pattern')
    ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--sync-us', type=float, default=2.0)
    ap.add_argument('--edge-ns', type=float, default=60.0)
    ap.add_argument('--pop-ns', type=float, default=150.0)
    ap.add_argument('--limit', type=int, default=0)
    return ap.parse_args()


def simulate_file(f, a, totals):
    """Simulates one dumped search for each bucket width, adds to totals and prints its line: (whether the found cost is
    reproduced, the sequential time)."""
    inst = load(f)
    d, dpops = dijkstra(inst)
    ok = abs(d - inst['C']) <= 1e-9 * max(1.0, inst['C'])
    cs = sorted(inst['costs'])
    med = cs[len(cs) // 2]
    seq = inst['pops'] * a.pop_ns * 1e-9
    line = f'{f.rsplit("/", 1)[-1]}: box {inst["w"]}x{inst["h"]}, A* pops {inst["pops"]}, Dijkstra pops {dpops}, cost {"ok" if ok else "MISMATCH"}'
    for name, delta in [('med', med), ('4med', 4 * med), ('C/100', inst['C'] / 100), ('C/20', inst['C'] / 20)]:
        if not delta > 0:
            continue
        phases, work, _, _ = delta_stepping(inst, delta)
        par = sum(math.ceil(p / a.threads) * a.edge_ns * 1e-9 + a.sync_us * 1e-6 for p in phases)
        t = totals.setdefault(name, [0.0, 0, 0])
        t[0] += par
        t[1] += len(phases)
        t[2] += work
        line += f'; {name}: {len(phases)} phases, {work} edges, x{seq / par:.2f}'
    print('  ' + line)
    return ok, seq


def main():
    """The command line: simulates every dumped search and prints the speedups."""
    a = parse_args()
    files = sorted(glob.glob(a.pattern), key=lambda f: int(f.rsplit('.', 2)[-2]))
    if a.limit:
        files = files[:: max(1, len(files) // a.limit)][: a.limit]
    print(f'{len(files)} instances; threads {a.threads}, sync {a.sync_us} us, edge {a.edge_ns} ns, pop {a.pop_ns} ns')
    totals, good, seq_total = {}, 0, 0.0
    for f in files:
        ok, seq = simulate_file(f, a, totals)
        good += ok
        seq_total += seq
    print(f'\ncost check: {good} of {len(files)} reproduce the found cost')
    for name, (par, nph, work) in totals.items():
        print(f'Delta {name}: phases {nph}, edges {work}, modelled speedup over the sequential A* x{seq_total / par:.2f}')


if __name__ == '__main__':
    main()
