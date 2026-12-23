#!/usr/bin/env python3
"""tighten_gr.py -- write a capacity-tightened copy of an ISPD 2008 .gr benchmark (HISTORY_COST_SWEEP.md Part 142):
related hard cases with a known parent, for studying whether difficult designs from one family share a
"personality". Standard library only.

  python3 gr/tighten_gr.py IN.gr OUT.gr --global F          every edge's capacity x F
  python3 gr/tighten_gr.py IN.gr OUT.gr --hotspot F [--side S]
        every edge inside the S x S-tile window (S = 0.3 x the die's side by default) with the highest mean
        RUDY ratio (each net's pin bounding box spread evenly, as routability.cpp's rudy_*) gets capacity x F

New capacities are rounded down to a whole number of tracks (minimum width + minimum spacing of the layer).
Nets are copied unchanged; the capacity adjustments are rewritten (existing ones kept or tightened, new ones
added, one line per edge). Prints what it changed.
"""
import argparse
import itertools
import sys


class Gr:
    """An ISPD 2008 .gr benchmark as tighten_gr needs it: the header fields, each net's pin box, the adjustments."""


def read_gr(path):
    """Reads the benchmark; keeps the net lines verbatim (net_start..net_end of lines) and each net's tile box."""
    d = Gr()
    d.lines = open(path).read().split('\n')
    d.i = 0

    def nxt():
        """The next line that is not blank."""
        while d.i < len(d.lines) and not d.lines[d.i].strip():
            d.i += 1
        s = d.lines[d.i]
        d.i += 1
        return s
    grid = nxt().split()
    d.nx, d.ny, d.nl = int(grid[1]), int(grid[2]), int(grid[3])
    d.vcap = [int(v) for v in nxt().split()[2:]]
    d.hcap = [int(v) for v in nxt().split()[2:]]
    d.minw = [int(v) for v in nxt().split()[2:]]
    d.mins = [int(v) for v in nxt().split()[2:]]
    d.vias = nxt()
    d.org = nxt().split()
    d.numnet = nxt()
    d.net_start = d.i
    d.boxes = read_net_boxes(nxt, d, int(d.numnet.split()[2]))
    d.net_end = d.i
    d.adj = read_adjustments(nxt)
    return d


def read_net_boxes(nxt, d, n):
    """Each net's tile bounding box and its width plus the lowest layer's spacing; nxt yields the next nonblank line."""
    llx, lly, tw, th = float(d.org[0]), float(d.org[1]), float(d.org[2]), float(d.org[3])
    boxes = []
    for _ in range(n):
        h = nxt().split()
        xs, ys = [], []
        for _ in range(int(h[2])):
            p = nxt().split()
            xs.append(int((float(p[0]) - llx) // tw))
            ys.append(int((float(p[1]) - lly) // th))
        boxes.append((min(xs), min(ys), max(xs), max(ys), int(h[3]) + d.mins[0]))
    return boxes


def read_adjustments(nxt):
    """The capacity adjustments as {(x, y, layer, 'h' or 'v'): capacity}."""
    adj = {}
    for _ in range(int(nxt())):
        x1, y1, l1, x2, y2, l2, c = map(int, nxt().split())
        adj[(min(x1, x2), min(y1, y2), l1, 'h' if y1 == y2 else 'v')] = c
    return adj


def add_box(arr, box, v):
    """Adds v to every tile of a box, as the four corner changes that running sums turn into it."""
    x0, y0, x1, y1 = box
    arr[y0][x0] += v
    arr[y0][x1 + 1] -= v
    arr[y1 + 1][x0] -= v
    arr[y1 + 1][x1 + 1] += v


def sum_up(arr):
    """Replaces each entry by the sum of all entries up to its row and column."""
    for y, row in enumerate(arr):
        for x in range(len(row)):
            s = row[x]
            if x:
                s += row[x - 1]
            if y:
                s += arr[y - 1][x]
            if x and y:
                s -= arr[y - 1][x - 1]
            row[x] = s


def demand_ratio_sums(d):
    """2D running sums of each tile's RUDY ratio: entry [y][x] is the sum over the tiles below y and left of x."""
    nx, ny = d.nx, d.ny
    dh = [[0.0] * (nx + 1) for _ in range(ny + 1)]
    dv = [[0.0] * (nx + 1) for _ in range(ny + 1)]
    for x0, y0, x1, y1, amt in d.boxes:
        w, h = x1 - x0, y1 - y0
        if w > 0:
            add_box(dh, (x0, y0, x1, y1), amt / (h + 1))
        if h > 0:
            add_box(dv, (x0, y0, x1, y1), amt / (w + 1))
    sum_up(dh)
    sum_up(dv)
    ch, cv = max(1, sum(d.hcap)), max(1, sum(d.vcap))
    P = [[0.0] * (nx + 1) for _ in range(ny + 1)]
    for y in range(ny):
        for x in range(nx):
            r = max(dh[y][x] / ch, dv[y][x] / cv)
            P[y + 1][x + 1] = r + P[y][x + 1] + P[y + 1][x] - P[y][x]
    return P


def rudy_window(d, side):
    """The side x side window with the highest mean RUDY ratio (the larger of horizontal and vertical demand over default
    capacity per tile), by 2D prefix sums. Returns (best sum, x, y)."""
    P = demand_ratio_sums(d)
    best, bx, by = -1.0, 0, 0
    for y in range(d.ny - side + 1):
        for x in range(d.nx - side + 1):
            s = P[y + side][x + side] - P[y][x + side] - P[y + side][x] + P[y][x]
            if s > best:
                best, bx, by = s, x, y
    return best, bx, by


def tighten_hotspot(d, f, side_frac, tighten, cap_of):
    """Tightens every edge-layer inside the hottest window; returns what it did, in words."""
    side = max(2, int(side_frac * min(d.nx, d.ny)))
    best, bx, by = rudy_window(d, side)
    changed = 0
    for ln, y, x in itertools.product(range(d.nl), range(by, by + side), range(bx, bx + side)):
        if d.hcap[ln] > 0 and x + 1 < d.nx and x + 1 < bx + side:
            d.adj[(x, y, ln + 1, 'h')] = tighten(cap_of(x, y, ln, 'h'), ln)
            changed += 1
        if d.vcap[ln] > 0 and y + 1 < d.ny and y + 1 < by + side:
            d.adj[(x, y, ln + 1, 'v')] = tighten(cap_of(x, y, ln, 'v'), ln)
            changed += 1
    desc = (f'hotspot x{f}: window x {bx}-{bx + side - 1}, y {by}-{by + side - 1} ({side} x {side} tiles, mean RUDY '
            f'ratio {best / side / side:.3f}); {changed} edge-layers tightened; {len(d.adj)} adjustments')
    return desc


def write_gr(path, d, out_h, out_v):
    """Writes the tightened benchmark: the header, the nets as read, then the adjustments sorted by layer, direction, y, x."""
    with open(path, 'w') as o:
        o.write(f'grid\t{d.nx} {d.ny} {d.nl}\n')
        o.write('vertical capacity\t' + ' '.join(map(str, out_v)) + '\n')
        o.write('horizontal capacity\t' + ' '.join(map(str, out_h)) + '\n')
        o.write('minimum width\t' + ' '.join(map(str, d.minw)) + '\n')
        o.write('minimum spacing\t' + ' '.join(map(str, d.mins)) + '\n')
        o.write(d.vias + '\n')
        o.write(' '.join(d.org) + '\n\n')
        o.write(d.numnet + '\n')
        o.write('\n'.join(d.lines[d.net_start:d.net_end]) + '\n')
        o.write(f'{len(d.adj)}\n')
        for (x, y, ln, dr), c in sorted(d.adj.items(), key=lambda t: (t[0][2], t[0][3], t[0][1], t[0][0])):
            x2, y2 = (x + 1, y) if dr == 'h' else (x, y + 1)
            o.write(f'{x} {y} {ln}\t{x2} {y2} {ln}\t{c}\n')


def parse_args():
    """The command line: input, output, and --global F or --hotspot F with --side."""
    ap = argparse.ArgumentParser()
    ap.add_argument('inp')
    ap.add_argument('out')
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument('--global', dest='glob', type=float)
    g.add_argument('--hotspot', type=float)
    ap.add_argument('--side', type=float, default=0.3)
    return ap.parse_args()


def main():
    """Reads the benchmark, tightens it globally or inside the hottest window, writes the copy and says what changed."""
    a = parse_args()
    f = a.glob if a.glob is not None else a.hotspot
    if not 0 < f <= 1:
        sys.exit('factor must be in (0, 1]')
    d = read_gr(a.inp)
    track = [d.minw[ln] + d.mins[ln] for ln in range(d.nl)]

    def tighten(c, ln):
        """Capacity c of layer ln scaled by the factor, in whole tracks."""
        t = track[ln]
        return (int(c * f) // t) * t

    def cap_of(x, y, ln, dr):
        """The capacity of an edge before tightening."""
        key = x, y, ln + 1, dr
        if key in d.adj:
            return d.adj[key]
        return d.hcap[ln] if dr == 'h' else d.vcap[ln]

    out_v, out_h = d.vcap, d.hcap
    if a.glob is not None:
        out_v = [tighten(c, ln) for ln, c in enumerate(d.vcap)]
        out_h = [tighten(c, ln) for ln, c in enumerate(d.hcap)]
        for key, c in list(d.adj.items()):
            d.adj[key] = tighten(c, key[2] - 1)
        desc = (f'global x{f}: default capacities {d.hcap} / {d.vcap} -> {out_h} / {out_v}; {len(d.adj)} adjustments '
                'scaled')
    else:
        desc = tighten_hotspot(d, f, a.side, tighten, cap_of)
    write_gr(a.out, d, out_h, out_v)
    print(f'{a.out}: {desc}')


if __name__ == '__main__':
    main()
