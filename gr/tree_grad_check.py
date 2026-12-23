#!/usr/bin/env python3
"""tree_grad_check.py -- Part 245 step B0 (HISTORY_COST_SWEEP.md Part 252): the segment sensitivities of the ISPD 2026
gradient-guided router (Xiao et al., doi:10.1145/3764386.3779588, eqs. 24 and 26, Algorithm 1) beside pd39route's
path-aware tree (TimingTree::nodeAB, Part 227), both checked against the Elmore objective they differentiate.

  python3 gr/tree_grad_check.py [--trees N] [--seed S]   |   --selftest

A net's tree: segments e (one per non-root node, from its parent), resistance R(e), capacitance C(e); pin capacitance
at nodes; per-sink weights w_s >= 0. The objective
    D = sum_s w_s x ( R_drv x C_total + sum_{e on the driver -> s path} R(e) x (C(e)/2 + C_down(e)) )
with C_down(e) the wire and pin capacitance below e. The paper's arc delay is the path sum alone (its eqs. 4, 19: the
cell delay is a constant, eq. 10), i.e. R_drv = 0. Its sensitivities, by two traversals (Algorithm 1):
    dD/dC(e) = W(e) x R(e)/2 + sum_{f above e} R(f) x W(f)          (eq. 24; W(e) = sum of w_s over sinks below e)
    dD/dR(e) = W(e) x (C(e)/2 + C_down(e))                           (eq. 26)
pd39route's nodeAB (per segment; it averages per GCell step, the same thing for a uniform segment):
    A(e) = R_drv x W(root) + the same two terms,   B(e) = the same as eq. 26
D is linear in each R(e) and each C(e) separately, so a finite difference is exact up to rounding.
Prints, over N random trees, the largest error of each formula against D's differences, with and without R_drv.
"""
import random
import sys


def random_tree(rng, n):
    """A random tree of n nodes: parents, resistances, capacitances, pin capacitances and sink weights."""
    parent = [-1] + [rng.randrange(0, v) for v in range(1, n)]
    R = [0.0] + [rng.uniform(0.01, 0.5) for _ in range(1, n)]
    C = [0.0] + [rng.uniform(0.1, 3.0) for _ in range(1, n)]
    pin = [0.0] * n
    w = [0.0] * n
    kids = [[] for _ in range(n)]
    for v in range(1, n):
        kids[parent[v]].append(v)
    for v in range(1, n):
        if not kids[v] or rng.random() < 0.3:  # every leaf is a sink, some inner nodes too
            pin[v] = rng.uniform(0.5, 3.0)
            w[v] = rng.choice([0.0, rng.uniform(0.0, 2.0)]) if kids[v] else rng.uniform(0.0, 2.0)
    return parent, R, C, pin, w


def below(parent, R, C, pin, w):
    """Per node v (its segment parent -> v): wire and pin capacitance strictly below the segment, and W(v)."""
    n = len(parent)
    cd, W = list(pin), list(w)
    for v in range(n - 1, 0, -1):  # parents precede children (random_tree's order)
        cd[parent[v]] += cd[v] + C[v]
        W[parent[v]] += W[v]
    return cd, W


def objective(parent, R, C, pin, w, rdrv):
    """The weighted sum of the sinks' Elmore delays."""
    cd, _ = below(parent, R, C, pin, w)
    total = sum(C) + sum(pin)
    d = 0.0
    for s in range(1, len(parent)):
        if w[s] == 0.0:
            continue
        delay, v = rdrv * total, s
        while v > 0:
            delay += R[v] * (C[v] / 2.0 + cd[v])
            v = parent[v]
        d += w[s] * delay
    return d


def paper(parent, R, C, pin, w):
    """Algorithm 1: leaves up for C_down and W, root down for the upstream sum U (0 at the root)."""
    cd, W = below(parent, R, C, pin, w)
    n = len(parent)
    U = [0.0] * n
    dC, dR = [0.0] * n, [0.0] * n
    for v in range(1, n):
        u = parent[v]
        U[v] = (U[u] + R[u] * W[u]) if u > 0 else 0.0
        dC[v] = R[v] * W[v] / 2.0 + U[v]
        dR[v] = W[v] * (C[v] / 2.0 + cd[v])
    return dC, dR


def node_ab(parent, R, C, pin, w, rdrv):
    """pd39route's TimingTree::nodeAB with one step per segment (len 1, rstep R(v), C(v) per step)."""
    cd, W = below(parent, R, C, pin, w)
    n = len(parent)
    shared, A, B = [0.0] * n, [0.0] * n, [0.0] * n
    shared[0] = rdrv * W[0]
    for v in range(1, n):
        u = parent[v]
        A[v] = shared[u] + R[v] * W[v] / 2.0
        B[v] = W[v] * (C[v] / 2.0 + cd[v])
        shared[v] = shared[u] + R[v] * W[v]
    return A, B


def finite(parent, R, C, pin, w, rdrv, h=1e-3):
    """The objective's gradients by finite differences: for each C, and for each R."""
    d0 = objective(parent, R, C, pin, w, rdrv)
    dC, dR = [0.0] * len(R), [0.0] * len(R)
    for v in range(1, len(R)):
        C2 = list(C)
        C2[v] += h
        R2 = list(R)
        R2[v] += h
        dC[v] = (objective(parent, R, C2, pin, w, rdrv) - d0) / h
        dR[v] = (objective(parent, R2, C, pin, w, rdrv) - d0) / h
    return dC, dR


def compare(trees, seed):
    """The largest error of each formula over random trees."""
    rng = random.Random(seed)
    worst = {'paper vs D(R_drv=0)': 0.0, 'nodeAB vs D(R_drv=0)': 0.0, 'nodeAB vs D(R_drv)': 0.0,
             'paper vs D(R_drv)': 0.0, 'nodeAB A - paper dC - R_drv x W(root)': 0.0}
    for _ in range(trees):
        n = rng.randrange(2, 40)
        t = random_tree(rng, n)
        rdrv = rng.uniform(0.5, 5.0)
        fc0, fr0 = finite(*t, 0.0)
        fc, fr = finite(*t, rdrv)
        pc, pr = paper(*t)
        a0, b0 = node_ab(*t, 0.0)
        a, b = node_ab(*t, rdrv)
        _, W = below(*t)
        def rel(x, y):
            """The relative difference of two values."""
            return abs(x - y) / max(1.0, abs(y))
        for v in range(1, n):
            worst['paper vs D(R_drv=0)'] = max(worst['paper vs D(R_drv=0)'], rel(pc[v], fc0[v]), rel(pr[v], fr0[v]))
            worst['nodeAB vs D(R_drv=0)'] = max(worst['nodeAB vs D(R_drv=0)'], rel(a0[v], fc0[v]), rel(b0[v], fr0[v]))
            worst['nodeAB vs D(R_drv)'] = max(worst['nodeAB vs D(R_drv)'], rel(a[v], fc[v]), rel(b[v], fr[v]))
            worst['paper vs D(R_drv)'] = max(worst['paper vs D(R_drv)'], rel(pc[v], fc[v]))
            worst['nodeAB A - paper dC - R_drv x W(root)'] = max(worst['nodeAB A - paper dC - R_drv x W(root)'],
                                                                rel(a[v] - pc[v], rdrv * W[0]))
    return worst


def selftest():
    """The self test: a tree worked out by hand."""
    # a hand-computed tree: root 0 -> 1 (R 1, C 2), 1 -> 2 (R 2, C 1, pin 1, w 1), 1 -> 3 (R 1, C 1, pin 2, w 3)
    t = [-1, 0, 1, 1], [0.0, 1.0, 2.0, 1.0], [0.0, 2.0, 1.0, 1.0], [0.0, 0.0, 1.0, 2.0], [0.0, 0.0, 1.0, 3.0]
    pc, pr = paper(*t)
    # W: seg1 4, seg2 1, seg3 3; C_down: seg1 = 1 + 1 + 1 + 2 = 5, seg2 = 1, seg3 = 2
    want_c = [0.0, 1.0 * 4 / 2, 2.0 * 1 / 2 + 1.0 * 4, 1.0 * 3 / 2 + 1.0 * 4]
    want_r = [0.0, 4 * (2.0 / 2 + 5), 1 * (1.0 / 2 + 1), 3 * (1.0 / 2 + 2)]
    ok = all(abs(x - y) < 1e-12 for x, y in zip(pc + pr, want_c + want_r))
    a, b = node_ab(*t, 2.0)  # R_drv 2: A gains 2 x W(root) = 8 everywhere, B unchanged
    ok &= all(abs(a[v] - (want_c[v] + 8.0)) < 1e-12 and abs(b[v] - want_r[v]) < 1e-12 for v in range(1, 4))
    ok &= abs(objective(*t, 0.0) - (1 * (2 * 1.5 + 1 * 6) + 3 * (1 * 2.5 + 1 * 6))) < 1e-12  # 9 + 25.5
    worst = compare(200, 1)
    ok &= worst['paper vs D(R_drv=0)'] < 1e-6 and worst['nodeAB vs D(R_drv)'] < 1e-6
    ok &= worst['nodeAB A - paper dC - R_drv x W(root)'] < 1e-9 and worst['paper vs D(R_drv)'] > 1e-2
    print('tree_grad_check selftest:', 'pass' if ok else f'FAIL {worst}')
    return ok


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    args = dict(zip(sys.argv[1::2], sys.argv[2::2]))
    if set(args) - {'--trees', '--seed'} or len(sys.argv[1:]) % 2:
        sys.exit(__doc__)
    for k, v in compare(int(args.get('--trees', 1000)), int(args.get('--seed', 1))).items():
        print(f'{k:42s} largest relative error {v:.2e}')
