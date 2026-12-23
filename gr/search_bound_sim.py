#!/usr/bin/env python3
"""search_bound_sim.py -- what any search heuristic could save on real region-stage searches (HISTORY_COST_SWEEP.md
Part 196). Standard library only.

  python3 gr/search_bound_sim.py 'PREFIX.*.bin' [--out table.tsv]

Each file is one search dumped by pd39route (PD39ROUTE_SEARCH_DUMP, Part 153): the box, its 2D edge costs as the
search saw them, sources, sinks, the found cost C, the router's expansions and its heuristic scale.

Part 138 measured that late searches expand nearly their whole box; Part 150 built one wall-aware bound (cheapest
edge per column / row) that pruned 0.4-2.2% and argued that the flood is a near-tie no admissible heuristic removes.
This measures that claim instead of arguing it. For each instance, exact distances g* (from the sources) and h*
(to the nearest sink) inside the box; then, with f*(v) = g*(v) + h*(v):

  * A* with a consistent heuristic h expands every node with g* + h < C and none with g* + h > C (nodes at exactly
    C depend on tie-breaking). So for each h the expansions lie between lo = count{g* + h < C} and hi = count{g* + h <= C}:
      none      h = 0 (Dijkstra)
      manh      the router's: hScale x Manhattan distance to the nearest sink
      colrow    Part 150's: per column (row) between the node and a sink, the box's cheapest horizontal (vertical)
                edge in that column (row), summed; nearest sink by this bound
      ring      Part 150's unbuilt suggestion: Chebyshev rings around the sinks' bounding box; a route to any sink
                crosses from ring r to ring r - 1 for every r down to 1, on disjoint edges, so the sum of each
                ring boundary's cheapest edge is a lower bound (consistent: a step changes it by at most that
                boundary's minimum)
      perfect   h = h*: f* >= C everywhere, so lo is 0 and hi counts the nodes on a cheapest route -- the floor of
                every exact search.
      perim-b   a bounded backward search as the bound (perimeter search): settle the b nodes nearest the sinks
                (S = {h* < T}, T the (b+1)-th smallest h*); h = h* inside S, and outside it T + hScale x the
                Manhattan distance to S's bounding box grown by one tile (the route's last node outside S has
                h* >= T and lies in that box, and every edge costs at least hScale); the larger of that and manh.
                Its work is b backward expansions plus the forward range.
  * where the cost is: the share of box nodes with g* < t x C (cheap to reach from the sources) and with
    h* < t x C (cheap to finish from), for t from 0.5 to 1 - 1e-6. A cost concentrated at the sink end shows as
    nearly every node cheap to reach and almost none cheap to finish from.
  * the near-optimal profile: the share of box nodes with f* <= C x (1 + eps): nodes on routes at most eps dearer
    than the best.
  * check: C from g* must equal the dumped found cost, and the router's own expansions must lie in manh's range
    (the dump counts pops, which include stale queue entries, so a small excess over hi is expected).
"""
import argparse
import glob
import heapq
import struct

from search_dump import read_dump

INF = float('inf')
EPS = 1e-9, 1e-6, 1e-4, 1e-3, 1e-2, 1e-1
TH = 0.5, 0.9, 0.99, 0.999, 1 - 1e-6
BUD = 256, 1024, 4096


def load(path):
    """Reads a search dump: the box, edge costs, sources, sinks, found cost, expansions and heuristic scale."""
    x0, y0, w, h, src, snk, hc, vc, C, pops, hs = read_dump(path)
    def inb(p):
        """Whether a point lies in the box."""
        return x0 <= p[0] < x0 + w and y0 <= p[1] < y0 + h
    S = sorted({(x - x0) + (y - y0) * w for x, y in src if inb((x, y))})
    T = sorted({(x - x0) + (y - y0) * w for x, y in snk if inb((x, y))})
    return w, h, hc, vc, S, T, C, pops, hs


def stage_of(path):
    """Part 197: the instance's stage tag (1 region stage, 2 slow tier, 0 elsewhere), or -1 for a dump without one."""
    b = open(path, 'rb').read()
    x0, y0, w, h, ns, nk = struct.unpack_from('6i', b, 0)
    o = 24 + 8 * ns + 8 * nk + 8 * ((w - 1) * h + w * (h - 1))
    return int(struct.unpack_from('d', b, o + 24)[0]) if len(b) >= o + 32 else -1


def neighbours(w, h, hc, vc, u):
    """The nodes next to u in the box, each with the cost of the edge to it; blocked edges (cost below 0) left out."""
    x, y = u % w, u // w
    near = []
    if x + 1 < w:
        near.append((u + 1, hc[y * (w - 1) + x]))
    if x > 0:
        near.append((u - 1, hc[y * (w - 1) + x - 1]))
    if y + 1 < h:
        near.append((u + w, vc[y * w + x]))
    if y > 0:
        near.append((u - w, vc[(y - 1) * w + x]))
    return [(v, c) for v, c in near if c >= 0]


def dijkstra(w, h, hc, vc, starts):
    """The distance of every node of the box from the nearest start."""
    dist = [INF] * (w * h)
    pq = []
    for s in starts:
        dist[s] = 0.0
        pq.append((0.0, s))
    heapq.heapify(pq)
    while pq:
        d, u = heapq.heappop(pq)
        if d > dist[u]:
            continue
        for v, c in neighbours(w, h, hc, vc, u):
            if d + c < dist[v]:
                dist[v] = d + c
                heapq.heappush(pq, (d + c, v))
    return dist


def running_sums(costs):
    """0, then the sum of the first 1, 2, ... costs."""
    sums = [0.0]
    for c in costs:
        sums.append(sums[-1] + c)
    return sums


def outside(v, lo, hi):
    """How far v lies outside the range lo to hi; 0 inside it."""
    return lo - v if v < lo else v - hi if v > hi else 0


def tiles_box(w, nodes):
    """The bounding box of some nodes: lowest and highest x, lowest and highest y."""
    xs = [v % w for v in nodes]
    ys = [v // w for v in nodes]
    return min(xs), max(xs), min(ys), max(ys)


def manh_colrow(w, h, hc, vc, T, hs):
    """The bounds manh and colrow, as lists over nodes."""
    w1 = w - 1
    # colrow: column c's cheapest horizontal edge x=c..c+1 over the box's rows; row r's cheapest vertical edge
    P = running_sums(min((hc[y * w1 + x] for y in range(h) if hc[y * w1 + x] >= 0), default=0.0) for x in range(w1))
    Q = running_sums(min((vc[y * w + x] for x in range(w) if vc[y * w + x] >= 0), default=0.0) for y in range(h - 1))
    # per x: min over sinks of |P[x] - P[sx]| is not separable with y, so take the min over sinks of the sum
    sinks = sorted({(t % w, t // w) for t in T})
    many = len(sinks) > 64  # many sink tiles (a whole component): the bounding box form, as the router's boxHeuristic
    bx0, bx1, by0, by1 = tiles_box(w, T)
    manh, colrow = [], []
    for y in range(h):
        for x in range(w):
            near = [(min(max(x, bx0), bx1), min(max(y, by0), by1))] if many else sinks
            manh.append(hs * min(abs(x - sx) + abs(y - sy) for sx, sy in near))
            colrow.append(min(abs(P[x] - P[sx]) + abs(Q[y] - Q[sy]) for sx, sy in near))
    return manh, colrow


def ring_bound(w, h, hc, vc, T):
    """The bound ring, as a list over nodes: the cheapest edge between each pair of Chebyshev rings around the sinks'
    bounding box, summed."""
    bx0, bx1, by0, by1 = tiles_box(w, T)
    R = [max(outside(i // w, by0, by1), outside(i % w, bx0, bx1)) for i in range(w * h)]
    m = [INF] * (max(R) + 1)  # m[r]: cheapest edge between ring r and ring r - 1
    across = [(y * w + x, y * w + x + 1, hc[y * (w - 1) + x]) for y in range(h) for x in range(w - 1)]
    down = [(y * w + x, (y + 1) * w + x, vc[y * w + x]) for y in range(h - 1) for x in range(w)]
    for u, v, c in across + down:
        if c >= 0 and R[u] != R[v]:
            r = max(R[u], R[v])
            m[r] = min(m[r], c)
    pref = running_sums(c if c < INF else 0.0 for c in m[1:])
    return [pref[r] for r in R]


def heuristics(w, h, hc, vc, T, hs):
    """manh, colrow, ring as lists over nodes."""
    return (*manh_colrow(w, h, hc, vc, T, hs), ring_bound(w, h, hc, vc, T))


def perimeter(w, h, hs, hstar, manh, T_):
    """The perimeter bound: h* where it is below the threshold T_; outside that set the larger of manh and T_ plus the
    distance to the set's box grown by one tile."""
    bx0, bx1, by0, by1 = tiles_box(w, [v for v in range(w * h) if hstar[v] < T_])
    bx0, bx1, by0, by1 = max(0, bx0 - 1), min(w - 1, bx1 + 1), max(0, by0 - 1), min(h - 1, by1 + 1)
    hp = []
    for v in range(w * h):
        away = outside(v % w, bx0, bx1) + outside(v // w, by0, by1)
        hp.append(hstar[v] if hstar[v] < T_ else max(manh[v], T_ + hs * away))
    return hp


def expansions(g, hh, hstar, Cs, tol):
    """What A* with the bound hh expands: (must expand, may expand, nodes where the bound is inadmissible)."""
    lo = hi = bad = 0
    for v, gv in enumerate(g):
        if gv == INF:
            continue
        f = gv + hh[v]
        lo += f < Cs - tol
        hi += f <= Cs + tol
        bad += hh[v] > hstar[v] + tol  # admissibility check
    return lo, hi, bad


def analyse(path):
    """Measures one dumped search: what each heuristic would expand; None without a source or sink."""
    w, h, hc, vc, S, T, C, pops, hs = load(path)
    if not S or not T:
        return None
    g = dijkstra(w, h, hc, vc, S)
    hstar = dijkstra(w, h, hc, vc, T)
    Cs = min(g[t] for t in T)
    manh, colrow, ring = heuristics(w, h, hc, vc, T, hs)
    out = {'file': path.rsplit('/', 1)[-1], 'w': w, 'h': h, 'reach': sum(1 for d in g if d < INF), 'C': Cs,
           'ok': abs(Cs - C) <= 1e-9 * max(1.0, abs(C)), 'pops': pops, 'hs': hs,
           'manh_share': hs * min(abs(s % w - t % w) + abs(s // w - t // w) for s in S for t in T[:64]) / Cs if Cs > 0 else 0.0}
    edges = [c for c in hc if c >= 0] + [c for c in vc if c >= 0]
    out['below_hs'] = sum(1 for c in edges if c < hs * (1 - 1e-12))
    out['hmin'] = min(edges)
    cands = [('none', [0.0] * (w * h)), ('manh', manh), ('colrow', colrow), ('ring', ring), ('perfect', hstar)]
    order = sorted(d for d in hstar if d < INF)
    for b in [b for b in BUD if b < len(order)]:
        cands.append((f'perim{b}', perimeter(w, h, hs, hstar, manh, order[b])))
        out[f'perim{b}_T'] = order[b] / Cs if Cs > 0 else 0.0
    for name, hh in cands:
        lo, hi, out[name + '_bad'] = expansions(g, hh, hstar, Cs, 1e-12 * max(1.0, Cs))
        out[name] = lo, hi
    out['prof'] = [sum(1 for v in range(w * h) if g[v] < INF and g[v] + hstar[v] <= Cs * (1 + e)) for e in EPS]
    out['gprof'] = [sum(1 for v in range(w * h) if g[v] < t * Cs) for t in TH]
    out['hprof'] = [sum(1 for v in range(w * h) if g[v] < INF and hstar[v] < t * Cs) for t in TH]
    return out


def med(xs):
    """The median of xs, 0 if empty."""
    xs = sorted(xs)
    return xs[len(xs) // 2] if xs else 0.0


NAMES = ['none', 'manh', 'colrow', 'ring', 'perfect'] + [f'perim{b}' for b in BUD]


def write_table(path, rows):
    """Writes one line per instance."""
    with open(path, 'w') as f:
        f.write('file\tw\th\treach\tC\tok\trouter_pops\thscale\tmin_edge\t' +
                '\t'.join(f'{k}_{s_}' for k in NAMES for s_ in ('lo', 'hi')) + '\t' +
                '\t'.join(f'nearopt_{e:g}' for e in EPS) + '\t' + '\t'.join(f'g_below_{t:g}' for t in TH) + '\t' +
                '\t'.join(f'h_below_{t:g}' for t in TH) + '\n')
        for r in rows:
            f.write(f"{r['file']}\t{r['w']}\t{r['h']}\t{r['reach']}\t{r['C']:.9g}\t{int(r['ok'])}\t{r['pops']:.0f}\t{r['hs']:.6g}\t{r['hmin']:.6g}\t" +
                    '\t'.join(f"{r[k][0]}\t{r[k][1]}" if k in r else '\t' for k in NAMES) + '\t' +
                    '\t'.join(str(x) for x in r['prof'] + r['gprof'] + r['hprof']) + '\n')


def print_bounds(rows):
    """Prints what each bound would expand over the instances it applies to, and the perimeter bounds' thresholds."""
    print('inadmissible values (must be 0): ' + ', '.join(f"{k} {sum(r.get(k + '_bad', 0) for r in rows)}" for k in NAMES if k not in ('none', 'perfect')))
    print('bound\tinstances\tmust expand (lo)\tat most (hi)\tbackward\twork at most, share of box\tmedian instance, hi + backward')
    for k in NAMES:
        rs = [r for r in rows if k in r]
        if not rs:
            continue
        t_ = sum(r['reach'] for r in rs)
        back = int(k[5:]) if k.startswith('perim') else 0
        lo, hi = sum(r[k][0] for r in rs), sum(r[k][1] for r in rs)
        print(f"{k}\t{len(rs)}\t{lo} ({100 * lo / t_:.1f}%)\t{hi} ({100 * hi / t_:.1f}%)\t{back * len(rs)}\t"
              f"{100 * (hi + back * len(rs)) / t_:.1f}%\t{100 * med([(r[k][1] + back) / r['reach'] for r in rs]):.1f}%")
    for b in BUD:
        ts = [r[f'perim{b}_T'] for r in rows if f'perim{b}' in r]
        if ts:
            print(f"perim{b}: threshold T over C, median {med(ts):.6f}, min {min(ts):.6f}")


def print_profiles(rows, tot):
    """Prints where the cost is, and how many nodes lie on near-optimal routes."""
    print('where the cost is: share of box nodes cheap to reach (g* < t C) / cheap to finish from (h* < t C)')
    for i_, t in enumerate(TH):
        print(f"  t {t:g}\t{100 * sum(r['gprof'][i_] for r in rows) / tot:.2f}%\t{100 * sum(r['hprof'][i_] for r in rows) / tot:.2f}%"
              f"\tmedian instance {100 * med([r['gprof'][i_] / r['reach'] for r in rows]):.2f}% / {100 * med([r['hprof'][i_] / r['reach'] for r in rows]):.2f}%")
    print('near-optimal profile: share of box nodes with f* <= C x (1 + eps)')
    for i_, e in enumerate(EPS):
        print(f"  eps {e:g}\t{100 * sum(r['prof'][i_] for r in rows) / tot:.2f}%\tmedian instance {100 * med([r['prof'][i_] / r['reach'] for r in rows]):.2f}%")
    print(f"median share of the found cost that hScale x Manhattan explains: {100 * med([r['manh_share'] for r in rows]):.4f}%")


def main():
    """The command line: analyses every dumped search and prints the table."""
    ap = argparse.ArgumentParser()
    ap.add_argument('pattern')
    ap.add_argument('--out')
    ap.add_argument('--limit', type=int, default=0)
    a = ap.parse_args()
    files = sorted(glob.glob(a.pattern), key=lambda p: (len(p), p))
    if a.limit:
        files = files[:a.limit]
    rows = [r for r in map(analyse, files) if r]
    if not rows:
        print('no instances')
        return
    if a.out:
        write_table(a.out, rows)
    tot = sum(r['reach'] for r in rows)
    print(f"{len(rows)} instances, {sum(r['ok'] for r in rows)} reproduce the found cost; box nodes {tot}, router pops "
          f"{sum(r['pops'] for r in rows):.0f} ({100 * sum(r['pops'] for r in rows) / tot:.1f}% of box nodes); "
          f"edges cheaper than hScale: {sum(r['below_hs'] for r in rows)}")
    print_bounds(rows)
    print_profiles(rows, tot)


if __name__ == '__main__':
    main()
