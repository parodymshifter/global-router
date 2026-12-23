#!/usr/bin/env python3
"""reorder_portfolio.py -- ISPD 2008: several reorderings of the slow tier under the two-ended search, the best kept
(HISTORY_COST_SWEEP.md Part 202).

  python3 gr/reorder_portfolio.py DESIGN.gr [DESIGN.gr ...] WORK_DIR [--out BEST.route] [--spreads 64,56,80,68,60,72]
      [--jobs 2] [--router ./pd39route] [--set VAR=value ...] [--settings @standard.env @fast08.env @speed08.env]
      [--no-noslow-first] | --selftest

Several designs (Part 255) share one queue of --jobs router slots: each goes in WORK_DIR/<design>/, its kept route in
WORK_DIR/<design>.best.route.gz, and WORK_DIR/suite.tsv has one line per design (--out is for one design only). Every
design's no-slow-tier run is started before any first spread and every first spread before any reordering, so a design
that ends at zero never waits behind another's reorderings; within a stage the design with the longest runs so far goes
first. One design runs exactly as before. See schedule().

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

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import settings_env  # Part 258: one loader, clean and sealed environments

GR = os.path.dirname(os.path.abspath(__file__))
DEFAULT_SPREADS = '64,56,80,68,60,72'
DEFAULT_SETTINGS = ['@standard.env', '@fast08.env', '@speed08.env']
SEARCH = ['PD39ROUTE_SEARCH_BIDIR=2', 'PD39ROUTE_REGION_COST_REROUTES=1600000']
NOSLOW = 'VROUTE_SLOW_ROUNDS=0'  # Part 248: the pattern stage straight into the late stages
FIELDS = 'status', 'of', 'max', 'wl', 'eval_of', 'eval_max', 'eval_wl', '2d', 'real_s', 'cpu_s', 'rss_mb'


def parse_summary(line):
    """One line of a run summary as a dictionary: the name and its key=value words."""
    f = line.split()
    rec = {'name': f[0]}
    for kv in f[1:]:
        if '=' in kv:
            k, v = kv.split('=', 1)
            rec[k] = v
    return rec


def key(rec):
    """The contest's order: total overflow, max overflow, scored wirelength."""
    return int(rec['of']), int(rec['max']), int(rec['wl'])


def best_of(recs):
    """The best of the runs whose checks passed, or None."""
    ok = [r for r in recs if r.get('status') == 'OK']
    return min(ok, key=key) if ok else None


OWN = 'PD38ROUTE_SLOW_SPREAD', 'VROUTE_SLOW_ROUNDS'  # Part 257: set per run by the portfolio itself


def setting_layers(settings, sets, extra):
    """Part 257: one run's settings in the order its job line applies them (run_batch.sh exports left to right, the
    last value wins): the settings files, the driver's search pair (SEARCH), the run's own (extra), then --set.
    Returns (final {VAR: value}, [(VAR, replaced value, its source, final value, final source)]) -- every value a later
    layer replaces with a different one, so the log can say it is ignored."""
    # Part 258: through gr/settings_env.py -- the files' own redefinitions must be marked `override` (else Clash), and
    # the layers after them are explicit
    def pairs(xs):
        """NAME=value words as (name, value) pairs."""
        return [tuple(x.split('=', 1)) for x in xs]
    final, _, replaced = settings_env.resolve(
        [x for x in settings if x.startswith('@')] + [('a job line setting', pairs([x for x in settings if not x.startswith('@')]))],
        explicit=[('the driver (two-ended search, Part 202)', pairs(SEARCH)), ('this run', pairs(extra)),
                  ('--set', pairs(sets))])
    def label(where):  # a settings file's 'fast08.env:31' reads as '@fast08.env', as on the job line
        """How the log names the place a setting came from."""
        m = re.match(r'^(.+\.env):\d+$', where)
        return '@' + m.group(1) if m else where
    return final, [(k, old, label(osrc), new, label(nsrc)) for k, old, osrc, new, nsrc in replaced]


def ignored_settings_log(settings, sets, spreads, noslow_first, log):
    """Part 257: log every setting a job line replaces (so it is ignored), for the no-slow-tier run and the spread runs."""
    runs = ([('the run without the slow tier', [NOSLOW])] if noslow_first else []) + \
           [('every spread run', ['PD38ROUTE_SLOW_SPREAD=<its spread>'])]  # a placeholder: replaced even if equal
    for what, extra in runs:
        _, replaced = setting_layers(settings, sets, extra)
        for k, old, where, new, by in replaced:
            if k == 'PD38ROUTE_SLOW_SPREAD' and by == 'this run':
                new = f"its own spread ({','.join(spreads)})"
            log(f'ignored in {what}: {k}={old} from {where} (replaced by {new} from {by})')
        if extra == [NOSLOW]:
            log(f'ignored in {what}: PD38ROUTE_SLOW_SPREAD and the other slow-tier settings (there is no slow tier)')


def variants(spreads):
    """(label, extra settings) for each spread."""
    return [(f'sp{sp}', [f'PD38ROUTE_SLOW_SPREAD={sp}']) for sp in spreads]


def run_batch(work, tag, bench, router, settings, sets, runs, jobs, part):
    """Runs a set of variants through run_batch.sh; returns their summaries."""
    jobfile = os.path.join(work, f'{tag}.{part}.jobs')
    with open(jobfile, 'w') as f:
        f.writelines(' '.join([f'{tag}_{label}', bench, router] + settings + SEARCH + extra + sets) + '\n' for label, extra in runs)
    env = dict(os.environ, MAX_JOBS=str(jobs))
    with open(os.path.join(work, f'{tag}.{part}.log'), 'w') as log:
        subprocess.run([os.path.join(GR, 'run_batch.sh'), jobfile, work], cwd=GR, env=env, stdout=log,
                       stderr=subprocess.STDOUT, check=True)
    recs = []
    labels = {f'{tag}_{label}': label for label, _ in runs}
    for line in open(jobfile + '.summary'):
        r = parse_summary(line)
        if r['name'] in labels:
            r['spread'] = labels[r['name']].removeprefix('sp')
            recs.append(r)
    return recs


class Design:
    """One design's portfolio as a sequence of stages, so several designs can share one queue of router slots:
    stage 0 the no-slow-tier run, stage 1 the first spread, stage 2 the other spreads. Each stage starts only when the
    one before it ended above zero (or failed its checks), exactly as the single-design flow always did."""

    def __init__(self, design, work, spreads, router, settings, sets, noslow_first, log, out=None, index=0):
        """Sets the design up, its runs not yet started."""
        if ' ' in work:
            raise SystemExit('reorder_portfolio.py: WORK_DIR must not contain a space: ' + work)
        os.makedirs(work, exist_ok=True)
        self.spreads = [int(x) for x in str(spreads).split(',') if x]
        if not self.spreads:
            raise SystemExit('reorder_portfolio.py: no spreads given')
        self.tag = re.sub(r'[^A-Za-z0-9]+', '_', os.path.basename(design).split('.')[0])
        self.bench = os.path.abspath(design)
        if ' ' in self.bench:
            link = os.path.join(work, os.path.basename(design))
            if os.path.lexists(link):
                os.remove(link)
            os.symlink(self.bench, link)
            self.bench = link
        self.work, self.router, self.settings, self.sets = work, router, settings or DEFAULT_SETTINGS, sets or []
        self.log, self.out, self.index = log, out, index
        self.recs, self.running, self.t0, self.result = [], 0, None, None
        if noslow_first:
            log(f'{self.tag}: without the slow tier first')
            self.ready = [(0, 'noslow', [NOSLOW])]
        else:
            self.ready = []
            self.start_first()

    def start_first(self):
        """Makes the first spread the next run."""
        self.log(f'{self.tag}: spread {self.spreads[0]} first')
        self.ready = [(1,) + v for v in variants(self.spreads[:1])]

    def estimate(self):
        """The longest run this design has made so far (s), or 0: what its next run is likely to cost."""
        return max([float(r.get('real_s') or 0) for r in self.recs] + [0])

    def run(self, item, jobs):
        """Makes one run of this design."""
        _, label, extra = item
        return run_batch(self.work, self.tag, self.bench, self.router, self.settings, self.sets, [(label, extra)], jobs,
                         label)

    def ended(self, item, recs):
        """A run ended: keep its summary and decide what this design runs next."""
        stage, label, _ = item
        for r in recs:
            r.setdefault('spread', label.removeprefix('sp'))
        self.recs += recs
        rec = recs[0] if recs else None
        what = 'without the slow tier' if label == 'noslow' else f'at spread {label[2:]}'
        zero = bool(rec) and rec.get('status') == 'OK' and int(rec['of']) == 0
        if stage == 0:
            check_two_ended(self.work, self.tag, 'noslow', self.router, self.sets)
            if zero:
                self.log(f"{self.tag}: zero overflow {what} ({float(rec['real_s']):.0f} s): no further runs")
            else:
                self.log(f"{self.tag}: {what} ended {rec.get('status') if rec else 'without a summary'} at overflow "
                         f"{rec.get('of') if rec else '?'}; the reorderings follow")
                self.start_first()
        elif stage == 1:
            check_two_ended(self.work, self.tag, label, self.router, self.sets)
            if zero:
                self.log(f"{self.tag}: zero overflow {what} ({float(rec['real_s']):.0f} s): no further runs")
            elif len(self.spreads) > 1:
                self.log(f"{self.tag}: {what} ended {rec.get('status') if rec else 'without a summary'} at overflow "
                         f"{rec.get('of') if rec else '?'}; routing spreads {self.spreads[1:]}")
                self.ready = [(2,) + v for v in variants(self.spreads[1:])]

    def done(self):
        """Whether nothing is waiting or running."""
        return not self.ready and not self.running


def launch(ex, runner, designs, jobs, running, order, stagger):
    """Starts the next runs until `jobs` are running or none is ready, noting each in `running` and `order`."""
    while len(running) < jobs:
        cand = [(d, it) for d in designs for it in d.ready]
        if not cand:
            break
        d, it = min(cand, key=lambda c: (c[1][0], -c[0].estimate(), c[0].index))
        d.ready.remove(it)
        d.running += 1
        if d.t0 is None:
            d.t0 = time.time()
        if running and stagger:
            time.sleep(stagger)
        order.append((d.tag, it[1]))
        running[ex.submit(runner, d, it, jobs)] = d, it


def collect(running, f, jobs):
    """Takes a finished run off `running`; ends its design's portfolio if it was the last."""
    d, it = running.pop(f)
    d.running -= 1
    d.ended(it, f.result())
    if d.done():
        d.result = finish(d.work, d.tag, d.recs, d.t0, jobs, d.out, d.log)


def schedule(designs, jobs, log=print, runner=None, stagger=6.0):
    """Run every design's portfolio through one queue of `jobs` router slots (Part 255).

    Part 249 ran three designs' portfolios side by side, each feeding its own run_batch.sh; the machine-wide cap then let
    whichever batch polled first take a free slot, and newblue7's five reorderings held all three slots for ~3 h while
    bigblue3 and bigblue2 waited (11888 / 5996 s of wall time for ~200 s of routing). Here one queue decides. The next
    run is chosen by stage first -- every design's no-slow-tier run before any first spread, every first spread before
    any reordering -- so a design that will end at zero never waits behind another design's reorderings. Within a stage
    the design whose runs have taken longest so far goes first (longest job first, which shortens the whole run), then the
    order the designs were given in. Routes do not depend on the order or on how many run at once (each run is its own
    router process); only wall time does. runner(design, item, jobs) -> summaries replaces the router for the self-test;
    stagger (s) spaces launches so run_batch.sh's machine-wide count sees each new router before the next starts."""
    from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
    jobs = max(1, min(3, jobs))
    runner = runner or (lambda d, item, j: d.run(item, j))
    running = {}
    order = []  # (design tag, label) in launch order, for the self-test
    with ThreadPoolExecutor(jobs) as ex:
        launch(ex, runner, designs, jobs, running, order, stagger)
        while running:
            finished, _ = wait(running, return_when=FIRST_COMPLETED)
            for f in finished:
                collect(running, f, jobs)
            launch(ex, runner, designs, jobs, running, order, stagger)
    return order


def portfolio(design, work, out=None, spreads=DEFAULT_SPREADS, jobs=2, router='./pd39route', settings=None, sets=None,
              log=print, noslow_first=True):
    """One design: the same runs, in the same order, as before Part 255 (one stage at a time, the last --jobs wide)."""
    d = Design(design, work, spreads, router, settings, sets, noslow_first, log, out)
    schedule([d], jobs, log)
    return d.result


def suite(design_list, work, jobs=3, spreads=DEFAULT_SPREADS, router='./pd39route', settings=None, sets=None, log=print,
          noslow_first=True):
    """Several designs through one queue (Part 255): each in WORK/<design>/, its kept route in WORK/<design>.best.route.gz,
    one line per design in WORK/suite.tsv."""
    os.makedirs(work, exist_ok=True)
    designs = []
    for i, g in enumerate(design_list):
        tag = re.sub(r'[^A-Za-z0-9]+', '_', os.path.basename(g).split('.')[0])
        designs.append(Design(g, os.path.join(work, tag), spreads, router, settings, sets, noslow_first, log,
                              os.path.join(work, tag + '.best.route.gz'), i))
    tags = [d.tag for d in designs]
    if len(set(tags)) != len(tags):
        raise SystemExit('reorder_portfolio.py: two designs share a name: ' + ', '.join(sorted(tags)))
    t0 = time.time()
    schedule(designs, jobs, log)
    with open(os.path.join(work, 'suite.tsv'), 'w') as f:
        f.write('design\truns\twall_s\tkept\tof\tmax\twl\n')
        for d in designs:
            best, recs, wall = d.result
            f.write(f"{d.tag}\t{len(recs)}\t{wall:.0f}\t" + (f"{desc(best)}\t{best['of']}\t{best['max']}\t{best['wl']}"
                                                              if best else 'nothing\t\t\t') + '\n')
        f.write(f'# {len(designs)} designs in {time.time() - t0:.0f} s wall, {jobs} runs at a time\n')
    return [d.result for d in designs]


def desc(r):
    """How the log names a run."""
    return 'no slow tier' if r['spread'] == 'noslow' else f"spread {r['spread']}"


def check_two_ended(work, tag, label, router, sets):
    """The router must be a build that has the two-ended search: an older one ignores the setting without a word."""
    err = os.path.join(work, f'{tag}_{label}.stderr')
    if any(x.startswith('PD39ROUTE_SEARCH_BIDIR=') and not x.endswith('=0') for x in SEARCH + sets) and not (
            os.path.exists(err) and re.search(r'^two-ended search: \d+ searches', open(err, errors='replace').read(), re.MULTILINE)):
        raise SystemExit(f'reorder_portfolio.py: {router} did not search from both ends (no "two-ended search:" line in '
                         f'{err}): pass --router a build with PD39ROUTE_SEARCH_BIDIR')


def finish(work, tag, recs, t0, jobs, out, log):
    """Writes portfolio.tsv and copies the best route out."""
    wall = time.time() - t0
    best = best_of(recs)
    with open(os.path.join(work, 'portfolio.tsv'), 'w') as f:
        f.write('spread\t' + '\t'.join(FIELDS) + '\tkept\n')
        f.writelines(f"{r['spread']}\t" + '\t'.join(r.get(k, '') for k in FIELDS) + f"\t{'kept' if r is best else ''}\n" for r in recs)
        f.write(f"# {tag}: {len(recs)} runs in {wall:.0f} s wall ({jobs} at a time after the first); kept "
                + (f"{desc(best)}: overflow {best['of']}, max {best['max']}, wirelength {best['wl']}" if best
                   else 'nothing (no run with status=OK)') + '\n')
    if best is None:
        log(f'{tag}: no run ended with status=OK')
        return None, recs, wall
    log(f"{tag}: kept {desc(best)}: overflow {best['of']} (max {best['max']}), wirelength {best['wl']}; "
        f"{len(recs)} runs, {wall:.0f} s wall; overflow by spread: "
        + ', '.join(f"{r['spread']}: {r.get('of', '?')}" for r in recs))
    slog = os.path.join(work, best['name'] + '.settings.log')  # 2026-12-13: the kept run's build and configuration
    rec = [x for x in open(slog, errors='replace').read().splitlines() if x.startswith('record:')] \
        if os.path.exists(slog) else []
    log(f"{tag}: kept run's " + (rec[-1] if rec else f'record: MISSING (no record line in {slog})'))
    if out:
        src = os.path.join(work, best['name'] + '.route.gz')
        if out.endswith('.gz'):
            shutil.copyfile(src, out)
        else:
            with gzip.open(src, 'rb') as a, open(out, 'wb') as b:
                shutil.copyfileobj(a, b)
    return best, recs, wall


class Checker:
    """Counts the self test's checks and prints each as ok or FAIL."""

    def __init__(self):
        """Starts with no failure."""
        self.ok = True

    def check(self, cond, what):
        """Prints one check's result and remembers a failure."""
        print(('  ok   ' if cond else '  FAIL ') + what)
        self.ok = self.ok and cond


def made_up_summaries():
    """The parsed summary lines the selection rule is tried on: overflow first, then max overflow, then wirelength."""
    lines = ['a_sp64 status=OK of=30 max=2 wl=100 eval_of=30 eval_max=2 eval_wl=100 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp56 status=OK of=22 max=4 wl=300 eval_of=22 eval_max=4 eval_wl=300 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp80 status=OK of=22 max=2 wl=250 eval_of=22 eval_max=2 eval_wl=250 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp68 status=OK of=22 max=2 wl=200 eval_of=22 eval_max=2 eval_wl=200 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp60 status=DISAGREE of=10 max=2 wl=50 eval_of=12 eval_max=2 eval_wl=50 2d=1 real_s=1 cpu_s=1 rss_mb=1',
             'a_sp72 status=ILLEGAL of=0 max=0 wl=10 eval_of=0 eval_max=0 eval_wl=10 2d=1 real_s=1 cpu_s=1 rss_mb=1']
    return [parse_summary(ln) for ln in lines]


def check_layers(c):
    """The job line's layers: a value a later layer replaces is reported, so it can be logged as ignored (Part 257)."""
    # Part 257: the job line's layers -- a value a later layer replaces is reported (so it can be logged as ignored)
    fin, rep_ = setting_layers(['@standard.env', '@fast08.env', '@speed08.env'], [], ['PD38ROUTE_SLOW_SPREAD=56'])
    c.check(fin['PD38ROUTE_SLOW_SPREAD'] == '56' and ('PD38ROUTE_SLOW_SPREAD', '64', '@fast08.env', '56', 'this run')
          in rep_, "layers: fast08.env's spread is replaced by the run's own, and reported")
    fin, rep_ = setting_layers(['@standard.env'], ['PD39ROUTE_SEARCH_BIDIR=0'], [NOSLOW])
    c.check(fin['PD39ROUTE_SEARCH_BIDIR'] == '0' and fin['VROUTE_SLOW_ROUNDS'] == '0' and
          ('VROUTE_SLOW_ROUNDS', '150', '@standard.env', '0', 'this run') in rep_ and
          ('PD39ROUTE_SEARCH_BIDIR', '2', 'the driver (two-ended search, Part 202)', '0', '--set') in rep_,
          'layers: --set wins over the driver; the run without the slow tier replaces the rounds, reported')
    tmp_env = os.path.join(GR, '.selftest_bidir0.env')
    try:  # a settings file asking for the one-ended search is overridden by the driver's pair: reported
        open(tmp_env, 'w').write('PD39ROUTE_SEARCH_BIDIR=0\n')
        fin, rep_ = setting_layers(['@standard.env', '@.selftest_bidir0.env'], [], [])
        c.check(fin['PD39ROUTE_SEARCH_BIDIR'] == '2' and ('PD39ROUTE_SEARCH_BIDIR', '0', '@.selftest_bidir0.env', '2',
              'the driver (two-ended search, Part 202)') in rep_, "layers: a settings file's BIDIR=0 is replaced, "
              'and reported as ignored')
    finally:
        os.remove(tmp_env)


def check_ignored_log_and_command_line(c):
    """The ignored-settings log names both; the command line refuses a repeated spread and a per-run --set."""
    msgs = []
    ignored_settings_log(['@standard.env', '@fast08.env'], [], ['64'], True, msgs.append)
    c.check(any('PD38ROUTE_SLOW_SPREAD=64 from @fast08.env' in m and 'its own spread' in m for m in msgs) and
          any('there is no slow tier' in m for m in msgs), 'the ignored-settings log names both')
    r = subprocess.run([sys.executable, os.path.abspath(__file__), '/nonexistent/x.gr', tempfile.gettempdir(),
                        '--spreads', '64,56,64', '--set', 'PD38ROUTE_SLOW_SPREAD=64', 'VROUTE_SLOW_ROUNDS=0'],
                       capture_output=True, text=True)
    c.check(r.returncode != 0 and '--spreads repeats 64' in r.stderr + r.stdout and
          '--set PD38ROUTE_SLOW_SPREAD=64' in r.stderr + r.stdout and '--set VROUTE_SLOW_ROUNDS=0' in r.stderr + r.stdout,
          'the command line: a repeated spread and --set of a per-run setting are refused before any run')


def check_selection(c, recs):
    """The selection rule, with made-up summaries: status=OK only, overflow first."""
    b = best_of(recs)
    c.check(b is not None and b['name'] == 'a_sp68', 'selection: overflow, then max overflow, then wirelength, among '
          'status=OK only (a lower-overflow run that failed its checks is never kept)')
    c.check(best_of(recs[4:]) is None, 'selection: nothing kept when no run passed its checks')


def check_queue(c):
    """The shared queue (Part 255), with a stand-in for the router: each run's outcome and time are given per design."""
    outcome = {'zeroA': {'noslow': (0, 300)}, 'resB': {'noslow': (40, 100), 'sp64': (30, 150), 'sp56': (20, 160),
                                                         'sp80': (25, 170)},
               'zeroC': {'noslow': (0, 50)}, 'resD': {'noslow': (90, 900), 'sp64': (60, 1500), 'sp56': (50, 1400),
                                                        'sp80': (70, 1600)}}

    def fake(d, item, jobs):
        """Stands in for a run: returns the scripted overflow and time."""
        of, t = outcome[d.tag][item[1]]
        return [parse_summary(f'{d.tag}_{item[1]} status=OK of={of} max=2 wl={1000 + of} eval_of={of} eval_max=2 '
                              f'eval_wl={1000 + of} 2d=1 real_s={t} cpu_s={t} rss_mb=1')]
    with tempfile.TemporaryDirectory(prefix='reorder_queue_') as tmp:
        designs = [Design(os.path.join(tmp, f'{n}.x.gr'), os.path.join(tmp, n), '64,56,80', './pd39route', None, None,
                          True, lambda s: None, None, i) for i, n in enumerate(['zeroA', 'resB', 'zeroC', 'resD'])]
        real_check = globals()['check_two_ended']
        globals()['check_two_ended'] = lambda *a: None  # the stand-in leaves no router stderr to check
        try:
            order = schedule(designs, 1, runner=fake, stagger=0)
        finally:
            globals()['check_two_ended'] = real_check
        want = [('zeroA', 'noslow'), ('resB', 'noslow'), ('zeroC', 'noslow'), ('resD', 'noslow'),  # stage 0, given order
                ('resD', 'sp64'), ('resB', 'sp64'),                                                # stage 1, longest first
                ('resD', 'sp56'), ('resD', 'sp80'), ('resB', 'sp56'), ('resB', 'sp80')]            # stage 2, longest first
        c.check(order == want, 'queue: every no-slow-tier run first, then first spreads, then reorderings, longest design '
              'first within a stage: ' + ' '.join(f'{t}/{ln}' for t, ln in order))
        kept = {d.tag: (desc(d.result[0]), len(d.result[1])) for d in designs}
        c.check(kept == {'zeroA': ('no slow tier', 1), 'zeroC': ('no slow tier', 1), 'resB': ('spread 56', 4),
                       'resD': ('spread 56', 4)}, f'queue: each design keeps its own best, zero designs run once: {kept}')
        c.check(all(os.path.exists(os.path.join(d.work, 'portfolio.tsv')) for d in designs),
              'queue: every design writes its own portfolio.tsv')


def newest_router():
    """The newest pd39route build present, as ./name."""
    router = './pd39route'
    for cand in sorted((f for f in os.listdir(GR) if re.fullmatch(r'pd39route(\.p\d+\w*)?', f)), reverse=True):
        if os.access(os.path.join(GR, cand), os.X_OK):
            router = './' + cand  # the newest build present
            break
    return router


def check_spread_runs(c, tmp, router, short):
    """End to end on two small synthetic designs (the router's own short test settings): one with residue, one light."""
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
            check_residue_run(c, work, out, best, recs, oks)
        else:
            c.check(len(recs) == 1 and best is not None and int(best['of']) == 0,
                    f"light design: zero overflow at the first spread, so one run only ({len(recs)} runs, overflow "
                    f"{best['of'] if best else '?'})")


def check_residue_run(c, work, out, best, recs, oks):
    """The residue design: three runs, the best kept, --out written, portfolio.tsv complete."""
    c.check(len(recs) == 3 and len(oks) == 3, f'residue design: three runs, all status=OK ({len(oks)} of {len(recs)})')
    c.check(best is not None and key(best) == min(key(r) for r in oks),
            'residue design: the kept run is the best by (overflow, max, wirelength): '
            + ', '.join(f"{r['spread']}: {r['of']}" for r in recs))
    kept = os.path.join(work, best['name'] + '.route.gz') if best else ''
    c.check(bool(best) and os.path.exists(out) and gzip.open(kept, 'rb').read() == open(out, 'rb').read(),
            'residue design: --out is the kept run\'s route')
    tsv = open(os.path.join(work, 'portfolio.tsv')).read()
    rows = [ln.split('\t') for ln in tsv.splitlines()[1:] if not ln.startswith('#')]
    c.check(len(rows) == 3 and sum(r[-1] == 'kept' for r in rows) == 1,
            'residue design: portfolio.tsv lists every run and marks one')


def check_noslow_first(c, tmp, router, short):
    """Step 0 (Part 249, the default): the no-slow-tier run alone where it reaches zero, else it competes with the spreads."""
    for name in ('light', 'residue'):
        gr = os.path.join(tmp, name + '.gr')
        work = os.path.join(tmp, name + '_ns')
        best, recs, _ = portfolio(gr, work, spreads='64,56,80', jobs=3, router=router, sets=short,
                                  log=lambda s: print('    ' + s), noslow_first=True)
        ns = [r for r in recs if r['spread'] == 'noslow']
        c.check(len(ns) == 1 and recs[0] is ns[0], f'{name} design, --noslow-first: the no-slow-tier run comes first')
        if ns and ns[0].get('status') == 'OK' and int(ns[0]['of']) == 0:
            c.check(len(recs) == 1 and best is ns[0], f'{name} design, --noslow-first: zero without the slow tier, '
                    f'so one run only ({len(recs)} runs)')
        else:
            oks = [r for r in recs if r.get('status') == 'OK']
            c.check(len(recs) == 4 and best is not None and key(best) == min(key(r) for r in oks),
                    f'{name} design, --noslow-first: above zero ({ns[0].get("of") if ns else "?"}), so the three '
                    f'spreads follow and the best of all four is kept: ' + ', '.join(f"{r['spread']}: {r['of']}" for r in recs))
        if name == 'light':
            c.check(bool(ns) and ns[0].get('status') == 'OK' and int(ns[0]['of']) == 0,
                    'light design, --noslow-first: zero without the slow tier')
        tsv = open(os.path.join(work, 'portfolio.tsv')).read()
        c.check('noslow\t' in tsv, f'{name} design, --noslow-first: portfolio.tsv lists the no-slow-tier run')


def selftest():
    """Runs every check; True when all pass."""
    c = Checker()
    recs = made_up_summaries()
    check_layers(c)
    check_ignored_log_and_command_line(c)
    check_selection(c, recs)
    check_queue(c)
    router = newest_router()
    short = ['VROUTE_FAST_ROUNDS=6', 'VROUTE_SLOW_ROUNDS=30', 'PD5ROUTE_REGION_ROUNDS=40', 'PD4ROUTE_REFINE_ITERS=6']
    with tempfile.TemporaryDirectory(prefix='reorder_portfolio_') as tmp:
        if ' ' in tmp:
            print('  skip end-to-end: the temporary folder has a space in its path')
            return c.ok
        check_spread_runs(c, tmp, router, short)
        check_noslow_first(c, tmp, router, short)
    return c.ok


class Parser(argparse.ArgumentParser):
    """An argument parser that raises instead of exiting, so every problem is collected with the others."""

    def error(self, message):
        """Raises the parser's message instead of exiting."""
        raise ValueError(message)


def build_parser():
    """The command line of the portfolio driver (an abbreviation is not an option)."""
    ap = Parser(description=__doc__.split('\n\n')[0], allow_abbrev=False)
    ap.add_argument('paths', nargs='+', metavar='PATH',
                    help='one or more ISPD 2008 designs (.gr), then the folder for the runs, their checks and portfolio.tsv '
                         '(no spaces); with several designs, one subfolder each and suite.tsv')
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
    return ap


def check_paths(p, a, designs, work):
    """Checks the designs, the work folder and --out."""
    if not designs:
        p.add('give at least one design and then WORK_DIR')
    for g in designs:
        p.need_file(g, 'DESIGN.gr')
    tags = [re.sub(r'[^A-Za-z0-9]+', '_', os.path.basename(g).split('.')[0]) for g in designs]
    if len(set(tags)) != len(tags):
        p.add('two designs share a name: ' + ', '.join(sorted(tags)))
    if ' ' in os.path.abspath(work):
        p.add(f'WORK_DIR must not contain a space (job lines are split on spaces): {work}')
    p.need_workdir(work, 'WORK_DIR')
    if a.out:
        if len(designs) > 1:
            p.add('--out is for one design; with several, each kept route goes in WORK_DIR/<design>.best.route.gz')
        else:
            p.need_output(a.out, '--out')


def check_spreads_and_sets(p, a):
    """Checks --spreads (tile sides, none repeated) and that --set does not replace a setting the portfolio sets per run."""
    try:
        if not all(int(x) >= 0 for x in a.spreads.split(',')) or not a.spreads.split(','):
            raise ValueError
        dup = sorted({x for x in a.spreads.split(',') if a.spreads.split(',').count(x) > 1})
        if dup:  # Part 257: two runs would share one label and one set of output files
            p.add(f"--spreads repeats {','.join(dup)} (each spread is one run; got '{a.spreads}')")
    except ValueError:
        p.add(f"--spreads takes tile sides >= 0, e.g. {DEFAULT_SPREADS} (got '{a.spreads}')")
    for x in a.sets:  # Part 257: --set comes last on every job line, so these would replace every run's own value
        if '=' in x and x.split('=', 1)[0] in OWN:
            p.add(f"--set {x}: the portfolio sets {x.split('=', 1)[0]} per run ("
                  + ('--spreads chooses the spreads' if x.startswith('PD38') else
                     '--no-noslow-first drops the run without the slow tier; the settings files set the rounds')
                  + '); --set would make every run the same')
    if not 1 <= a.jobs <= 3:
        p.add(f'--jobs takes 1 to 3 (the machine-wide cap; got {a.jobs})')


def check_router_and_settings(p, a):
    """Checks the settings files and items, the settings as a run gets them, and what the router says about them."""
    router = a.router if os.path.isabs(a.router) else os.path.join(GR, a.router)
    env = {}
    for item in a.settings + a.sets:
        if item.startswith('@'):
            p.need_file(os.path.join(GR, item[1:]), 'the settings file')
        elif not ('=' in item and item.split('=', 1)[0]):
            p.add(f"a setting must be @file or NAME=value (got '{item}')")
    try:  # Part 258: the settings as a run gets them (every layer; an unmarked redefinition in a file is a problem)
        env, _ = setting_layers(a.settings, a.sets, [])
    except (settings_env.Clash, ValueError) as e:
        p.add(f'the settings: {e}')
    if p.need_exe(router, 'the router'):  # the router lists what it would refuse under these settings
        r = subprocess.run([router, '--settings'], env=settings_env.clean_env(env), capture_output=True, text=True)
        for line in r.stdout.splitlines():
            if line.startswith('problem: '):
                p.add('the router refuses its settings: ' + line[len('problem: '):])


def parse_and_check(ap):
    """Part 216 (the user, 2026-11-24): every option and input checked first, every problem reported together."""
    import flowcheck
    p = flowcheck.Problems('reorder_portfolio.py')
    try:
        a, unknown = ap.parse_known_args()
    except ValueError as e:
        p.add(str(e))
        p.stop_if_any(ap.format_usage())
    for u in unknown:
        p.add(f'unknown option {u}' if u.startswith('-') else f'unexpected argument {u}')
    designs, work = a.paths[:-1], a.paths[-1]
    check_paths(p, a, designs, work)
    check_spreads_and_sets(p, a)
    check_router_and_settings(p, a)
    p.stop_if_any(ap.format_usage())
    return a, designs, work


def main():
    """Checks everything, then runs the portfolio on one design or the suite on several."""
    if '--selftest' in sys.argv:
        good = selftest()
        print('SELF TEST PASS' if good else 'SELF TEST FAIL')
        raise SystemExit(0 if good else 1)
    ap = build_parser()
    a, designs, work = parse_and_check(ap)

    def log(s):
        """Prints a message with the date and time."""
        print(f'{time.strftime("%Y-%m-%d %H:%M:%S")} {s}', flush=True)

    ignored_settings_log(a.settings, a.sets, a.spreads.split(','), a.noslow_first, log)  # Part 257

    if len(designs) == 1:
        best, _, _ = portfolio(designs[0], os.path.abspath(work), out=a.out, spreads=a.spreads, jobs=a.jobs,
                               router=a.router, settings=a.settings, sets=a.sets, log=log, noslow_first=a.noslow_first)
        raise SystemExit(0 if best else 1)
    results = suite(designs, os.path.abspath(work), jobs=a.jobs, spreads=a.spreads, router=a.router, settings=a.settings,
                    sets=a.sets, log=log, noslow_first=a.noslow_first)
    raise SystemExit(0 if all(r[0] for r in results) else 1)


if __name__ == '__main__':
    main()
