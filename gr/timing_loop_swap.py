"""timing_loop_swap.py -- timing_loop.py's last stage: layer swaps on the finished answer, kept only when the contest's own
tools score them better (HISTORY_COST_SWEEP.md Parts 306-310; the user, 2026-12-25).

Two candidates are made from the best route: the swaps of gr/layer_swap.cpp with the timing gradient of the .net's slacks
(tag ..._swapi; not on a design without a gradient ladder) and with that of the route's own slacks (gr/routed_grad.py, tag
..._swapr). They help some designs and hurt others, so neither is ever taken unscored. Not a program of its own:
timing_loop.py imports it and sets `tl` to itself (see timing_loop_checks.py).
"""
import os
import re
import shutil
import subprocess
import sys

tl = None  # the main module, set by timing_loop.py when it imports this part

SKIP = ('mempool_cluster',)  # about 30 GB of memory (mempool_group: 9.6 GB, Part 308); --swaps runs it anyway
TAG = re.compile(r'_swap[ir]$')
BUILD = 'g++', '-std=c++17', '-O2', '-ffp-contract=off'
FILES = 'layer_swap.cpp', 'layer_swap_io.h', 'layer_swap_wires.h', 'layer_swap_count.py', 'routed_grad.py', 'pin_slack.tcl'


def is_swap(tag):
    """Whether a candidate's tag names a swapped route."""
    return TAG.search(tag) is not None


def wanted(d, opts):
    """Why the stage does not run for design folder d with these options, or None when it does."""
    if '--no-swaps' in opts:
        return '--no-swaps'
    if '--no-activity' in opts and '--power-mult' not in opts:
        return 'no activity multipliers (--no-activity)'
    if '--swaps' not in opts and any(os.path.basename(x.rstrip('/')) in SKIP for x in (d, os.path.realpath(d))):
        return 'too large for a 24 GB machine; --swaps runs it'
    return None


def check(opts, p, d):
    """Adds to the problems p what the stage needs and this machine lacks."""
    if '--swaps' in opts and '--no-swaps' in opts:
        p.add('--swaps and --no-swaps contradict each other')
    if d is None or wanted(d, opts):
        return
    for f in FILES:
        p.need_file(os.path.join(tl.GR, f), 'the layer-swap stage')
    if shutil.which(BUILD[0]) is None:
        p.add('the layer-swap stage needs a C++ compiler (g++); --no-swaps runs without the stage')


def run(cmd, what):
    """Runs one step; stops the loop with its last words when it fails."""
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f'timing_loop.py: {what} failed (exit {r.returncode}):\n' + (r.stdout + r.stderr)[-1500:])
    return r.stdout


def gradients(d, work, best, n):
    """The gradient files to swap by, as [(tag suffix, path)]."""
    out = []
    if tl.GRAD is not None:
        path = tl.grad_file(d, work, n)
        out += [('_swapi', path)] if path else []
    routed = os.path.join(work, 'routed.arcs')
    run([sys.executable, os.path.join(tl.GR, 'routed_grad.py'), d, best['route'], str(int(n)), routed], 'the routed gradient')
    return out + [('_swapr', routed)]


def swapped(d, name, work, best, suffix, grad):
    """One swapped route, evaluated: a candidate like the best, with its own tag."""
    tag = best['tag'] + suffix
    route, table = os.path.join(work, tag + '.route'), os.path.join(work, tag + '.table')
    run([sys.executable, os.path.join(tl.GR, 'layer_swap_count.py'), d, best['route'], grad, tl.POWER_MULT, '--coef', table],
        'the swap cost table')
    said = run([os.path.join(work, 'layer_swap'), os.path.join(d, name + '.net'), best['route'], table, route], 'layer_swap')
    os.remove(table)
    print(f"{name}: {tag}: " + '; '.join(said.strip().splitlines()[1:]), flush=True)
    c = {k: best[k] for k in ('k3', 'kp', 'src', 'sf', 'smode') if k in best}
    tl.DONE.pop(tag, None)  # --resume: made and scored again, its scripts are not in run.json
    c.update(tag=tag, route=route, **tl.evaluate(d, name, route))
    tl.save(c)
    return c


def stage(d, name, work, b, best, w, n):
    """The swapped candidates of the best route, scored; none is better than the best unless its delta says so."""
    n_end = tl.N_ENDPOINTS or n
    run([*BUILD, '-o', os.path.join(work, 'layer_swap'), os.path.join(tl.GR, 'layer_swap.cpp')], 'building layer_swap')
    tl.unpack(best)
    new = [swapped(d, name, work, best, s, g) for s, g in gradients(d, work, best, n_end)]
    tl.sta(d, name, new)
    for c in new:
        c['delta'] = tl.delta(c, b, w, n)
        print(f"{name}: swaps {c['tag']} delta {c['delta']:+.4f} (from {best['delta']:+.4f}): "
              + ('better' if c['delta'] < best['delta'] else 'not kept'), flush=True)
    return new


def finish(d, name, work, allc, b, w, n):
    """The answer among allc with fresh numbers, after the swap stage, whose candidates are added to allc."""
    best = tl.settle_fresh(d, name, allc, b, w, n)
    if tl.SWAPS_OFF:
        print(f'{name}: no layer swaps ({tl.SWAPS_OFF})', flush=True)
        return best
    if best is b:  # nothing beat the unbiased route: no gradient-driven change is wanted
        return best
    allc += stage(d, name, work, b, best, w, n)
    best = tl.settle_fresh(d, name, allc, b, w, n)
    tl.prune(allc, best)
    return best


def selftest(replaced):
    """The options that turn the stage off, and that a swapped route is the answer only when it scores better."""
    ok = wanted('/x/ariane', {}) is None and wanted('/x/ariane', {'--no-swaps': None}) is not None
    ok &= wanted('/x/mempool_cluster', {}) is not None and wanted('/x/mempool_cluster', {'--swaps': None}) is None
    ok &= wanted('/x/ariane', {'--no-activity': None}) is not None and is_swap('k180r_swapi') and not is_swap('k180re70td')
    base = {'tag': 'base', 'delta': 0.0}
    for change, want in ((-0.1, 'k180r_swapr'), (0.1, 'k180r')):
        allc = [base, {'tag': 'k180r', 'delta': -1.0}]
        made = [{'tag': 'k180r_swapr', 'delta': -1.0 + change}]
        with replaced(SWAPS_OFF=None, prune=lambda *_: None, settle_fresh=lambda d, n, a, *_: min(a, key=lambda c: c['delta'])):
            keep, globals()['stage'] = stage, lambda *_, m=made: m
            try:
                ok &= finish('/x', 'x', '/w', allc, base, None, 1)['tag'] == want and len(allc) == 3
            finally:
                globals()['stage'] = keep
    return ok
