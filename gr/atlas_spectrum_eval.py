#!/usr/bin/env python3
"""atlas_spectrum_eval.py -- does the congestion spectrum (routability.cpp's spec_* / xs_*, Part 139) predict
routing outcomes beyond the Atlas's existing pre-routing measures? Standard library only.

  python3 gr/atlas_spectrum_eval.py ATLAS.json FEATURES.txt [PERMUTATIONS]

ATLAS.json is the Routing Difficulty Atlas's data (difficulty_data.py output: measures + outcomes per design);
FEATURES.txt is routability's output with the spectrum. For each contest set and outcome:
  1. Spearman rank correlation of every spectral measure with the outcome, next to the strongest existing measures;
  2. the Atlas's own fit (recaps/difficulty-atlas.template.html, drawFit): ridge least squares on standardized
     measures, penalty 2, outcome transformed as on the page, scored by leave-one-out R^2 (each design predicted by
     a model refitted and re-standardized without it). Baseline: the two existing measures with the largest
     |Spearman| for that outcome in that set; then the baseline plus each spectral measure in turn;
  3. a permutation test of the best gain: every spectral measure shuffled across designs, the best of the ten gains
     recomputed, PERMUTATIONS times (default 500) -- p = the share of shuffles whose best gain is at least the
     observed best gain (this accounts for picking the best of ten).
"""
import json
import math
import random
import sys

from rank_stats import ranks

SPEC = ['spec_len', 'spec_rel', 'spec_large', 'spec_small', 'spec_slope',
        'xs_len', 'xs_rel', 'xs_large', 'xs_small', 'xs_slope']
LOG_SPEC = {'spec_len', 'xs_len'}  # wavelengths: compared on a log scale
# The Atlas's measures and their transforms (template M list); every measure the page offers.
EXISTING = {'nets_all': 'log', 'pins': 'log', 'tiles': 'log', 'layers': '', 'tracks_h': '', 'tracks_v': '',
            'pin_density': '', 'pin_per_htrack': '', 'pin_per_vtrack': '', 'row_cv': '', 'col_cv': '',
            'pv_mean': '', 'pv_p99': '', 'pv_max': 'log', 'ppn_mean': '', 'ppn_median': '', 'ppn_p90': '',
            'ppn_p99': '', 'ppn_max': 'log', 'ppn_skew': 'log', 'ppn_share2': '', 'ppn_share10': '',
            'big_share': '', 'regions': 'log1p', 'region_top': '', 'reg4_cv': '', 'reg8_cv': '', 'reg16_cv': '',
            'reg16_maxmean': '', 'reg16_gini': '', 'reg4_span2': '', 'reg8_span2': '', 'reg16_span2': '',
            'rsmt_per_net': '', 'rsmt_per_gcell': '', 'rsmt_per_track': '', 'util': '', 'rudy_p99': '',
            'rudy_over': '', 'rudy_excess': 'log1p', 'esc_max': '', 'esc_p999': '', 'cut3_max': '',
            'cut3_over1': 'log1p', 'long_share': ''}
OUTCOMES = {'overflow': 'log1p', 'over_share': 'log1p', 'of_gcell': 'log', 'cpu_mstep': 'log', 'detour': ''}
SETS = [('ISPD 2008', lambda s: s == 'ispd08'), ('ISPD 2024', lambda s: s == 'ispd24'),
        ('ISPD 2025', lambda s: s.startswith('ispd25'))]


def tf(v, kind):
    """The value transformed as `kind` says (log, log1p or as it is); None if it cannot be."""
    if v is None or not isinstance(v, (int, float)) or not math.isfinite(v):
        return None
    if kind == 'log':
        return math.log10(v) if v > 0 else None
    if kind == 'log1p':
        return math.log10(1 + max(0.0, v))
    return float(v)


def pearson(x, y):
    """Pearson's correlation of x and y; None with fewer than 3 points or no spread."""
    n = len(x)
    if n < 3:
        return None
    mx, my = sum(x) / n, sum(y) / n
    sxy = sum((a - mx) * (b - my) for a, b in zip(x, y))
    sxx = sum((a - mx) ** 2 for a in x)
    syy = sum((b - my) ** 2 for b in y)
    return sxy / math.sqrt(sxx * syy) if sxx > 0 and syy > 0 else None


def spearman(x, y):
    """Spearman's correlation: Pearson's on the ranks."""
    return pearson(ranks(x), ranks(y))


def solve(A, b):
    """Solves A x = b by Gauss-Jordan elimination; None if A is singular."""
    n = len(A)
    M = [row[:] + [b[i]] for i, row in enumerate(A)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(M[r][c]))
        if abs(M[p][c]) < 1e-12:
            return None
        M[c], M[p] = M[p], M[c]
        for r in range(n):
            if r != c:
                f = M[r][c] / M[c][c]
                M[r] = [a - f * bb for a, bb in zip(M[r], M[c])]
    return [M[i][n] / M[i][i] for i in range(n)]


def ridge(X, y, lam):
    """Ridge regression of y on X with penalty lam: (mean of y, coefficients), or None."""
    n, p = len(X), len(X[0])
    my = sum(y) / n
    A = [[sum(x[i] * x[j] for x in X) + (lam if i == j else 0) for j in range(p)] for i in range(p)]
    b = [sum(x[i] * (y[r] - my) for r, x in enumerate(X)) for i in range(p)]
    beta = solve(A, b)
    return (my, beta) if beta else None


def loo_q2(cols, y, lam=2.0):
    """The page's leave-one-out R^2: cols are the measures' (transformed) values, one list per measure."""
    n = len(y)
    my = sum(y) / n
    sst = sum((v - my) ** 2 for v in y)
    if sst <= 0:
        return None
    press = 0.0
    for i in range(n):
        keep = [j for j in range(n) if j != i]
        means = [sum(c[j] for j in keep) / len(keep) for c in cols]
        sds = [math.sqrt(sum((c[j] - m) ** 2 for j in keep) / len(keep)) or 1.0 for c, m in zip(cols, means)]
        Xi = [[(c[j] - m) / s for c, m, s in zip(cols, means, sds)] for j in keep]
        f = ridge(Xi, [y[j] for j in keep], lam)
        p = f[0] + sum((c[i] - m) / s * b for c, m, s, b in zip(cols, means, sds, f[1])) if f else my
        press += (y[i] - p) ** 2
    return 1 - press / sst


def number_or_text(v):
    """The value as a number if it is one, else as it is."""
    try:
        return float(v)
    except ValueError:
        return v


def read_features(path):
    """The FEATURES.txt lines that start with set=, as {(set, design): {key: number or text}}."""
    spec = {}
    for line in open(path):
        if not line.startswith('set='):
            continue
        d = {k: number_or_text(v) for k, v in (tok.split('=', 1) for tok in line.split() if '=' in tok)}
        spec[(d['set'], d['design'])] = d
    return spec


def join_rows(atlas, spec):
    """The Atlas rows that have a feature line, each extended with its spectral measures."""
    rows = []
    for r in atlas:
        s = spec.get((r['set'], r['design']))
        if s:
            rows.append(dict(r, **{k: s[k] for k in SPEC + ['spec_scale'] if k in s}))
    return rows


def rho_of(sub, ys, key, idx):
    """Spearman correlation of one measure with the outcome over the designs idx, and how many designs had it."""
    pairs = [(sub[i].get(key), ys[i]) for i in idx]
    pairs = [(a, b) for a, b in pairs if isinstance(a, (int, float)) and math.isfinite(a)]
    return (spearman([a for a, _ in pairs], [b for _, b in pairs]), len(pairs)) if len(pairs) >= 6 else (None, 0)


def col(sub, key, idx, kind):
    """One measure over the designs idx, transformed."""
    return [tf(sub[i].get(key), kind) for i in idx]


def q2_with(sub, ys, base, extra, idx, override=None):
    """Leave-one-out R^2 of the baseline measures plus (optionally) one more column."""
    cols = [col(sub, k, idx, EXISTING[k]) for k in base]
    if extra:
        c = override if override is not None else col(sub, extra, idx, 'log' if extra in LOG_SPEC else '')
        cols.append(c)
    return loo_q2(cols, [ys[i] for i in idx])


def print_correlations(sname, oname, sub, ys, ok):
    """Section 1: the strongest existing measures and every spectral one; returns the existing ones, strongest first."""
    ex = [(k, rho_of(sub, ys, k, ok)) for k in EXISTING]
    ex = [(k, r) for k, (r, n) in ex if r is not None]
    ex.sort(key=lambda t: -abs(t[1]))
    sp = [(k,) + rho_of(sub, ys, k, ok) for k in SPEC]
    print(f'\n== {sname}: {oname} ({len(ok)} designs)')
    print('  strongest existing: ' + ', '.join(f'{k} {r:+.2f}' for k, r in ex[:4]))
    print('  spectral:           ' + ', '.join(f'{k} {r:+.2f}' + ('' if n == len(ok) else f' (n {n})')
                                             for k, r, n in sp if r is not None))
    return ex


def loo_gains(sub, ys, ok, base):
    """Section 2: for each spectral measure, the baseline's and the extended model's leave-one-out R^2."""
    gains = []
    for k in SPEC:
        idx = [i for i in ok if all(tf(sub[i].get(b), EXISTING[b]) is not None for b in base)
               and tf(sub[i].get(k), 'log' if k in LOG_SPEC else '') is not None]
        if len(idx) < len(base) + 4:
            continue
        q0, q1 = q2_with(sub, ys, base, None, idx), q2_with(sub, ys, base, k, idx)
        if q0 is None or q1 is None:
            continue
        gains.append((k, q0, q1, idx))
    return gains


def permutation_p(sub, ys, base, gains, obs, nperm, rng):
    """Section 3: the share of shuffles (each measure shuffled within its own designs) whose best gain reaches obs."""
    hit = 0
    for _ in range(nperm):
        mx = -1e9
        for k, q0, _, idx in gains:
            c = col(sub, k, idx, 'log' if k in LOG_SPEC else '')
            rng.shuffle(c)
            q1 = q2_with(sub, ys, base, k, idx, c)
            if q1 is not None:
                mx = max(mx, q1 - q0)
        hit += mx >= obs - 1e-12
    return (hit + 1) / (nperm + 1)


def evaluate(sname, oname, sub, ys, ok, nperm, rng):
    """Prints the three sections for one contest set and one outcome."""
    ex = print_correlations(sname, oname, sub, ys, ok)
    # LOO R^2: the baseline (top two existing) and + each spectral measure, on designs with all values
    base = [k for k, _ in ex[:2]]
    gains = loo_gains(sub, ys, ok, base)
    if not gains:
        return
    q0all = gains[0][1]
    print('  LOO R^2: baseline [' + ', '.join(base) + f'] {q0all:.2f}; + ' + ', '.join(
        f'{k} {q1:.2f}' for k, _, q1, _ in gains))
    best = max(gains, key=lambda g: g[2] - g[1])
    obs = best[2] - best[1]
    p = permutation_p(sub, ys, base, gains, obs, nperm, rng)
    print(f'  best gain: {best[0]} {obs:+.2f} (LOO R^2 {best[1]:.2f} -> {best[2]:.2f}); permutation p = '
          f'{p:.3f} ({nperm} shuffles, best of {len(gains)})')


def main():
    """Reads the Atlas and the features, then evaluates every contest set and outcome."""
    atlas = json.load(open(sys.argv[1]))
    nperm = int(sys.argv[3]) if len(sys.argv) > 3 else 500
    rows = join_rows(atlas, read_features(sys.argv[2]))
    rng = random.Random(139)
    for sname, inset in SETS:
        sub = [r for r in rows if inset(r['set'])]
        for oname, otf in OUTCOMES.items():
            ys = [tf(r['outcome'].get(oname), otf) for r in sub]
            ok = [i for i, v in enumerate(ys) if v is not None]
            if len(ok) < 8 or len(set(ys[i] for i in ok)) < 4:
                continue
            evaluate(sname, oname, sub, ys, ok, nperm, rng)


if __name__ == '__main__':
    main()
