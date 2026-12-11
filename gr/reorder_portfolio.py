#!/usr/bin/env python3
"""reorder_portfolio.py -- ISPD 2008: several reorderings of the slow tier under the two-ended search, the best kept
(HISTORY_COST_SWEEP.md Part 202).

  python3 gr/reorder_portfolio.py DESIGN.gr WORK_DIR [--out BEST.route] [--spreads 64,56,80,68,60,72] [--jobs 2]
      [--router ./pd39route] [--set VAR=value ...] [--settings @standard.env @fast08.env @speed08.env] [--no-noslow-first]
      | --selftest

Why (Parts 198-201). The two-ended search (PD39ROUTE_SEARCH_BIDIR=2) routes the sixteen designs 3.1x faster and
leaves the eleven zero-overflow designs as they were, but each residue comes out a little worse (newblue1 over six
reorderings: 27.7 on average against the one-ended 24.0) with a wide scatter (22-36): which of the equal-cost routes a
search returns is not neutral over hundreds of negotiation rounds. The scatter is also the opportunity: a reordering
of the slow tier's batches (PD38ROUTE_SLOW_SPREAD, quality-neutral on average) costs one fast run, and the best of a
few is as good as the one-ended runs' best. So: spend part of the saved time on overflow.

What it does.
  1. Routes the design once at the first spread (64, the standard's). Every run goes through run_batch.sh /
     run_checked.sh: tracked memory and time, gr_verify, eval2008.pl, one summary line.
  2. If that run is legal and ends at zero overflow, it is the result: a design that reaches zero pays nothing.
  3. Otherwise routes the remaining spreads, --jobs at a time (never more than 3, the machine-wide cap; the routes
     do not depend on how many run at once), and keeps the best by the contest's order: total overflow, then max
     overflow, then scored wirelength -- among runs with status=OK only (legal, and gr_verify = eval2008.pl).
  4. Writes WORK_DIR/portfolio.tsv (every run, the kept one marked, wall time of the whole portfolio) and, with
     --out, the kept route (uncompressed unless the name ends in .gz).

Step 0, without the slow tier (Part 249; the default since 2026-12-11, the user; --no-noslow-first gives the
reorderings alone back). Part 248 found the slow tier pays only on the hardest
residues: without it (VROUTE_SLOW_ROUNDS=0) the twelve zero-overflow designs stay at zero in 65% less time with a little
less wire, newblue4 and newblue3 are no worse, and bigblue4 / newblue7 are worse (134-144 vs 132, 74-78 vs 56). So
step 0 routes the design once without the slow tier; if that run is legal and at zero overflow it is the result.
Otherwise steps 1-3 run as above and the no-slow-tier run competes with them for the kept route. Measured on all sixteen
(Part 249): never worse than the reorderings alone; the twelve zero-overflow designs route 65% faster with 0.05-0.40% less
wire; newblue3 31402 -> 31384, newblue4 134 -> 132; bigblue4 130 and newblue7 56 unchanged.

Settings: --settings (default the 2008 standard with the speed layer) plus PD39ROUTE_SEARCH_BIDIR=2 and
PD39ROUTE_REGION_COST_REROUTES=1600000 (Part 199's stop, which the two-ended search needs), plus any --set pairs,
which come last and so override. Standard library only. WORK_DIR must not contain a space (job lines are split on
spaces); a design path with a space is linked into WORK_DIR.
"""
import argparse
import gzip
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

GR = os.path.dirname(os.path.abspath(__file__))
DEFAULT_SPREADS = '64,56,80,68,60,72'
DEFAULT_SETTINGS = ['@standard.env', '@fast08.env', '@speed08.env']
SEARCH = ['PD39ROUTE_SEARCH_BIDIR=2', 'PD39ROUTE_REGION_COST_REROUTES=1600000']
NOSLOW = 'VROUTE_SLOW_ROUNDS=0'  # Part 248: the pattern stage straight into the late stages
FIELDS = ('status', 'of', 'max', 'wl', 'eval_of', 'eval_max', 'eval_wl', '2d', 'real_s', 'cpu_s', 'rss_mb')


def parse_summary(line):
    f = line.split()
    rec = {'name': f[0]}
    for kv in f[1:]:
        if '=' in kv:
            k, v = kv.split('=', 1)
            rec[k] = v
    return rec


def key(rec):
    """The contest's order: total overflow, max overflow, scored wirelength."""
    return (int(rec['of']), int(rec['max']), int(rec['wl']))


def best_of(recs):
    ok = [r for r in recs if r.get('status') == 'OK']
    return min(ok, key=key) if ok else None


def variants(spreads):
    """(label, extra settings) for each spread."""
    return [(f'sp{sp}', [f'PD38ROUTE_SLOW_SPREAD={sp}']) for sp in spreads]


def run_batch(work, tag, bench, router, settings, sets, runs, jobs, part):
    jobfile = os.path.join(work, f'{tag}.{part}.jobs')
    with open(jobfile, 'w') as f:
        for label, extra in runs:
            f.write(' '.join([f'{tag}_{label}', bench, router] + settings + SEARCH + extra + sets) + '\n')
    env = dict(os.environ, MAX_JOBS=str(jobs))
    with open(os.path.join(work, f'{tag}.{part}.log'), 'w') as log:
        subprocess.run([os.path.join(GR, 'run_batch.sh'), jobfile, work], cwd=GR, env=env, stdout=log,
                       stderr=subprocess.STDOUT, check=True)
    recs = []
    labels = {f'{tag}_{label}': label for label, _ in runs}
    for line in open(jobfile + '.summary'):
        r = parse_summary(line)
        if r['name'] in labels:
            r['spread'] = labels[r['name']][2:] if labels[r['name']].startswith('sp') else labels[r['name']]
            recs.append(r)
    return recs


def portfolio(design, work, out=None, spreads=DEFAULT_SPREADS, jobs=2, router='./pd39route', settings=None, sets=None,
              log=print, noslow_first=True):
    if ' ' in work:
        raise SystemExit('reorder_portfolio.py: WORK_DIR must not contain a space: ' + work)
    os.makedirs(work, exist_ok=True)
    jobs = max(1, min(3, jobs))
    settings = settings or DEFAULT_SETTINGS
    sets = sets or []
    spreads = [int(x) for x in str(spreads).split(',') if x]
    if not spreads:
        raise SystemExit('reorder_portfolio.py: no spreads given')
    tag = re.sub(r'[^A-Za-z0-9]+', '_', os.path.basename(design).split('.')[0])
    bench = os.path.abspath(design)
    if ' ' in bench:
        link = os.path.join(work, os.path.basename(design))
        if os.path.lexists(link):
            os.remove(link)
        os.symlink(bench, link)
        bench = link
    t0 = time.time()
    recs = []
    if noslow_first:
        log(f'{tag}: without the slow tier first')
        recs = run_batch(work, tag, bench, router, settings, sets, [('noslow', [NOSLOW])], 1, 'noslow')
        ns = recs[0] if recs else None
        check_two_ended(work, tag, 'noslow', router, sets)
        if ns and ns.get('status') == 'OK' and int(ns['of']) == 0:
            log(f"{tag}: zero overflow without the slow tier ({float(ns['real_s']):.0f} s): no further runs")
            return finish(work, tag, recs, t0, jobs, out, log)
        log(f"{tag}: without the slow tier ended {ns.get('status') if ns else 'without a summary'} at overflow "
            f"{ns.get('of') if ns else '?'}; the reorderings follow")
    log(f'{tag}: spread {spreads[0]} first')
    first_recs = run_batch(work, tag, bench, router, settings, sets, variants(spreads[:1]), 1, 'first')
    recs += first_recs
    first = first_recs[0] if first_recs else None
    check_two_ended(work, tag, f'sp{spreads[0]}', router, sets)
    early = bool(first) and first.get('status') == 'OK' and int(first['of']) == 0
    if early:
        log(f"{tag}: zero overflow at spread {spreads[0]} ({float(first['real_s']):.0f} s): no further runs")
    elif len(spreads) > 1:
        log(f"{tag}: spread {spreads[0]} ended {first.get('status') if first else 'without a summary'} at overflow "
            f"{first.get('of') if first else '?'}; routing spreads {spreads[1:]}, {jobs} at a time")
        recs += run_batch(work, tag, bench, router, settings, sets, variants(spreads[1:]), jobs, 'rest')
    return finish(work, tag, recs, t0, jobs, out, log)


def desc(r):
    return 'no slow tier' if r['spread'] == 'noslow' else f"spread {r['spread']}"


def check_two_ended(work, tag, label, router, sets):
    """The router must be a build that has the two-ended search: an older one ignores the setting without a word."""
    err = os.path.join(work, f'{tag}_{label}.stderr')
    if any(x.startswith('PD39ROUTE_SEARCH_BIDIR=') and not x.endswith('=0') for x in SEARCH + sets) and not (
            os.path.exists(err) and re.search(r'^two-ended search: \d+ searches', open(err, errors='replace').read(), re.M)):
        raise SystemExit(f'reorder_portfolio.py: {router} did not search from both ends (no "two-ended search:" line in '
                         f'{err}): pass --router a build with PD39ROUTE_SEARCH_BIDIR')


def finish(work, tag, recs, t0, jobs, out, log):
    wall = time.time() - t0
    best = best_of(recs)
    with open(os.path.join(work, 'portfolio.tsv'), 'w') as f:
        f.write('spread\t' + '\t'.join(FIELDS) + '\tkept\n')
        for r in recs:
            f.write(f"{r['spread']}\t" + '\t'.join(r.get(k, '') for k in FIELDS) + f"\t{'kept' if r is best else ''}\n")
        f.write(f"# {tag}: {len(recs)} runs in {wall:.0f} s wall ({jobs} at a time after the first); kept "
                + (f"{desc(best)}: overflow {best['of']}, max {best['max']}, wirelength {best['wl']}" if best
                   else 'nothing (no run with status=OK)') + '\n')
    if best is None:
        log(f'{tag}: no run ended with status=OK')
        return None, recs, wall
    log(f"{tag}: kept {desc(best)}: overflow {best['of']} (max {best['max']}), wirelength {best['wl']}; "
        f"{len(recs)} runs, {wall:.0f} s wall; overflow by spread: "
        + ', '.join(f"{r['spread']}: {r.get('of', '?')}" for r in recs))
    if out:
        src = os.path.join(work, best['name'] + '.route.gz')
        if out.endswith('.gz'):
            shutil.copyfile(src, out)
        else:
            with gzip.open(src, 'rb') as a, open(out, 'wb') as b:
                shutil.copyfileobj(a, b)
    return best, recs, wall


def selftest():
    ok = True

    def check(cond, what):
        nonlocal ok
        print(('  ok   ' if cond else '  FAIL ') + what)
        ok = ok and cond

    # the selection rule, with made-up summaries: overflow first, then max overflow, then wirelength; status=OK only
    lines = ['a_sp64 status=OK of=30 max=2 wl=100 eval_of=30 eval_max=2 eval_wl=100 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp56 status=OK of=22 max=4 wl=300 eval_of=22 eval_max=4 eval_wl=300 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp80 status=OK of=22 max=2 wl=250 eval_of=22 eval_max=2 eval_wl=250 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp68 status=OK of=22 max=2 wl=200 eval_of=22 eval_max=2 eval_wl=200 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp60 status=DISAGREE of=10 max=2 wl=50 eval_of=12 eval_max=2 eval_wl=50 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp72 status=ILLEGAL of=0 max=0 wl=10 eval_of=0 eval_max=0 eval_wl=10 2d=1 real_s=1 cpu_s=1 rss_mb=1']
    recs = [parse_summary(l) for l in lines]
    b = best_of(recs)
    check(b is not None and b['name'] == 'a_sp68', 'selection: overflow, then max overflow, then wirelength, among '
          'status=OK only (a lower-overflow run that failed its checks is never kept)')
    check(best_of(recs[4:]) is None, 'selection: nothing kept when no run passed its checks')
    # end to end on two small synthetic designs (the router's own short test settings)
    router = './pd39route'
    for cand in sorted((f for f in os.listdir(GR) if re.fullmatch(r'pd39route(\.p\d+\w*)?', f)), reverse=True):
        if os.access(os.path.join(GR, cand), os.X_OK):
            router = './' + cand  # the newest build present
            break
    short = ['VROUTE_FAST_ROUNDS=6', 'VROUTE_SLOW_ROUNDS=30', 'PD5ROUTE_REGION_ROUNDS=40', 'PD4ROUTE_REFINE_ITERS=6']
    with tempfile.TemporaryDirectory(prefix='reorder_portfolio_') as tmp:
        if ' ' in tmp:
            print('  skip end-to-end: the temporary folder has a space in its path')
            return ok
        for name, args in (('residue', (60, 60, 4, 2200, 11)), ('light', (60, 60, 4, 1500, 11))):
            gr = os.path.join(tmp, name + '.gr')
            with open(gr, 'w') as f:
                subprocess.run([sys.executable, os.path.join(GR, '..', 'perf', 'gen_synth.py')] + [str(a) for a in args],
                               stdout=f, check=True)
            work = os.path.join(tmp, name)
            out = os.path.join(tmp, name + '.best.route')
            best, recs, _ = portfolio(gr, work, out=out, spreads='64,56,80', jobs=3, router=router, sets=short,
                                      log=lambda s: print('    ' + s), noslow_first=False)
            oks = [r for r in recs if r.get('status') == 'OK']
            if name == 'residue':
                check(len(recs) == 3 and len(oks) == 3, f'residue design: three runs, all status=OK ({len(oks)} of {len(recs)})')
                check(best is not None and key(best) == min(key(r) for r in oks),
                      'residue design: the kept run is the best by (overflow, max, wirelength): '
                      + ', '.join(f"{r['spread']}: {r['of']}" for r in recs))
                kept = os.path.join(work, best['name'] + '.route.gz') if best else ''
                check(bool(best) and os.path.exists(out) and gzip.open(kept, 'rb').read() == open(out, 'rb').read(),
                      'residue design: --out is the kept run\'s route')
                tsv = open(os.path.join(work, 'portfolio.tsv')).read()
                rows = [l.split('\t') for l in tsv.splitlines()[1:] if not l.startswith('#')]
                check(len(rows) == 3 and sum(r[-1] == 'kept' for r in rows) == 1,
                      'residue design: portfolio.tsv lists every run and marks one')
            else:
                check(len(recs) == 1 and best is not None and int(best['of']) == 0,
                      f"light design: zero overflow at the first spread, so one run only ({len(recs)} runs, overflow "
                      f"{best['of'] if best else '?'})")
        # step 0 (Part 249, the default): the no-slow-tier run alone where it reaches zero, else it competes with the spreads
        for name in ('light', 'residue'):
            gr = os.path.join(tmp, name + '.gr')
            work = os.path.join(tmp, name + '_ns')
            best, recs, _ = portfolio(gr, work, spreads='64,56,80', jobs=3, router=router, sets=short,
                                      log=lambda s: print('    ' + s), noslow_first=True)
            ns = [r for r in recs if r['spread'] == 'noslow']
            check(len(ns) == 1 and recs[0] is ns[0], f'{name} design, --noslow-first: the no-slow-tier run comes first')
            if ns and ns[0].get('status') == 'OK' and int(ns[0]['of']) == 0:
                check(len(recs) == 1 and best is ns[0], f'{name} design, --noslow-first: zero without the slow tier, '
                      f'so one run only ({len(recs)} runs)')
            else:
                oks = [r for r in recs if r.get('status') == 'OK']
                check(len(recs) == 4 and best is not None and key(best) == min(key(r) for r in oks),
                      f'{name} design, --noslow-first: above zero ({ns[0].get("of") if ns else "?"}), so the three '
                      f'spreads follow and the best of all four is kept: ' + ', '.join(f"{r['spread']}: {r['of']}" for r in recs))
            if name == 'light':
                check(bool(ns) and ns[0].get('status') == 'OK' and int(ns[0]['of']) == 0,
                      'light design, --noslow-first: zero without the slow tier')
            tsv = open(os.path.join(work, 'portfolio.tsv')).read()
            check('noslow\t' in tsv, f'{name} design, --noslow-first: portfolio.tsv lists the no-slow-tier run')
    return ok


def main():
    if '--selftest' in sys.argv:
        good = selftest()
        print('SELF TEST PASS' if good else 'SELF TEST FAIL')
        raise SystemExit(0 if good else 1)
    import flowcheck  # Part 216 (the user, 2026-11-24): every option and input checked first, every problem reported

    class Parser(argparse.ArgumentParser):
        def error(self, message):  # collected below, with every other problem, instead of ending at the first
            raise ValueError(message)
    ap = Parser(description=__doc__.split('\n\n')[0], allow_abbrev=False)  # an abbreviation is not an option
    ap.add_argument('design', help='the ISPD 2008 design (.gr)')
    ap.add_argument('work', help='folder for the runs, their checks and portfolio.tsv (no spaces)')
    ap.add_argument('--out', help='write the kept route here (.gz: compressed)')
    ap.add_argument('--spreads', default=DEFAULT_SPREADS,
                    help='slow-tier spreads to try, first one alone (default %(default)s)')
    ap.add_argument('--jobs', type=int, default=2, help='runs at once after the first, 1-3 (default %(default)s)')
    ap.add_argument('--router', default='./pd39route', help='router binary (default %(default)s)')
    ap.add_argument('--settings', nargs='+', default=DEFAULT_SETTINGS,
                    help='settings files as @name.env (default: %(default)s)')
    ap.add_argument('--set', nargs='+', default=[], dest='sets', help='extra VAR=value pairs, applied last')
    ap.add_argument('--noslow-first', action=argparse.BooleanOptionalAction, default=True,
                    help='route once without the slow tier first; stop there at zero overflow, else it competes with the '
                         'reorderings (Part 249; the default -- --no-noslow-first runs the reorderings alone)')
    p = flowcheck.Problems('reorder_portfolio.py')
    try:
        a, unknown = ap.parse_known_args()
    except ValueError as e:
        p.add(str(e))
        p.stop_if_any(ap.format_usage())
    for u in unknown:
        p.add(f'unknown option {u}' if u.startswith('-') else f'unexpected argument {u}')
    p.need_file(a.design, 'DESIGN.gr')
    p.need_workdir(a.work, 'WORK_DIR')
    if a.out:
        p.need_output(a.out, '--out')
    try:
        if not all(int(x) >= 0 for x in a.spreads.split(',')) or not a.spreads.split(','):
            raise ValueError
    except ValueError:
        p.add(f"--spreads takes tile sides >= 0, e.g. {DEFAULT_SPREADS} (got '{a.spreads}')")
    if not 1 <= a.jobs <= 3:
        p.add(f'--jobs takes 1 to 3 (the machine-wide cap; got {a.jobs})')
    router = a.router if os.path.isabs(a.router) else os.path.join(GR, a.router)
    env = {}
    for item in a.settings + a.sets:
        if item.startswith('@'):
            f = os.path.join(GR, item[1:])
            if p.need_file(f, 'the settings file'):
                for line in open(f):
                    line = line.rstrip('\n')
                    if line and not line.startswith('#') and '=' in line:
                        k, v = line.split('=', 1)
                        env[k] = v
        elif '=' in item and item.split('=', 1)[0]:
            k, v = item.split('=', 1)
            env[k] = v
        else:
            p.add(f"a setting must be @file or NAME=value (got '{item}')")
    if p.need_exe(router, 'the router'):  # the router lists what it would refuse under these settings
        r = subprocess.run([router, '--settings'], env={**os.environ, **env}, capture_output=True, text=True)
        for line in r.stdout.splitlines():
            if line.startswith('problem: '):
                p.add('the router refuses its settings: ' + line[len('problem: '):])
    p.stop_if_any(ap.format_usage())

    def log(s):
        print(f'{time.strftime("%Y-%m-%d %H:%M:%S")} {s}', flush=True)

    best, _, _ = portfolio(a.design, os.path.abspath(a.work), out=a.out, spreads=a.spreads, jobs=a.jobs, router=a.router,
                           settings=a.settings, sets=a.sets, log=log, noslow_first=a.noslow_first)
    raise SystemExit(0 if best else 1)


if __name__ == '__main__':
    main()
