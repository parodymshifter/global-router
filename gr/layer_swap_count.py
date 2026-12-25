#!/usr/bin/env python3
"""layer_swap_count.py -- how much an ISPD 2025 route could gain by swapping wires between layers (card N5 of
research/p285_literature/STAGE2.md; HISTORY_COST_SWEEP.md Part 306). An offline count: no route is changed. Standard
library only.

  python3 gr/layer_swap_count.py DESIGN_DIR ROUTE GRAD.arcs ACTIVITY.mult [--out ROUTE | --coef TABLE]   |   --selftest

A swap exchanges the layers of two wires that run side by side, so every layer's wire demand stays as it was. What a
wire costs the contest score per micron on layer l is modelled as

    a x C_l + b x R_l,   a = G x R_drv + P,   b = G x C_down

G: the score's timing gradient for the net's delay (gr/grad_arcs.py from the input slacks, or gr/routed_grad.py from a routed solution's); R_drv, C_down: as in
gr/elmore_rows.py; P: the score's power weight x V^2 / 2 x the net's switching activity (gr/power_mult.py).

Ceiling: at each GCell edge the layers in use are dealt out again, the lowest C to the largest a and, separately, the
lowest R to the largest b. No assignment of those wires to those layers can cost less (rearrangement inequality), so no
swapping can gain more under this model; vias are free here.
Swaps: two greedy passes over all wires, each exchange charged for the vias it adds at the .cap's via price. The 2025
score charges vias only through the overflow of stacked vias, which is not modelled, nor is the slack a swap uses up:
--out writes the swapped route (gr/layer_swap_route.py), and only the contest's own tools say what it is worth.
--coef only writes the cost model's numbers, for gr/layer_swap.cpp: the same swaps, for designs too large for this.
"""
import collections
import os
import re
import statistics
import sys
import tempfile

import elmore_rows
import layer_swap_route
import tree_depth
from layer_swap_wires import Wires, net_pins, net_runs

HALF_V2 = 0.5 * 1.1 ** 2 * 1e-15  # joules per fF and transition at NanGate45's 1.1 V
TOP = 6                           # partners of one wire whose vias are counted, best first


def read_numbers(path):
    """{net index: the first number of its line} of a gradient or multiplier file, and its header lines."""
    out, head = {}, ''
    with open(path) as f:
        for line in f:
            if line.startswith('#'):
                head += line
                continue
            a = line.split(None, 2)
            out[int(a[0])] = float(a[1])
    return out, head


def coefficients(design_dir, grad, mult, w_power, lib=elmore_rows.LIBERTY):
    """{net index: (a, b)} of the module's cost model, in score per micron and per unit of C and R."""
    g, _ = read_numbers(grad)
    m, head = read_numbers(mult)
    a_ref = float(re.search(r'A_ref (\S+)', head).group(1))
    allnets = dict(elmore_rows.nets(tree_depth.design_file(design_dir, '.net')))
    drive, caps = elmore_rows.liberty(lib)
    comp = elmore_rows.components(tree_depth.design_file(design_dir, '.def'))
    um = elmore_rows.gcell_microns(tree_depth.design_file(design_dir, '.cap'))
    cmean = statistics.mean(elmore_rows.layer_rc()[1][1:])
    rdrv, cdown, _ = elmore_rows.net_electrics(g, allnets, drive, caps, comp, um, cmean)
    known = [v for v in rdrv.values() if v is not None]
    rmed = statistics.median(known) if known else 2.0
    out = {}
    for i in allnets:
        t = g.get(i, 0.0) * 1e-3  # per nanosecond -> per picosecond (kOhm x fF)
        r = rdrv.get(i)
        timing, power = t * (rmed if r is None else r), w_power * HALF_V2 * m.get(i, 1.0) * a_ref
        out[i] = timing + power, t * cdown.get(i, 0.0)
    return out


def load(route, design_dir, coef, rc, via_price):
    """The Wires of a route file."""
    net_file = tree_depth.design_file(design_dir, '.net')
    names = tree_depth.net_names(net_file)
    g = tree_depth.gcell_size(design_dir)
    w = Wires(coef, elmore_rows.gcell_microns(tree_depth.design_file(design_dir, '.cap')), rc, via_price)
    lines = tree_depth.net_segments(route, set(names), tuple)
    for i, pin_lines in elmore_rows.net_blocks(net_file):
        runs, vias = net_runs(lines.get(names[i], ()), g)
        w.pins[i] = net_pins(pin_lines, runs, vias)
        for r in runs:
            w.add(i, r)
    return w


def ceiling(w):
    """The most any reassignment of wires to the layers in use at each GCell edge could gain (vias free)."""
    edges = collections.defaultdict(list)
    for (v, c, s, z), ks in w.at.items():
        edges[v, c, s].extend((w.coef[w.runs[k][0]], z) for k in ks)
    gain = 0.0
    for wires in edges.values():
        if len({z for _, z in wires}) < 2:
            continue
        now = sum(a * w.C[z] + b * w.R[z] for (a, b), z in wires)
        best = sum(x * y for x, y in zip(sorted((a for (a, _), _ in wires), reverse=True), sorted(w.C[z] for _, z in wires)))
        best += sum(x * y for x, y in zip(sorted((b for (_, b), _ in wires), reverse=True), sorted(w.R[z] for _, z in wires)))
        gain += max(0.0, now - best)
    return gain * w.um


def partners(w, k):
    """Wires beside run k on a layer better for it: [(gain before vias, partner, lo, hi)], best first."""
    net, p, v, c, lo, hi = w.runs[k]
    out, seen = [], set()
    better = [q for q in range(1, len(w.C)) if q % 2 == p % 2 and q != p and w.rate(net, q) < w.rate(net, p)]
    for q in better:
        for s in range(lo, hi):
            seen |= w.at.get((v, c, s, q), set())
    for j in seen:
        other, q, _, _, jlo, jhi = w.runs[j]
        a, b = max(lo, jlo), min(hi, jhi)
        gain = (w.rate(net, p) - w.rate(net, q) + w.rate(other, q) - w.rate(other, p)) * (b - a)
        if other != net and gain > 0:
            out.append((gain, j, a, b))
    return sorted(out, reverse=True)[:TOP]


def best_swap(w, k):
    """Run k's best swap after vias, (net gain, partner, lo, hi), or None."""
    p, best = w.runs[k][1], None
    for gain, j, a, b in partners(w, k):
        if best and gain <= best[0]:
            break
        q = w.runs[j][1]
        net = gain - w.via_price * (w.vias_added(k, a, b, q) + w.vias_added(j, a, b, p))
        if net > 0 and (best is None or net > best[0]):
            best = net, j, a, b
    return best


def swap_pass(w, floor):
    """One greedy pass over the wires that cost at least `floor`, dearest first: the net gains of the swaps made."""
    order = sorted(((w.rate(r[0], r[1]) * (r[5] - r[4]), k) for k, r in w.runs.items()), reverse=True)
    gains = []
    for cost, k in order:
        if cost < floor:
            break
        found = best_swap(w, k) if k in w.runs else None
        if found:
            gain, j, a, b = found
            p, q = w.runs[k][1], w.runs[j][1]
            w.move(k, a, b, q)
            w.move(j, a, b, p)
            gains.append(gain)
    return gains


def score_weights(design_dir):
    """The .cap's (via price, power weight, overflow-cost weight)."""
    with open(tree_depth.design_file(design_dir, '.cap')) as f:
        f.readline()
        a = [float(x) for x in f.readline().split()]
    return a[1], a[-2], a[-1]


def report(w, passes):
    """Prints the modelled cost, the ceiling and the greedy swaps."""
    before = w.total()
    top = ceiling(w)
    print(f'wire {w.steps()} GCell steps, {len(w.runs)} wires; modelled score of the wire {before:.5f}')
    print(f'ceiling (vias free): {top:.5f}, {100 * top / before:.2f}% of it', flush=True)
    done = 0.0
    for n in range(1, passes + 1):
        gains = swap_pass(w, w.via_price)
        done += sum(gains)
        print(f'pass {n}: {len(gains)} swaps, gain {sum(gains):.5f} after vias; {sum(1 for x in gains if x > 1e-4)} '
              f'gain over 0.0001 each', flush=True)
    print(f'swaps in all: {done:.5f}, {100 * done / before:.2f}% of the wire; check: wire now {w.total():.5f}')


def write_table(path, design_dir, coef, rc, via_price):
    """Writes gr/layer_swap.cpp's table: GCell size, grid side, microns, via price, layers, nets; R and C; a and b."""
    cap = tree_depth.design_file(design_dir, '.cap')
    with open(cap) as f:
        side = max(int(x) for x in f.readline().split()[1:3])
    head = [tree_depth.gcell_size(design_dir), side, elmore_rows.gcell_microns(cap), via_price, len(rc[1]), len(coef)]
    with open(path, 'w') as f:
        f.write(' '.join(repr(x) for x in head) + '\n')
        f.writelines(f'{r!r} {c!r}\n' for r, c in zip(*rc))
        f.writelines(f'{coef[i][0]!r} {coef[i][1]!r}\n' for i in range(len(coef)))


def selftest():
    """Two hand-made wires: the swap is found, priced and refused when its vias cost more; the ceiling matches."""
    rc = [0.0] * 5, [9.0, 1.0, 5.0, 3.0, 5.0]
    ok = True
    for via, want in ((0.0, 1), (1.0, 1), (9.0, 0)):
        w = Wires({0: (2.0, 0.0), 1: (1.0, 0.0)}, 1.0, rc, via)
        w.pins = {0: {}, 1: {(4, 7): {0}}}
        w.add(0, (3, 0, 7, 2, 6))  # the dearer net on layer 3 (C 3), 4 steps
        w.add(1, (1, 0, 7, 0, 9))  # the cheaper one on layer 1 (C 1): 4 x (3 - 1) x (2 - 1) = 8 to gain
        ok &= abs(ceiling(w) - 8.0) < 1e-9
        before = w.total()
        gains = swap_pass(w, 0.0)
        # vias: net 0's own ends need none; net 1 climbs 1 -> 3 at both ends (2 each) and at its pin (2 more)
        ok &= len(gains) == want and (not want or abs(gains[0] - (8.0 - 6 * via)) < 1e-9)
        ok &= abs(before - w.total() - (8.0 if want else 0.0)) < 1e-9
    runs, vias = net_runs([w.split() for w in ('0 0 metal2 0 0 metal3', '0 0 metal3 10 0 metal3',
                                               '10 0 metal3 30 0 metal3', '0 0 metal1 0 0 metal2')], 10)
    pins = net_pins(['a, -1e-10, [(0, 9, 9), (0, 0, 0)]', 'b, 1e-10, [(2, 1, 0)]'], runs, vias)  # b: a pin midway on the wire
    ok &= runs == [(2, 0, 0, 0, 3)] and pins == {(0, 0): {0}, (1, 0): {2}}
    ok &= selftest_model()
    print('SELF TEST', 'PASS' if ok else 'FAIL')
    return ok


def selftest_model():
    """coefficients() on elmore_rows' tiny design against the numbers by hand."""
    with tempfile.TemporaryDirectory() as folder:
        t = elmore_rows.TinyDesign(folder)
        open(t.grad, 'w').write('# tiny\n0 2.0 2.0\n')
        open(t.mult, 'w').write('# A_ref 1e8 /s\n0 3.0\n1 0\n')
        got = coefficients(t.dir, t.grad, t.mult, 100.0, t.lib)
    power = 100.0 * HALF_V2 * 3.0 * 1e8
    cdown = 2.0 + 4 * 2.1 * statistics.mean(elmore_rows.layer_rc()[1][1:]) / 2.0
    near = all(abs(x - y) < 1e-9 for x, y in zip(got[0], (2e-3 * t.rd + power, 2e-3 * cdown)))
    return near and got[1] == (0.0, 0.0)


def main():
    """Reads the command line, checks the files and prints the count."""
    a = sys.argv[1:]
    if a == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    out = table = None
    if len(a) == 6 and a[4] in ('--out', '--coef'):
        out, table = (a[5], None) if a[4] == '--out' else (None, a[5])
        a = a[:4]
    if len(a) != 4 or not os.path.isdir(a[0]) or not all(os.path.isfile(x) for x in a[1:]):
        sys.exit(__doc__.split('\n\n')[1] + '\n(a missing file, or a wrong option)')
    via, w_power, w_of = score_weights(a[0])
    coef, rc = coefficients(a[0], a[2], a[3], w_power), elmore_rows.layer_rc()
    if table:
        write_table(table, a[0], coef, rc, via * w_of)
        return
    w = load(a[1], a[0], coef, rc, via * w_of)
    report(w, 2)
    if out:
        layer_swap_route.write(w, a[1], a[0], out)


if __name__ == '__main__':
    main()
