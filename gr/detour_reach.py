#!/usr/bin/env python3
"""detour_reach.py -- could a one-detour pattern tier have produced the routes the maze search produced?

  python3 gr/detour_reach.py DESIGN.gr ROUTE[.gz] NET_TIMES [--top N]
  python3 gr/detour_reach.py --selftest

HISTORY_COST_SWEEP.md Part 235 (idea 11 of recaps/unexplored-2026-11-26.md: EDGE / CUGR 2.0's detours over a routing
DAG as a tier between the pattern stage and the maze search). The first test is a count on finished runs: of the nets
the maze search touched (maze seconds > 0 in pd39route's PD39ROUTE_NET_TIMES file, Part 131), how many end with a route
a one-detour tier could express, and how much of the maze time they carry.

Each such net's final route is projected to 2D (vias dropped, unit tile edges, duplicates merged) and cut into paths at
its key tiles: pin tiles on the wire and tiles of degree other than 2. Each path is classed by its unit steps:
  pattern     -- monotone in x and in y with at most 2 bends: what pd39route's pattern stage enumerates (straight,
                 both L's, every Z; gr/gpu/pattern_kernel.h);
  one-detour  -- not pattern, but splits at one tile into two pattern routes (a detour point anywhere, inside or
                 outside the ends' bounding box);
  monotone    -- neither, but monotone in x and in y (any number of bends): a staircase a monotone dynamic program
                 over the ends' bounding box could produce;
  other       -- none of these.
A net takes the worst class of its paths; a net whose 2D wire has a cycle is "cyclic". The count is an upper bound on
what a one-detour tier could take over: it reuses the final route's own tree (Steiner points included) and ignores
whether such a tier, under its prices, would choose that route. Standard library only.
"""
import gzip
import os
import re
import struct
import sys
from collections import defaultdict

PATTERN, DETOUR, MONO, OTHER, CYCLIC = 0, 1, 2, 3, 4
NAMES = ['pattern', 'one-detour', 'monotone', 'other', 'cyclic']


def read_design(path):
    """(grid dict, [(name, set of pin tiles, pin count)] in input order)."""
    f = open(path)

    def line():
        """The next line that is not blank; an empty string at the end of the file."""
        while True:
            s = f.readline()
            if not s or s.strip():
                return s

    nx, ny, nl = (int(v) for v in line().split()[1:4])
    for _ in range(5):
        line()  # capacities, width, spacing, via spacing
    llx, lly, tw, th = (int(float(v)) for v in line().split())
    nnets = int(line().split()[-1])
    nets = []
    for _ in range(nnets):
        a = line().split()
        tiles = set()
        for _ in range(int(a[2])):
            p = line().split()
            tiles.add(((int(float(p[0])) - llx) // tw, (int(float(p[1])) - lly) // th))
        nets.append((a[0], tiles, int(a[2])))
    return {'nx': nx, 'ny': ny, 'llx': llx, 'lly': lly, 'tw': tw, 'th': th}, nets


def read_net_times(path):
    """Per net (input order): (pattern, maze, layer, 3d) seconds."""
    with open(path, 'rb') as f:
        if f.readline() != b'GRNT1\n':
            raise SystemExit(path + ': not a GRNT1 file')
        (n,) = struct.unpack('<Q', f.read(8))
        raw = f.read(16 * n)
    if len(raw) != 16 * n:
        raise SystemExit(path + ': short file')
    return [struct.unpack_from('<4f', raw, 16 * i) for i in range(n)]


def route_blocks(path, want):
    """Yield (name, [(x1, y1, l1, x2, y2, l2)]) for the nets named in `want`."""
    f = gzip.open(path, 'rt') if path.endswith('.gz') else open(path)
    name, segs, keep = None, [], False
    for s in f:
        c = s[0]
        if c == '(':
            if keep:
                a = re.split(r'[(),\-]+', s.strip())
                segs.append(tuple(int(float(v)) for v in a[1:7]))
        elif c == '!':
            if keep:
                yield name, segs
            name, segs, keep = None, [], False
        elif s.strip():
            name = s.split()[0]
            keep = name in want
            segs = []


def edges_2d(g, segs):
    """Unit 2D tile edges of the wire segments, each as ((x, y), (x', y')) with the smaller tile first."""
    out = set()
    for x1, y1, l1, x2, y2, l2 in segs:
        if l1 != l2:
            continue
        c1, c2 = (x1 - g['llx']) // g['tw'], (x2 - g['llx']) // g['tw']
        r1, r2 = (y1 - g['lly']) // g['th'], (y2 - g['lly']) // g['th']
        if r1 == r2:
            for x in range(min(c1, c2), max(c1, c2)):
                out.add(((x, r1), (x + 1, r1)))
        else:
            for y in range(min(r1, r2), max(r1, r2)):
                out.add(((c1, y), (c1, y + 1)))
    return out


def steps_of(path):
    """Unit steps of a tile path as direction codes 0 E, 1 W, 2 N, 3 S."""
    out = []
    for (x0, y0), (x1, y1) in zip(path, path[1:]):
        out.append(0 if x1 > x0 else 1 if x1 < x0 else 2 if y1 > y0 else 3)
    return out


def _ok_prefixes(st):
    """ok[k]: the first k steps form a pattern route (monotone, at most 2 bends); ok[0] is True."""
    ok = [True]
    seen, bends = 0, 0
    for i, d in enumerate(st):
        seen |= 1 << d
        if i and d != st[i - 1]:
            bends += 1
        ok.append(not (seen & 3 == 3 or seen & 12 == 12) and bends <= 2)
    return ok


def classify_path(path):
    """The simplest class of route the path belongs to, tried from a pattern route upwards."""
    st = steps_of(path)
    pre = _ok_prefixes(st)
    if pre[-1]:
        return PATTERN
    suf = _ok_prefixes([d ^ 1 for d in reversed(st)])  # reversed path: every step flips direction
    n = len(st)
    for k in range(1, n):
        if pre[k] and suf[n - k]:
            return DETOUR
    seen = 0
    for d in st:
        seen |= 1 << d
    return OTHER if seen & 3 == 3 or seen & 12 == 12 else MONO


def _component_count(adj):
    """How many connected pieces the graph has."""
    seen, comps = set(), 0
    for v in adj:
        if v in seen:
            continue
        comps += 1
        seen.add(v)
        stack = [v]
        while stack:
            new = [w for w in adj[stack.pop()] if w not in seen]
            seen.update(new)
            stack += new
    return comps


def _path_from(adj, key, s, w, used):
    """The path that leaves key tile s towards w, up to the next key tile; its edges are added to used."""
    path, prev, cur = [s], s, w
    used.add((s, w) if s < w else (w, s))
    while True:
        path.append(cur)
        if cur in key:
            return path
        nxt = adj[cur][0] if adj[cur][0] != prev else adj[cur][1]
        used.add((cur, nxt) if cur < nxt else (nxt, cur))
        prev, cur = cur, nxt


def classify_net(edges, pins):
    """(net class, [path classes], wire length, Manhattan length of its paths)."""
    adj = defaultdict(list)
    for a, b in edges:
        adj[a].append(b)
        adj[b].append(a)
    if not adj:
        return None
    # a connected tree has |V| - 1 edges; more means a cycle
    if len(edges) > len(adj) - _component_count(adj):
        return CYCLIC, [], len(edges), 0
    key = {v for v in adj if len(adj[v]) != 2 or v in pins}
    used, classes, manh = set(), [], 0
    for s in key:
        for w in adj[s]:
            if ((s, w) if s < w else (w, s)) in used:
                continue
            path = _path_from(adj, key, s, w, used)
            classes.append(classify_path(path))
            manh += abs(path[0][0] - path[-1][0]) + abs(path[0][1] - path[-1][1])
    return max(classes), classes, len(edges), manh


def _nets_with_times(design, times):
    """The design's grid and nets, and the net times that go with them."""
    g, nets = read_design(design)
    nt = read_net_times(times)
    if len(nt) != len(nets):  # PD39ROUTE_SKIP_GIANT (Part 212) drops nets above 1000 pins from the router's order
        kept = [n for n in nets if n[2] <= 1000]
        if len(kept) == len(nt):
            print('(%d nets above 1000 pins are not in the net times: PD39ROUTE_SKIP_GIANT)' % (len(nets) - len(kept)))
            nets = kept
    if len(nt) != len(nets):
        raise SystemExit('net times hold %d nets, the design %d' % (len(nt), len(nets)))
    return g, nets, nt


def _print_classes(rows, path_n, nt):
    """Prints each class's nets, maze time and detour, and the counts of path classes; returns the maze time of all."""
    mt = 0.0
    for c in range(5):
        mt += sum(r[0] for r in rows if r[2] == NAMES[c])
    mt = mt or 1.0
    for name in NAMES[:5]:
        mine = [r for r in rows if r[2] == name]
        t, wire, manh = sum(r[0] for r in mine), sum(r[3] for r in mine), sum(r[4] for r in mine)
        print('  %-10s %8d nets (%5.1f%%)  maze %10.1f s (%5.1f%% of maze time)  wire over path Manhattan +%.1f%%' %
              (name, len(mine), 100.0 * len(mine) / max(len(rows), 1), t, 100.0 * t / mt,
               (wire / manh - 1) * 100 if manh else 0.0))
    print('  paths: pattern %d, one-detour %d, monotone %d, other %d; all net time maze share %.4f' %
          (*path_n, sum(t[1] for t in nt) / max(sum(sum(t) for t in nt), 1e-12)))
    return mt


def _print_top(rows, top, mt):
    """Prints the `top` nets that took the most maze time."""
    rows.sort(reverse=True)
    acc = 0.0
    for t, name, c, wire, manh in rows[:top]:
        acc += t
        print('  top %-14s %9.2f s (cum %5.1f%%) %-10s wire %d, path Manhattan %d' %
              (name, t, 100.0 * acc / mt, c, wire, manh))


def main(argv):
    """The command line: classifies the detours of a routed design and prints the table."""
    if len(argv) < 4:
        raise SystemExit(__doc__)
    top = int(argv[argv.index('--top') + 1]) if '--top' in argv else 0
    g, nets, nt = _nets_with_times(argv[1], argv[3])
    maze = {nets[i][0]: (nt[i][1], i) for i in range(len(nets)) if nt[i][1] > 0}
    path_n, rows = [0] * 4, []
    for name, segs in route_blocks(argv[2], maze):
        t, i = maze[name]
        r = classify_net(edges_2d(g, segs), nets[i][1])
        if r is None:
            continue
        c, pcs, wire, manh = r
        for p in pcs:
            path_n[p] += 1
        rows.append((t, name, NAMES[c], wire, manh))
    print('design %s: %d nets, %d maze-searched (maze %.1f s of %.1f s net time), %d with 2D wire in the route' %
          (os.path.basename(argv[1]), len(nets), len(maze), sum(v[0] for v in maze.values()),
           sum(sum(t) for t in nt), len(rows)))
    mt = _print_classes(rows, path_n, nt)
    if top:
        _print_top(rows, top, mt)


def selftest():
    """The self test: paths whose class is known."""
    def walk(start, moves):
        """The tiles visited from `start` by a string of E, W, N and S moves."""
        p, (x, y) = [start], start
        for m in moves:
            dx, dy = {'E': (1, 0), 'W': (-1, 0), 'N': (0, 1), 'S': (0, -1)}[m]
            x, y = x + dx, y + dy
            p.append((x, y))
        return p

    cases = [('EEE', PATTERN), ('EENN', PATTERN), ('ENNE', PATTERN), ('NEEN', PATTERN),
             ('ENEN', DETOUR),           # monotone staircase, 3 bends: two L's
             ('ENNW', DETOUR),           # a U: L then a straight run back
             ('NEES', DETOUR),           # a U the other way
             ('EENWWNEE', OTHER),        # a serpentine: no single split works
             ('ENWNE', OTHER),
             ('ENENENEN', MONO),         # a 7-bend staircase: monotone, but no single split into two patterns
             ('SEEN', DETOUR)]           # dips below the box: S then E E N
    bad = 0
    for moves, want in cases:
        got = classify_path(walk((5, 5), moves))
        rev = classify_path(list(reversed(walk((5, 5), moves))))
        if got != want or rev != want:
            print('FAIL %s: got %s / reversed %s, want %s' % (moves, NAMES[got], NAMES[rev], NAMES[want]))
            bad += 1
    # a tree: a T with one Z arm and one U arm; pins at the three ends
    t = walk((0, 0), 'EEEE') + walk((4, 0), 'NNWW')[1:]
    edges = {(a, b) if a < b else (b, a) for a, b in zip(t, t[1:])}
    arm = walk((2, 0), 'SSE')
    edges |= {(a, b) if a < b else (b, a) for a, b in zip(arm, arm[1:])}
    c, pcs, wire, manh = classify_net(edges, {(0, 0), (2, 2), (3, -2)})
    if sorted(pcs) != [PATTERN, PATTERN, DETOUR] or c != DETOUR or wire != 11:
        print('FAIL tree: %s %s %d' % (NAMES[c], [NAMES[p] for p in pcs], wire))
        bad += 1
    sq = {((0, 0), (1, 0)), ((1, 0), (1, 1)), ((0, 1), (1, 1)), ((0, 0), (0, 1))}
    if classify_net(sq, {(0, 0)})[0] != CYCLIC:
        print('FAIL cycle')
        bad += 1
    print('detour_reach selftest: %s' % ('ok' if not bad else '%d failures' % bad))
    return 1 if bad else 0


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == '--selftest':
        sys.exit(selftest())
    main(sys.argv)
