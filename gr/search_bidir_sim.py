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
from search_bound_sim import INF, dijkstra, load, stage_of


def bidir(w, h, hc, vc, S, T):
    """Bidirectional Dijkstra from S and T, always growing the side with fewer settled nodes."""
    n = w * h
    w1 = w - 1
    dist = [INF] * n, [INF] * n
    done = [False] * n, [False] * n
    pq = [], []
    for side, starts in ((0, S), (1, T)):
        for s in starts:
            dist[side][s] = 0.0
            pq[side].append((0.0, s))
        heapq.heapify(pq[side])
    mu = INF
    for s in S:
        if dist[1][s] == 0.0:
            mu = 0.0
    settled = [0, 0]
    while pq[0] and pq[1]:
        if pq[0][0][0] + pq[1][0][0] >= mu:
            break
        side = 0 if settled[0] <= settled[1] else 1
        d, u = heapq.heappop(pq[side])
        if done[side][u] or d > dist[side][u]:
            continue
        done[side][u] = True
        settled[side] += 1
        D, orig = dist[side], dist[1 - side]
        x, y = u % w, u // w
        for v, c in ((u + 1, hc[y * w1 + x] if x + 1 < w else -1.0), (u - 1, hc[y * w1 + x - 1] if x > 0 else -1.0),
                     (u + w, vc[y * w + x] if y + 1 < h else -1.0), (u - w, vc[(y - 1) * w + x] if y > 0 else -1.0)):
            if c < 0:
                continue
            nd = d + c
            if nd < D[v]:
                D[v] = nd
                heapq.heappush(pq[side], (nd, v))
            if orig[v] < INF and nd + orig[v] < mu:
                mu = nd + orig[v]
    return mu, settled


def bidir_astar(w, h, hc, vc, S, T, hs):
    """Part 199: bidirectional A* with consistent average potentials. h_t(v) = hs x Manhattan distance to the sinks'
    bounding box, h_s(v) likewise to the sources'; p = (h_t - h_s) / 2 changes by at most hs per step and every edge
    costs at least hs, so the reduced costs c - p(u) + p(v) are >= 0. A super source at p_S = min over sources of p
    and a super sink at p_T = max over sinks keep the zero-cost entry edges non-negative. Keys: forward
    d + p(v) - p_S, backward d - p(v) + p_T; stop when the tops sum to mu + p_T - p_S."""
    n = w * h
    w1 = w - 1

    def box(nodes):
        """The nodes' bounding box: lowest and highest x, lowest and highest y."""
        xs = [v % w for v in nodes]
        ys = [v // w for v in nodes]
        return min(xs), max(xs), min(ys), max(ys)

    tb, sb = box(T), box(S)

    def dist(x, y, b):
        """The Manhattan distance from (x, y) to box b."""
        dx = b[0] - x if x < b[0] else x - b[1] if x > b[1] else 0
        dy = b[2] - y if y < b[2] else y - b[3] if y > b[3] else 0
        return dx + dy

    def pot(v):
        """The potential of node v: half the difference of its distances to the two boxes, scaled."""
        x, y = v % w, v // w
        return 0.5 * hs * (dist(x, y, tb) - dist(x, y, sb))

    pS = min(pot(v) for v in S)
    pT = max(pot(v) for v in T)
    dist_ = [INF] * n, [INF] * n
    done = [False] * n, [False] * n
    pq = [], []
    for v in S:
        dist_[0][v] = 0.0
        pq[0].append((pot(v) - pS, v))
    for v in T:
        dist_[1][v] = 0.0
        pq[1].append((pT - pot(v), v))
    heapq.heapify(pq[0])
    heapq.heapify(pq[1])
    mu = 0.0 if any(dist_[1][v] == 0.0 for v in S) else INF
    settled = [0, 0]
    off = pT - pS
    while pq[0] and pq[1]:
        if pq[0][0][0] + pq[1][0][0] >= mu + off:
            break
        side = 0 if settled[0] <= settled[1] else 1
        k, u = heapq.heappop(pq[side])
        if done[side][u]:
            continue
        done[side][u] = True
        settled[side] += 1
        D, orig = dist_[side], dist_[1 - side]
        d = D[u]
        x, y = u % w, u // w
        for v, c in ((u + 1, hc[y * w1 + x] if x + 1 < w else -1.0), (u - 1, hc[y * w1 + x - 1] if x > 0 else -1.0),
                     (u + w, vc[y * w + x] if y + 1 < h else -1.0), (u - w, vc[(y - 1) * w + x] if y > 0 else -1.0)):
            if c < 0:
                continue
            nd = d + c
            if nd < D[v]:
                D[v] = nd
                heapq.heappush(pq[side], (nd + pot(v) - pS if side == 0 else nd - pot(v) + pT, v))
            if orig[v] < INF and nd + orig[v] < mu:
                mu = nd + orig[v]
    return mu, settled


def med(xs):
    """The median of xs, 0 if empty."""
    xs = sorted(xs)
    return xs[len(xs) // 2] if xs else 0.0


def main():
    """The command line: simulates every dumped search and prints the table."""
    ap = argparse.ArgumentParser()
    ap.add_argument('pattern')
    ap.add_argument('--out')
    ap.add_argument('--astar', action='store_true', help='also bidirectional A* and the hybrid policies (Part 199)')
    a = ap.parse_args()
    files = sorted(glob.glob(a.pattern), key=lambda p: (len(p), p))
    rows = []
    for p in files:
        w, h, hc, vc, S, T, C, pops, hs = load(p)
        if not S or not T:
            continue
        mu, st = bidir(w, h, hc, vc, S, T)
        mua, sta = bidir_astar(w, h, hc, vc, S, T, hs) if a.astar else (mu, st)
        g = dijkstra(w, h, hc, vc, S)
        hb = dijkstra(w, h, hc, vc, T)
        Cs = min(g[t] for t in T)
        tol = 1e-12 * max(1.0, Cs)
        rows.append({'file': os.path.basename(p), 'box': sum(1 for d in g if d < INF), 'pops': pops,
                     'ok': abs(mu - C) <= 1e-9 * max(1.0, abs(C)), 'f': st[0], 'b': st[1],
                     'fwd': sum(1 for d in g if d < Cs - tol), 'bwd': sum(1 for v in range(w * h) if g[v] < INF and hb[v] < Cs - tol),
                     'ns': len(S), 'nt': len(T), 'stage': stage_of(p), 'af': sta[0], 'ab': sta[1],
                     'aok': abs(mua - C) <= 1e-9 * max(1.0, abs(C))})
    n = len(rows)
    if a.out:
        with open(a.out, 'w') as f:
            f.write('file\tbox\trouter_pops\tok\tbidir_fwd\tbidir_bwd\tone_ended_fwd\tone_ended_bwd\tsources\tsinks\tstage\tastar_fwd\tastar_bwd\n')
            f.writelines(f"{r['file']}\t{r['box']}\t{r['pops']:.0f}\t{int(r['ok'])}\t{r['f']}\t{r['b']}\t{r['fwd']}\t{r['bwd']}\t{r['ns']}\t{r['nt']}\t{r['stage']}\t{r['af']}\t{r['ab']}\n" for r in rows)
    P = sum(r['pops'] for r in rows)
    B = sum(r['f'] + r['b'] for r in rows)
    print(f"{n} instances, {sum(r['ok'] for r in rows)} reproduce the found cost (bidirectional)")
    print(f"router expansions {P:.0f}; one-ended forward {sum(r['fwd'] for r in rows)}; one-ended backward {sum(r['bwd'] for r in rows)} "
          f"({100 * sum(r['bwd'] for r in rows) / P:.1f}% of the router's); the smaller of the two per instance "
          f"{sum(min(r['fwd'], r['bwd']) for r in rows)} ({100 * sum(min(r['fwd'], r['bwd']) for r in rows) / P:.1f}%)")
    print(f"bidirectional settled {B} ({100 * B / P:.2f}% of the router's): {P / B:.1f}x fewer; forward side {sum(r['f'] for r in rows)}, backward {sum(r['b'] for r in rows)}")
    ratios = sorted(r['pops'] / max(1, r['f'] + r['b']) for r in rows)
    print(f"per instance, router / bidirectional: min {ratios[0]:.1f}x, 10th percentile {ratios[n // 10]:.1f}x, median {med(ratios):.1f}x, "
          f"90th {ratios[(9 * n) // 10]:.1f}x, max {ratios[-1]:.0f}x; instances under 2x: {sum(1 for x in ratios if x < 2)}")
    names = {1: 'region stage', 2: 'slow tier', 0: 'elsewhere (refinement, reclaim, rebuild)', -1: 'untagged'}
    if any(r['stage'] >= 0 for r in rows):
        print('by stage (a uniform sample of searches estimates each stage\'s share of all expansions):')
        for st in (2, 1, 0, -1):
            rs = [r for r in rows if r['stage'] == st]
            if not rs:
                continue
            p_, b_ = sum(r['pops'] for r in rs), sum(r['f'] + r['b'] for r in rs)
            rr = sorted(r['pops'] / max(1, r['f'] + r['b']) for r in rs)
            worse = sum(1 for x in rr if x < 1)
            print(f"  {names[st]}: {len(rs)} searches, router expansions {p_:.0f} ({100 * p_ / P:.1f}% of the sample's), "
                  f"bidirectional {b_} -> {p_ / max(1, b_):.1f}x fewer; median search {med(rr):.1f}x; "
                  f"{worse} searches ({100 * worse / len(rs):.0f}%) need more, costing {sum(r['f'] + r['b'] - r['pops'] for r in rs if r['f'] + r['b'] > r['pops']):.0f} extra")
    if a.astar:  # Part 199: what a per-search choice could add
        print(f"bidirectional A* (average potentials): {sum(r['aok'] for r in rows)} of {n} reproduce the found cost")
        sts = [st for st in (2, 1, 0, -1) if any(r['stage'] == st for r in rows)] + ['all']
        hdr = ['policy'] + [names.get(st, 'all') if st != 'all' else 'all' for st in sts]
        print('\t'.join(hdr))

        def line(label, f):
            cells = []
            for st in sts:
                rs = rows if st == 'all' else [r for r in rows if r['stage'] == st]
                cells.append(f"{sum(f(r) for r in rs):.0f}")
            print(label + '\t' + '\t'.join(cells))

        line('one-ended A* (the router)', lambda r: r['pops'])
        line('bidirectional Dijkstra (PD39ROUTE_SEARCH_BIDIR)', lambda r: r['f'] + r['b'])
        line('bidirectional A*', lambda r: r['af'] + r['ab'])
        line('the better of one-ended and bidirectional, per search (oracle)', lambda r: min(r['pops'], r['f'] + r['b']))
        for N in (250, 500, 1000, 2000, 4000, 8000):
            line(f'one-ended up to {N} expansions, then restart two-ended', lambda r, N=N: r['pops'] if r['pops'] <= N else N + r['f'] + r['b'])
    top = sorted(rows, key=lambda r: -(r['f'] + r['b']))[:5]
    print('largest bidirectional instances: ' + '; '.join(f"{r['file']} {r['f'] + r['b']} of box {r['box']} ({r['ns']} sources, {r['nt']} sinks)" for r in top))
    print(f"share of bidirectional work in the 10 largest instances: {100 * sum(r['f'] + r['b'] for r in sorted(rows, key=lambda r: -(r['f'] + r['b']))[:10]) / B:.1f}%")


if __name__ == '__main__':
    main()
