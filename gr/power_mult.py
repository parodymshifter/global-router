#!/usr/bin/env python3
"""power_mult.py -- per-net power-term multipliers from switching activity, for pd39route's PD39ROUTE_POWER_MULT
(HISTORY_COST_SWEEP.md Part 245). Standard library only.

  python3 gr/power_mult.py DUMP.tsv DESIGN.net OUT.mult [--cap M]  |  --selftest

DUMP.tsv is gr/activity_dump.tcl's table for one routed solution of the design: per net its driver's switching activity
(OpenSTA's propagated activity, transitions per second) and its wire capacitance (fF). The power the contest scores
grows with activity x capacitance, but pd39route's power term (PD39ROUTE_POWER_LAYERS: kp x C_l / max C) charges every
net's wire alike; Part 245 A0 found 47% of visible mempool_group's signal wire on nets that never switch. Here each net
gets

    m = activity / A_ref,   A_ref = sum(activity x wire C) / sum(wire C) over the design's nets,

so a net at the wire-weighted mean activity keeps the term as it was, the total pull over the dump's wire is unchanged,
a net that never switches pays nothing (m 0) and a busy one pays more. --cap M bounds m at M (default: none, within the
router's 1e6). Nets are matched by name as gr/timing_loop.py does (backslashes removed); a net of the .net the dump
lacks is not listed (the router keeps 1 for it) and is counted on stderr. Output: "<net index in the .net's order> <m>"
per listed net, after hash-sign header lines.
"""
import csv
import sys


def net_index(net_path):
    """Net name -> its index in the .net's order (the router's net id), as gr/timing_loop.py reads it."""
    idx = {}
    with open(net_path) as f:
        for line in f:
            line = line.strip()
            if line and line not in '()' and ',' not in line:
                idx[line.replace('\\', '')] = len(idx)
    return idx


def multipliers(rows, idx, cap=None):
    """rows: dicts with net, activity, wire_fF. Returns ({index: m}, A_ref, matched, missing-from-dump count)."""
    act, wire = {}, {}
    for r in rows:
        i = idx.get(r['net'].replace('\\', ''))
        if i is None:
            continue
        act[i] = max(0.0, float(r['activity']))
        wire[i] = max(0.0, float(r['wire_fF']))
    sw = sum(wire.values())
    saw = sum(act[i] * wire[i] for i in act)
    if not (sw > 0 and saw > 0):
        raise SystemExit('power_mult.py: no wire capacitance on switching nets in the dump (A_ref undefined)')
    ref = saw / sw
    hi = min(cap, 1e6) if cap else 1e6
    return {i: min(a / ref, hi) for i, a in act.items()}, ref, len(act), len(idx) - len(act)


def selftest():
    """The self test: multipliers of a small made-up design."""
    ok = True
    idx = net_index_from_text('a\n(\nd/Z, 0, [(0, 1, 1)]\n)\nb\\[0\\]\n(\nd/Z, 0, [(0, 1, 1)]\n)\nc\n(\n)\n')
    ok &= idx == {'a': 0, 'b[0]': 1, 'c': 2}
    rows = [{'net': 'a', 'activity': '0', 'wire_fF': '30'}, {'net': 'b[0]', 'activity': '2e8', 'wire_fF': '10'},
            {'net': 'clk', 'activity': '1e9', 'wire_fF': '0'}]
    m, ref, matched, missing = multipliers(rows, idx)
    # A_ref = (0 x 30 + 2e8 x 10) / 40 = 5e7: a 0, b 4; the clock is not a .net net; c is missing from the dump
    ok &= abs(ref - 5e7) < 1e-3 and m == {0: 0.0, 1: 4.0} and matched == 2 and missing == 1
    # the wire-weighted mean multiplier is 1: the term's total pull over the dump's wire is unchanged
    ok &= abs((m[0] * 30 + m[1] * 10) / 40 - 1.0) < 1e-12
    ok &= multipliers(rows, idx, cap=3)[0][1] == 3.0
    try:
        multipliers([{'net': 'a', 'activity': '0', 'wire_fF': '30'}], idx)
        ok = False
    except SystemExit:
        pass
    print('power_mult selftest:', 'PASS' if ok else 'FAIL')
    return ok


def net_index_from_text(text):
    """Net name -> index, for .net text (through a temporary file)."""
    import os
    import tempfile
    with tempfile.NamedTemporaryFile('w', suffix='.net', delete=False) as f:
        f.write(text)
    try:
        return net_index(f.name)
    finally:
        os.remove(f.name)


def main():
    """The command line: the self test, or one multiplier file."""
    a = sys.argv[1:]
    if a == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    cap = None
    if '--cap' in a:
        k = a.index('--cap')
        cap = float(a[k + 1])
        if not cap > 0:
            raise SystemExit('power_mult.py: --cap must be > 0')
        del a[k:k + 2]
    if len(a) != 3:
        raise SystemExit(__doc__)
    dump, net, out = a
    idx = net_index(net)
    with open(dump) as f:
        rows = list(csv.DictReader(f, delimiter='\t'))
    m, ref, matched, missing = multipliers(rows, idx, cap)
    zero = sum(1 for v in m.values() if v == 0)
    with open(out, 'w') as f:
        f.write(f'# power_mult.py {dump} {net}: A_ref {ref:.6g} /s (wire-weighted mean activity), cap {cap or 1e6:g}\n')
        f.write(f'# {matched} nets listed ({zero} at 0), {missing} nets of the .net not in the dump (kept at 1)\n')
        for i in sorted(m):
            f.write(f'{i} {m[i]:.6g}\n')
    print(f'power_mult.py: {matched} nets listed, {zero} at 0, max {max(m.values()):.4g}, A_ref {ref:.4g}; '
          f'{missing} .net nets not in the dump', file=sys.stderr)


if __name__ == '__main__':
    main()
