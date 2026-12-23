#!/usr/bin/env python3
"""steiner_gap.py -- how far the routed trees of the Elmore stage's classed nets sit above the rectilinear Steiner minimum
of their pins (HISTORY_COST_SWEEP.md Part 239). Standard library plus gr/steiner_min (built from gr/steiner_min.cpp).

  python3 gr/steiner_gap.py STEINER_MIN ROUTE DESIGN_DIR SLACK_FILE|none MODE [--list OUT.tsv]  |  --selftest

For every net `elmore_rows.py` classes (SLACK_FILE and MODE as there; the same nets `tree_depth.py` measures): the
route's wire projected to 2D, counted as unique GCell-to-GCell steps (so a run doubled on two layers counts once), against
the Steiner minimum over the net's distinct pin GCells. Any route connects its pins, so its 2D steps are never below
the exact minimum (method E); 1-Steiner (H) and batched 1-Steiner (B) are upper bounds on the minimum, so a gap measured against them is a lower
bound on the true gap; nets above steiner_min's --batch-max (N) are reported apart, with the gap's upper bound against
max(hpwl, ceil(2 mst / 3)).

Then what closing the gap would buy under the Elmore model `elmore_rows.py` uses (the driver term R_drv x C_total is ~99%
of these nets' delay, Part 232): the net's wire capacitance (unique (step, layer) planar runs x C per layer x GCell
length, standard25.env's R and C) scaled down by rsmt / routed 2D steps, against C_total = wire + sink pin capacitance
(NanGate45's Liberty), weighed by R_drv. Upper bound: a real Steiner-minimum route would also move onto other layers and
GCells, and the router chose the longer wire for congestion.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import elmore_rows
import tree_depth


def steps2d(segs, g):
    """The route's 2D length in unique GCell steps."""
    adj = tree_depth.graph(segs, g)
    return sum(len(v) for v in adj.values()) // 2


def wire_cap(segs3, g, um, C):
    """The capacitance of the net's wire, each (step, layer) counted once."""
    seen = set()
    for x1, y1, l1, x2, y2, _l2 in segs3:
        a, b = (x1 // g, y1 // g), (x2 // g, y2 // g)
        if a == b:
            continue
        dx = (b[0] > a[0]) - (b[0] < a[0])
        dy = (b[1] > a[1]) - (b[1] < a[1])
        p = a
        while p != b:
            q = p[0] + dx, p[1] + dy
            seen.add((min(p, q), max(p, q), l1))
            p = q
    return sum(C[l] * um for _, _, l in seen)


def run_steiner(binary, nets):
    """Runs steiner_min on the nets: index -> its lengths and method."""
    inp = ''.join(f'{i} ' + ' '.join(f'{x} {y}' for x, y in pts) + '\n' for i, pts in nets)
    out = subprocess.run([binary], input=inp, capture_output=True, text=True, check=True).stdout
    res = {}
    for line in out.splitlines():
        a = line.split()
        res[int(a[0])] = int(a[1]), int(a[2]), int(a[3]), int(a[4]), a[5]
    return res


def bucket(k):
    """The pin-count class k falls in."""
    for lo, hi, lab in ((0, 2, '2 pins'), (3, 4, '3-4'), (5, 10, '5-10'), (11, 30, '11-30')):
        if lo <= k <= hi:
            return lab
    return '>30'


def measure(binary, route, design_dir, slack_file, mode, listing=None):
    """Measures every classed net: its routed steps, Steiner minimum, wire and pin capacitance."""
    d = design_dir.rstrip('/')
    name = os.path.basename(d)
    rows = tree_depth.measure(route, design_dir, slack_file, mode)
    allnets = dict(elmore_rows.nets(os.path.join(d, name + '.net')))
    R, C = elmore_rows.layer_rc()
    drive, caps = elmore_rows.liberty(elmore_rows.LIBERTY)
    comp = elmore_rows.components(os.path.join(d, name + '.def'))
    with open(os.path.join(d, name + '.cap')) as f:
        f.readline()
        f.readline()
        g = int(float(f.readline().split()[0]))
    um = g / 2000.0
    want = {r[1] for r in rows}
    r2 = tree_depth.route_nets(route, want)
    r3 = tree_depth.route_nets3(route, want)
    st = run_steiner(binary, [(r[0], sorted({p[2] for p in allnets[r[0]]})) for r in rows])
    known = []
    for r in rows:
        inst, _, p = allnets[r[0]][0][0].rpartition('/')
        v = drive.get(comp.get(inst), {}).get(p)
        if v is not None:
            known.append(v)
    rmed = sorted(known)[len(known) // 2] if known else 2.0
    out = []
    for r in rows:
        i = r[0]
        pins = allnets[i]
        k, hp, ms, rs, how = st[i]
        s2 = steps2d(r2[r[1]], g)
        cw = wire_cap(r3[r[1]], g, um, C)
        cp = 0.0
        for q in pins[1:]:
            inst, _, pn = q[0].rpartition('/')
            cp += caps.get(comp.get(inst), {}).get(pn, 1.5)
        inst, _, pn = pins[0][0].rpartition('/')
        rd = drive.get(comp.get(inst), {}).get(pn, rmed)
        lb = rs if how in 'EHBT' else max(hp, -(-2 * ms // 3))
        out.append(dict(i=i, net=r[1], cls=r[2], k=k, hpwl=hp, mst=ms, rsmt=rs, how=how, lb=lb, steps=s2, cw=cw, cp=cp, rd=rd))
    if listing:
        keys = ['i', 'net', 'cls', 'k', 'hpwl', 'mst', 'rsmt', 'how', 'lb', 'steps', 'cw', 'cp', 'rd']
        with open(listing, 'w') as f:
            f.write('\t'.join(keys) + '\n')
            f.writelines('\t'.join(str(o[x]) for x in keys) + '\n' for o in out)
    return out


def report(out, label):
    """A summary of the nets measured, as text."""
    if not out:
        return f'{label}: no nets'
    s = sum(o['steps'] for o in out)
    m = sum(o['lb'] for o in out)
    mst = sum(o['mst'] for o in out)
    above = sum(1 for o in out if o['steps'] > o['lb'])
    dc = sum(o['rd'] * o['cw'] * max(0, o['steps'] - o['lb']) / o['steps'] for o in out if o['steps'] > 0)
    tot = sum(o['rd'] * (o['cw'] + o['cp']) for o in out)
    wshare = sum(o['rd'] * o['cw'] for o in out) / tot if tot else 0.0
    return (f'{label}: {len(out)} nets, routed {s} vs Steiner {m} GCells ({(s / m - 1) if m else 0:+.2%}; MST {mst}), '
            f'{above / len(out):.0%} above it; wire {wshare:.0%} of R_drv-weighted C; closing the gap cuts the driver term '
            f'by at most {dc / tot if tot else 0:.2%}')


def selftest():
    """The self test: small trees measured by hand."""
    ok = True
    segs = [(0, 0, 40, 0), (20, 0, 20, 20), (20, 0, 20, 0)]  # a T: 4 + 2 steps at g = 10
    ok &= steps2d(segs, 10) == 6
    ok &= steps2d(segs + [(0, 0, 40, 0)], 10) == 6  # a doubled run counts once
    s3 = [(0, 0, 1, 40, 0, 1), (0, 0, 3, 40, 0, 3), (20, 0, 1, 20, 0, 3)]
    ok &= abs(wire_cap(s3, 10, 1.0, [0, 1.0, 0, 2.0]) - 12.0) < 1e-9  # 4 steps on layer 1 and 4 on layer 3
    ok &= bucket(2) == '2 pins' and bucket(4) == '3-4' and bucket(31) == '>30'
    print('steiner_gap selftest', 'PASS' if ok else 'FAIL')
    return ok


if __name__ == '__main__':
    a = sys.argv[1:]
    if a == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    listing = None
    if '--list' in a:
        k = a.index('--list')
        listing = a[k + 1]
        del a[k:k + 2]
    if len(a) != 5:
        sys.exit(__doc__)
    binary, route, design_dir, slack_file, mode = a
    out = measure(binary, route, design_dir, slack_file, mode, listing=listing)
    print(report(out, 'classed'))
    for c in (3, 2, 1):
        print(report([o for o in out if o['cls'] == c], f'class {c}'))
    for b in ('2 pins', '3-4', '5-10', '11-30', '>30'):
        print(report([o for o in out if bucket(o['k']) == b], f'pins {b}'))
    big = [o for o in out if o['how'] == 'N']
    print(f'not computed (> batch-max pins): {len(big)} nets, {sum(o["steps"] for o in big)} of '
          f'{sum(o["steps"] for o in out)} routed GCells (their gap is against the lower bound max(hpwl, 2 mst / 3))')
