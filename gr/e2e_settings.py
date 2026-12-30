#!/usr/bin/env python3
"""e2e_settings.py -- end-to-end checks that each recent setting takes effect in a real run (HISTORY_COST_SWEEP.md
Part 149). Standard library only.

  python3 gr/e2e_settings.py ROUTER [WORKDIR]

Why: a self-test that sets a setting's variable directly cannot catch a setting that main() reads too late, or
reads but never passes on (Part 148: PD39ROUTE_SLOW_PLATEAU was parsed after the slow tier had run; its start-up
message still printed). Each check here runs the router binary itself, with the setting given the way a run
gives it (the environment, after @standard.env @fast08.env loaded line by line as run_batch.sh does -- never
by sourcing them: fast08.env's PD39ROUTE_PORTFOLIO value contains ';'), on a small synthetic design
(perf/gen_synth.py), and looks for evidence that the mechanism acted: a trace line only the mechanism writes
while it runs, or a change in that stage's own trace against the same run without the setting. A start-up
echo never counts. Short round budgets keep the whole check to about a minute.
"""
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import settings_env  # Part 258

HERE = os.path.dirname(os.path.abspath(__file__))
SHORT = {'VROUTE_FAST_ROUNDS': '6', 'VROUTE_SLOW_ROUNDS': '30', 'PD5ROUTE_REGION_ROUNDS': '40',
         'PD4ROUTE_REFINE_ITERS': '6', 'PD12ROUTE_REGION_PLATEAU': '0', 'PD12ROUTE_REFINE_PLATEAU': '0'}
# hard: overflow that cannot be cleared (slow tier and region stage without gain); residue: a region stage with
# work to do and path A above the fallback's threshold; light: path A at or below it, so the reclaim path runs;
# slow (Part 193): a 30-round slow tier whose late batches of 256 hold ~120 nets needing a search.
DESIGNS = {'hard': (40, 40, 2, 1800, 7), 'residue': (60, 60, 4, 2200, 11), 'light': (60, 60, 4, 1800, 11),
           'slow': (60, 60, 4, 3000, 11)}


def env_file(path):
    """One settings file's values (Part 258: through gr/settings_env.py)."""
    return {k: v for k, v, _, _ in settings_env.parse_file(path)}


def sealed(settings):
    """Part 258: the environment a flow gives a router -- built from nothing, sealed (None drops a setting)."""
    return settings_env.clean_env({k: v for k, v in settings.items() if v is not None})



def lines(text, prefix):
    """The lines of a router trace that start with a prefix."""
    return [ln for ln in text.splitlines() if ln.startswith(prefix)]


def region_rounds(text):
    """The number of rounds path A's region stage ran, from its summary line."""
    m = re.search(r'path A \(standard\) region \d+ -> \d+ \((\d+) rounds', text)
    return int(m.group(1)) if m else None


def slow_pops(text):
    """The search nodes the slow tier's rounds expanded, summed over its trace lines."""
    return sum(int(m.group(1)) for ln in lines(text, 'slow round ') for m in [re.search(r' pops (\d+)', ln)] if m)


def round0(text):
    """The reroutes of the region stage's round 0, from its trace line."""
    m = re.search(r'^region round 0: 2D overflow \d+ \(rerouted (\d+)', text, re.MULTILINE)
    return int(m.group(1)) if m else None


def slow_batches(text):
    """The batches the slow tier's rounds made, summed over its trace lines."""
    return sum(int(m.group(1)) for ln in lines(text, 'slow round ') for m in [re.search(r' batches (\d+)', ln)] if m)


class E2E:
    """One end-to-end run: the router, the work folder, the settings every run starts from and the checks so far."""

    def __init__(self, router, work):
        """Loads the base settings and starts with no checks made."""
        self.router, self.work = router, work
        self.base, _, _ = settings_env.resolve(['@standard.env', '@fast08.env'])  # Part 258: settings only, no shell
        self.base.update(SHORT)
        self.cache = {}
        self.checks = []
        self.off = {'PD39ROUTE_PORTFOLIO': ''}  # isolate a region-stage setting from the portfolio

    def make_designs(self):
        """Writes the synthetic designs the checks run on."""
        for name, args in DESIGNS.items():
            with open(os.path.join(self.work, name + '.gr'), 'w') as f:
                subprocess.run([sys.executable, os.path.join(HERE, '..', 'perf', 'gen_synth.py')] + [str(a) for a in args],
                               stdout=f, check=True)

    def run(self, design, extra, tag):
        """Runs the router on a design with the base settings plus extra (None drops one); cached; returns its trace."""
        key = design, tuple(sorted(extra.items()))
        if key in self.cache:
            return self.cache[key]
        env = dict(self.base)
        env.update(extra)
        for k in [k for k, v in env.items() if v is None]:
            del env[k]
        out = os.path.join(self.work, f'{design}.{tag}.route')
        p = subprocess.run([self.router, os.path.join(self.work, design + '.gr'), out], env=sealed(env), capture_output=True, text=True)
        if p.returncode != 0:
            raise RuntimeError(f'{design} {tag}: router exited {p.returncode}\n' + p.stderr[-2000:])
        self.cache[key] = p.stderr
        return p.stderr

    def check(self, name, ok, detail=''):
        """Records and prints one check."""
        self.checks.append((name, ok, detail))
        print(f'  {"ok  " if ok else "FAIL"} {name}' + (f' -- {detail}' if detail else ''))

    def horizontal25(self, extra, name, counts):
        """Runs the router on the written 2025 design; returns the horizontal wire by layer of the nets counts(name) accepts, and the trace."""
        out = os.path.join(self.work, f'{name.replace(" ", ".")}.route')
        p = subprocess.run([self.router, self.cap, self.net, out], env=sealed({**self.b25, **extra}), capture_output=True, text=True)
        if p.returncode != 0:
            raise RuntimeError(f'{name}: router exited {p.returncode}\n' + p.stderr[-2000:])
        wire, cur = {}, None
        for line in open(out):
            t = line.split()
            if len(t) == 1 and t[0] not in '()':
                cur = t[0]
            elif len(t) == 6 and counts(cur) and t[2] == t[5] and t[1] == t[4] and t[0] != t[3]:
                wire[t[2]] = wire.get(t[2], 0) + abs(int(t[3]) - int(t[0])) // 4200
        return wire, p.stderr

    def run25(self, extra, tag):
        """Runs the router on the written 2025 design with extra settings; returns the critical net's horizontal wire by layer."""
        return self.horizontal25(extra, f'rows25 {tag}', lambda name: name == 'crit')[0]

    def wire25(self, extra, tag):
        """Runs the router on the written 2025 design; returns the unclassed nets' horizontal wire by layer and the trace."""
        return self.horizontal25(extra, f'pm25 {tag}', lambda name: name != 'crit')

    def refused(self, extra, tag):
        """Runs the hard design with extra settings; returns whether the run stopped with no route, and its message."""
        work, router, base = self.work, self.router, self.base
        out = os.path.join(work, f'hard.{tag}.route')
        if os.path.exists(out):
            os.remove(out)
        p = subprocess.run([router, os.path.join(work, 'hard.gr'), out], env=sealed({**base, **extra}), capture_output=True,
                           text=True)
        return p.returncode != 0 and not os.path.exists(out), p.stderr.strip()

    def stopped(self, args, extra, tag):
        """Runs the router with a command line; returns its exit code, its message and whether no route was written."""
        work, router, base = self.work, self.router, self.base
        out = os.path.join(work, f'{tag}.route')
        if os.path.exists(out):
            os.remove(out)
        p = subprocess.run([router] + args, env=sealed({**base, **extra}), capture_output=True, text=True)
        return p.returncode, p.stderr, not os.path.exists(out)

    def check_slow_tier(self):
        """PD39ROUTE_SLOW_PLATEAU, _SLOW_CUT and _SLOW_OVER act in the slow tier."""
        # PD39ROUTE_SLOW_PLATEAU (Part 148): a 3-round window at gain 100% stops any slow tier still above 0.
        a = self.run('hard', {}, 'base')
        b = self.run('hard', {'PD39ROUTE_SLOW_PLATEAU': '3,100,0'}, 'slowplateau')
        na, nb = len(lines(a, 'slow round ')), len(lines(b, 'slow round '))
        self.check('PD39ROUTE_SLOW_PLATEAU stops the slow tier', 'PD39ROUTE_SLOW_PLATEAU), after round' in b and nb < na,
              f'slow rounds {nb} vs {na}')
        # PD39ROUTE_SLOW_CUT (Part 173): the cut's own line while the slow tier runs, and the rounds after it differ.
        for full in '01':
            b = self.run('hard', {'PD39ROUTE_SLOW_CUT': f'4,3,1000000000,0,{full}'}, 'slowcut' + full)
            la, lb = lines(a, 'slow round '), lines(b, 'slow round ')
            def strip(ln):
                """The overflow figure of a trace line."""
                return ln.split(' overflow ')[1].split(',')[0]
            self.check(f'PD39ROUTE_SLOW_CUT acts in the slow tier (full {full})',
                  any(ln.startswith('slow tier capacity cut: after round 0,') for ln in b.splitlines()) and
                  [strip(ln) for ln in la[:8]] != [strip(ln) for ln in lb[:8]], lb[3][:70] if len(lb) > 3 else 'no rounds')
        # PD39ROUTE_SLOW_OVER (Part 186): its own line from round 0, and the slow rounds after it differ; gated below
        # the hard design's forced overflow it never starts.
        b = self.run('hard', {'PD39ROUTE_SLOW_OVER': '0'}, 'slowover')
        c = self.run('hard', {'PD39ROUTE_SLOW_OVER': '0,1'}, 'slowovergated')
        la, lb, lc = lines(a, 'slow round '), lines(b, 'slow round '), lines(c, 'slow round ')
        def strip(ln):
            """The overflow figure of a trace line."""
            return ln.split(' overflow ')[1].split(' (')[0]
        self.check('PD39ROUTE_SLOW_OVER acts in the slow tier',
              any(ln.startswith('slow tier over-capacity cost: from round 0 ') for ln in b.splitlines()) and
              [strip(ln) for ln in la[:8]] != [strip(ln) for ln in lb[:8]], lb[3][:70] if len(lb) > 3 else 'no rounds')
        self.check('PD39ROUTE_SLOW_OVER waits for its gate',
              not any(ln.startswith('slow tier over-capacity cost: from round') for ln in c.splitlines()) and
              [strip(ln) for ln in la] == [strip(ln) for ln in lc], f'slow rounds {len(lc)} vs {len(la)}')

    def check_slow_probe(self):
        """PD39ROUTE_SLOW_PROBE (Part 321): count changes no round; each other word changes the slow tier; bad mixes stop."""
        whole = {'PD9ROUTE_SLOW_PIECES': '0', 'PD38ROUTE_SLOW_BATCH': '0', 'PD38ROUTE_SLOW_DAG': '0', 'PD11ROUTE_PATTERN': '0',
                 'PD2ROUTE_ACCEPT': 'revert'}
        def rounds(extra, tag, design='hard'):
            """The slow rounds' overflow and counts, and the whole trace."""
            text = self.run(design, {**whole, **extra}, tag)
            return [ln.split(')')[0] for ln in lines(text, 'slow round ')], text
        for cost, words in (('pd', ('freeze', 'mark', 'jump:4')), ('lambda', ('forget',))):
            plain = rounds({'PD1ROUTE_COST': cost}, 'probeoff' + cost)[0]
            same, text = rounds({'PD1ROUTE_COST': cost, 'PD39ROUTE_SLOW_PROBE': 'count'}, 'probecount' + cost)
            self.check(f'PD39ROUTE_SLOW_PROBE count traces and changes nothing ({cost})', same == plain and
                       len(lines(text, 'slow probe round ')) == len(plain) > 1, f'{len(plain)} rounds')
            for word in words:
                other = rounds({'PD1ROUTE_COST': cost, 'PD39ROUTE_SLOW_PROBE': word}, 'probe' + word.replace(':', ''))[0]
                self.check(f'PD39ROUTE_SLOW_PROBE {word} acts in the slow tier', other != plain, other[-1][:70])
        # stale needs reroutes that move demand: on 'hard' the ones kept under revert change no edge's usage
        plain, other = (rounds({'PD1ROUTE_COST': 'pd', 'PD39ROUTE_SLOW_PROBE': w}, 'probes' + w, 'slow')[0] for w in ('count', 'stale'))
        self.check('PD39ROUTE_SLOW_PROBE stale acts in the slow tier', other != plain, other[-1][:70])
        hist = os.path.join(self.work, 'probe.hist')
        first = rounds({'PD1ROUTE_COST': 'pd'}, 'probeoffpd')[0]
        rounds({'PD1ROUTE_COST': 'pd', 'PD39ROUTE_SLOW_PROBE': 'histout:' + hist}, 'probehistout')
        other = rounds({'PD1ROUTE_COST': 'pd', 'PD39ROUTE_SLOW_PROBE': 'histin:' + hist}, 'probehistin')[0]
        self.check('PD39ROUTE_SLOW_PROBE histout and histin act', os.path.getsize(hist) > 0 and other != first, other[-1][:70])
        for extra, part in (({**whole, 'PD9ROUTE_SLOW_PIECES': '1'}, 'needs PD9ROUTE_SLOW_PIECES=0'),
                            ({**whole, 'PD1ROUTE_COST': 'lambda'}, 'need pd')):
            stopped, message = self.refused({**extra, 'PD39ROUTE_SLOW_PROBE': 'stale'}, 'probebad')
            self.check('PD39ROUTE_SLOW_PROBE refuses: ' + part, stopped and part in message, message[-90:])

    def check_region_abort(self):
        """PD39ROUTE_REGION_ABORT stops a region stage without gain and skips the portfolio after it."""
        off = self.off
        # PD39ROUTE_REGION_ABORT (Part 146): on the hard design the region stage cannot beat its start.
        a = self.run('hard', {**off, 'PD39ROUTE_REGION_ABORT': '0,20'}, 'abortoff')
        b = self.run('hard', {**off, 'PD39ROUTE_REGION_ABORT': '1000,5'}, 'abort5')
        self.check('PD39ROUTE_REGION_ABORT stops a region stage without gain',
              region_rounds(b) == 5 and (region_rounds(a) or 0) > 5, f'region rounds {region_rounds(b)} vs {region_rounds(a)}')
        # ... and with the portfolio on, the variants are then skipped.
        b = self.run('hard', {'PD39ROUTE_REGION_ABORT': '1000,5'}, 'abort5pf')
        self.check('PD39ROUTE_REGION_ABORT skips the portfolio after a stopped stage', 'stopped without gain' in b and
              'late-stage portfolio: variant 1' not in b)

    def check_portfolio(self):
        """PD39ROUTE_PORTFOLIO and its _WHEN and _DELAY gates, the speculative variants."""
        work = self.work
        # PD39ROUTE_PORTFOLIO / _WHEN (Part 135): residue design, path A above the threshold.
        b = self.run('residue', {'PD39ROUTE_PORTFOLIO': 'lagr=0.2'}, 'pf')
        self.check('PD39ROUTE_PORTFOLIO runs its variants', 'late-stage portfolio: variant 1 (lagr=0.2)' in b)
        b = self.run('light', {'PD39ROUTE_PORTFOLIO': 'lagr=0.2', 'PD39ROUTE_PORTFOLIO_WHEN': 'after'}, 'pfafter')
        c = self.run('light', {'PD39ROUTE_PORTFOLIO': 'lagr=0.2', 'PD39ROUTE_PORTFOLIO_WHEN': 'always'}, 'pfalways')
        self.check('PD39ROUTE_PORTFOLIO_WHEN gates the variants', 'variants not run' in b and
              'late-stage portfolio: variant 1 (lagr=0.2)' in c)
        # Part 168: speculative -- the variants run beside path A: cancelled on the light design (path A at or below
        # the threshold, the gated routes kept), kept and the same as gated on the residue design.
        d = self.run('light', {'PD39ROUTE_PORTFOLIO': 'lagr=0.2', 'PD39ROUTE_PORTFOLIO_WHEN': 'speculative'}, 'pfspec')
        e = self.run('residue', {'PD39ROUTE_PORTFOLIO': 'lagr=0.2', 'PD39ROUTE_PORTFOLIO_WHEN': 'speculative'}, 'pfspecres')
        same_light = open(os.path.join(work, 'light.pfspec.route'), 'rb').read() == open(os.path.join(work, 'light.pfafter.route'), 'rb').read()
        same_res = open(os.path.join(work, 'residue.pfspecres.route'), 'rb').read() == open(os.path.join(work, 'residue.pf.route'), 'rb').read()
        self.check('PD39ROUTE_PORTFOLIO_WHEN=speculative runs the variants beside path A, the gated routes',
              'speculative variants cancelled' in d and same_light and 'variants ran beside path A' in e and
              'late-stage portfolio: variant 1 (lagr=0.2)' in e and same_res,
              'light cancelled %s same %s; residue %s same %s' % ('speculative variants cancelled' in d, same_light,
                                                                 'variants ran beside path A' in e, same_res))
        # Part 170: PD39ROUTE_PORTFOLIO_DELAY -- a long delay: on the light design the variants never start (no copies),
        # on the residue design they start after path A, the gated routes both ways.
        spec = {'PD39ROUTE_PORTFOLIO': 'lagr=0.2', 'PD39ROUTE_PORTFOLIO_WHEN': 'speculative', 'PD39ROUTE_PORTFOLIO_DELAY': '100000'}
        d = self.run('light', spec, 'pfdelay')
        e = self.run('residue', spec, 'pfdelayres')
        same_light = open(os.path.join(work, 'light.pfdelay.route'), 'rb').read() == open(os.path.join(work, 'light.pfafter.route'), 'rb').read()
        same_res = open(os.path.join(work, 'residue.pfdelayres.route'), 'rb').read() == open(os.path.join(work, 'residue.pf.route'), 'rb').read()
        self.check('PD39ROUTE_PORTFOLIO_DELAY holds the variants back until path A has run that long, the gated routes',
              'speculative variants not started' in d and same_light and 'started after it ended' in e and
              'late-stage portfolio: variant 1 (lagr=0.2)' in e and same_res,
              'light not started %s same %s; residue after %s same %s' % ('speculative variants not started' in d,
                                                                         same_light, 'started after it ended' in e, same_res))

    def check_region_stage(self):
        """Region-stage settings on the residue design: each changes the stage's own trace or reaches it (dump headers)."""
        self.base_res = self.run('residue', self.off, 'base')
        self.rr0 = lines(self.base_res, 'region round ')
        self.check_region_costs()
        self.check_region_searches()
        self.check_region_dump()
        self.check_slow_tasks()

    def check_region_costs(self):
        """The region stage's cost settings: each changes the stage's own trace."""
        # (a Lagrangian step of 0.5 changes nothing on this small design in 40 rounds -- the region stage did receive
        # it, per its dump header -- so the check uses a strong step; the dump-header check below covers arrival)
        for var, val in [('PD39ROUTE_REGION_LAGRANGE', '20'), ('PD39ROUTE_REGION_DAMP', '0.5'),
                         ('PD39ROUTE_REGION_COOLDOWN', '1'), ('PD39ROUTE_REGION_WL_FLOOR', '0.2'),
                         ('PD39ROUTE_REGION_OVER', '0')]:
            b = self.run('residue', {**self.off, var: val}, var.lower())
            self.check(f'{var} changes the region stage', lines(b, 'region round ') != self.rr0 and len(self.rr0) > 0)

    def check_region_searches(self):
        """The region stage's search settings: the walled bound, the box evidence and the search trace."""
        def pops(t):
            """Total pops over the region rounds of a trace."""
            return sum(int(m.group(1)) for m in re.finditer(r'^region round \d+: .*?pops (\d+)\)', t, re.MULTILINE))
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_WALL_H': '8'}, 'wallh')
        self.check('PD39ROUTE_REGION_WALL_H runs in the region stage and cuts its search work',
              any(' wall-h B 8 ' in ln for ln in lines(b, 'region round ')) and pops(b) < pops(self.base_res),
              f'region pops {pops(b)} vs {pops(self.base_res)}')
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BOX_EVIDENCE': '2'}, 'evidence')
        self.check('PD39ROUTE_REGION_BOX_EVIDENCE runs (box evidence in the region rounds)',
              any('box evidence: limited' in ln for ln in lines(b, 'region round ')))
        b = self.run('residue', {**self.off, 'PD39ROUTE_SEARCH_TRACE': '1'}, 'searchtrace')
        self.check('PD39ROUTE_SEARCH_TRACE counts the region searches',
              any(re.search(r' searches [1-9]', ln) for ln in lines(b, 'region round ')))

    def dump_header(self, tag, settings):
        """Runs the residue design with a region dump and these settings; the first line of the dump, '' if none."""
        prefix = os.path.join(self.work, tag)
        self.run('residue', {**self.off, 'PD39ROUTE_REGION_DUMP': prefix, **settings}, tag)
        return open(prefix + '.A.txt').readline() if os.path.exists(prefix + '.A.txt') else ''

    def check_region_dump(self):
        """The region stage's dump: a line per round, and the cost settings in its header."""
        prefix = os.path.join(self.work, 'dump')
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_DUMP': prefix}, 'dump')
        nR = 0
        if os.path.exists(prefix + '.A.txt'):
            nR = sum(1 for ln in open(prefix + '.A.txt') if ln.startswith('R '))
        self.check('PD39ROUTE_REGION_DUMP writes one R line per region round', nR > 0 and nR == len(lines(b, 'region round ')),
              f'{nR} R lines')
        head = self.dump_header('dumplag', {'PD39ROUTE_REGION_LAGRANGE': '0.5'})
        self.check('PD39ROUTE_REGION_LAGRANGE reaches the region stage (its dump header)', ' lagrange 0.5 ' in head, head.strip())
        # Part 179: the over-capacity cost reaches the region stage (its dump header), from the setting and from a variant
        head = self.dump_header('dumpover', {'PD39ROUTE_REGION_OVER': '0.25'})
        self.check('PD39ROUTE_REGION_OVER reaches the region stage (its dump header)', head.rstrip().endswith(' over 0.25'), head.strip())

    def check_slow_tasks(self):
        """Part 192 (trace only): PD39ROUTE_SLOW_TASKS writes one B line per slow-tier batch, for every slow round run."""
        tfile = os.path.join(self.work, 'slowtasks.txt')
        b = self.run('residue', {**self.off, 'PD39ROUTE_SLOW_TASKS': tfile}, 'slowtasks')
        rounds = set()
        if os.path.exists(tfile):
            rounds = {ln.split()[1] for ln in open(tfile) if ln.startswith('B ')}
        nslow = len(lines(b, 'slow round '))
        self.check('PD39ROUTE_SLOW_TASKS dumps every slow round\'s batches', nslow > 0 and len(rounds) == nslow,
              f'{len(rounds)} rounds dumped, {nslow} slow round lines')

    def check_region_expmult(self):
        """PD39ROUTE_REGION_EXPMULT changes the region stage."""
        var = 'PD39ROUTE_REGION_EXPMULT'
        b = self.run('residue', {**self.off, var: '0.5'}, 'expmult')
        self.check(f'{var} changes the region stage',
                   'region exponential multipliers: rate 0.5' in b and lines(b, 'region round ') != self.rr0)

    def check_cost_bidir(self):
        """PD39ROUTE_REGION_COST_REROUTES and PD39ROUTE_SEARCH_BIDIR."""
        off = self.off
        # Part 199: PD39ROUTE_REGION_COST_REROUTES -- the work-gated stop counted in reroutes: on the hard design (a
        # region stage without gain) a 3-round window at >= 1 reroute ends path A's stage after 3 rounds, by that rule.
        gate = {**off, 'PD14ROUTE_REGION_COST_WINDOW': '3', 'PD14ROUTE_REGION_COST_POPS': '9000000000000000000',
                'PD39ROUTE_REGION_ABORT': '0,20'}  # the expansion rule cannot fire at that threshold
        b = self.run('hard', {**gate, 'PD39ROUTE_REGION_COST_REROUTES': '1'}, 'costreroutes')
        a = self.run('hard', gate, 'costreroutesoff')
        rb, ra = region_rounds(b), region_rounds(a)
        self.check('PD39ROUTE_REGION_COST_REROUTES stops a flat region stage',
              rb is not None and ra is not None and rb == 3 and ra > 3, f'{rb} region rounds vs {ra}')
        # Part 197: PD39ROUTE_SEARCH_BIDIR -- its own closing trace line counts the searches it ran from both ends, and the
        # slow tier (which runs before most settings used to be read) expands fewer nodes than the one-ended run.
        b = self.run('slow', {'PD39ROUTE_SEARCH_BIDIR': '1'}, 'bidir')
        m = re.search(r'^two-ended search: (\d+) searches, (\d+) nodes settled from the sources, (\d+) from the sinks', b, re.MULTILINE)
        pb, p0 = slow_pops(b), slow_pops(self.run('slow', {}, 'base'))
        # Part 199: value 2 adds the heuristic to both ends -- fewer slow-tier expansions again than value 1 on this design
        c = self.run('slow', {'PD39ROUTE_SEARCH_BIDIR': '2'}, 'bidir2')
        pc = slow_pops(c)
        self.check('PD39ROUTE_SEARCH_BIDIR=2 adds the heuristic to both ends',
              bool(re.search(r'^two-ended search: \d+ searches', c, re.MULTILINE)) and 0 < pc < pb, f'slow-tier pops {pc} vs {pb} (value 1)')
        self.check('PD39ROUTE_SEARCH_BIDIR searches from both ends, slow tier included',
              bool(m) and int(m.group(1)) > 0 and int(m.group(3)) > 0 and 0 < pb < p0,
              (m.group(0)[:90] if m else 'no two-ended line') + f'; slow-tier pops {pb} vs {p0}')

    def check_price_seed(self):
        """PD39ROUTE_PRICE_SEED and PD39ROUTE_PIN_RESERVE price wire in the slow tier."""
        work = self.work
        # Part 210: PD39ROUTE_PRICE_SEED -- fixed per-edge prices from the start: its closing line counts the wire-cost
        # reads that paid a seeded price (only the cost itself increments it), and the slow tier's rounds differ from the
        # unseeded run's. Every horizontal edge of the slow design's middle row priced 1 at scale 4.
        seed = os.path.join(work, 'slow.seed')
        with open(seed, 'w') as f:
            f.write('# e2e: one row\n' + ''.join(f'H {x} 30 1\n' for x in range(59)))
        b = self.run('slow', {'PD39ROUTE_PRICE_SEED': seed + ',4'}, 'seed')
        m = re.search(r'^price seed: (\d+) wire-cost reads paid a seeded price', b, re.MULTILINE)
        a = self.run('slow', {}, 'base')
        def strip(ln):
            """The overflow figure of a trace line."""
            return ln.split(' overflow ')[1].split(' (')[0] if ' overflow ' in ln else ln
        la, lb = lines(a, 'slow round '), lines(b, 'slow round ')
        self.check('PD39ROUTE_PRICE_SEED prices wire from the start',
              bool(m) and int(m.group(1)) > 0 and [strip(ln) for ln in la[:6]] != [strip(ln) for ln in lb[:6]],
              (m.group(0) if m else 'no closing price-seed line') + f'; slow round 3: {lb[3][:60] if len(lb) > 3 else "none"}')
        # Part 266: PD39ROUTE_PIN_RESERVE -- capacity reserved by pin density, price only: its closing line counts the
        # wire-cost reads priced against a reserved capacity (only the cost itself increments it), and the slow tier's
        # rounds differ from the run without it.
        b = self.run('slow', {'PD39ROUTE_PIN_RESERVE': '2'}, 'pinres')
        m = re.search(r'^pin reserve: (\d+) wire-cost reads priced against a reserved capacity', b, re.MULTILINE)
        lb = lines(b, 'slow round ')
        self.check('PD39ROUTE_PIN_RESERVE prices edges near pins against a reserved capacity',
              bool(m) and int(m.group(1)) > 0 and [strip(ln) for ln in la[:6]] != [strip(ln) for ln in lb[:6]],
              (m.group(0) if m else 'no closing pin-reserve line') + f'; slow round 3: {lb[3][:60] if len(lb) > 3 else "none"}')

    def check_round0_giant(self):
        """PD39ROUTE_REGION_ROUND0=over and PD39ROUTE_SKIP_GIANT."""
        work, off = self.work, self.off
        # Part 210: PD39ROUTE_REGION_ROUND0=over -- the region stage's round 0 reroutes only overflowed nets: its own
        # round-0 trace counts fewer reroutes than the default's blanket round 0 on the residue design.
        b = self.run('residue', {**off, 'PD39ROUTE_REGION_ROUND0': 'over'}, 'round0over')
        a = self.run('residue', {**off}, 'base')
        rb, ra = round0(b), round0(a)
        self.check('PD39ROUTE_REGION_ROUND0=over limits round 0 to overflowed nets', rb is not None and ra is not None and rb < ra,
              f'round 0 rerouted {rb} vs {ra}')
        # Part 212: PD39ROUTE_SKIP_GIANT=1 -- the residue design plus one 1100-pin net (ISPD 2008 exempts nets above 1000
        # pins): the default run writes that net's route; with the setting the route file has no block for it (and one
        # net fewer), and the run's own trace names one dropped net.
        src = open(os.path.join(work, 'residue.gr')).read().split('\n')
        nx, ny = int(src[0].split()[1]), int(src[0].split()[2])
        k = next(i for i, ln in enumerate(src) if ln.startswith('num net'))
        count = int(src[k].split()[2])
        pins = [f'{(i * 37) % nx * 10 + 5} {(i * 53) % ny * 10 + 5} 1' for i in range(1100)]
        src[k] = f'num net {count + 1}'
        src[k + 1:k + 1] = [f'gbig {count} 1100 1'] + pins
        with open(os.path.join(work, 'giant.gr'), 'w') as f:
            f.write('\n'.join(src))
        a = self.run('giant', {'PD39ROUTE_SKIP_GIANT': '0'}, 'base')  # fast08.env sets it (Part 212): off for the comparison
        b = self.run('giant', {'PD39ROUTE_SKIP_GIANT': '1'}, 'skipgiant')
        def heads(tag):
            """The net names of a giant-net route file."""
            return [ln.split()[0] for ln in open(os.path.join(work, f'giant.{tag}.route')) if ln[:1].isalpha()]
        ha, hb = heads('base'), heads('skipgiant')
        self.check('PD39ROUTE_SKIP_GIANT leaves the exempt net unrouted',
              re.search(r'^skip giant nets: 1 nets with more than 1000 pins', b, re.MULTILINE) is not None and 'gbig' in ha and
              'gbig' not in hb and len(hb) == len(ha) - 1, f'route blocks {len(hb)} vs {len(ha)}; gbig written: '
              f'{"gbig" in hb} vs {"gbig" in ha}')

    def check_probe_spec(self):
        """PD39ROUTE_DETOUR_PROBE and PD39ROUTE_REGION_SPEC: trace only, the route is unchanged."""
        work, off = self.work, self.off
        # Part 235: PD39ROUTE_DETOUR_PROBE=1 (trace only) -- its own report line counts sampled maze piece reroutes, and
        # the route is byte for byte the route without it.
        a = self.run('hard', {**off}, 'probeoff')
        b = self.run('hard', {**off, 'PD39ROUTE_DETOUR_PROBE': '1'}, 'probe1')
        m = re.search(r'^detour probe: 1 in 1, (\d+) maze piece reroutes sampled', b, re.MULTILINE)
        same = open(os.path.join(work, 'hard.probeoff.route')).read() == open(os.path.join(work, 'hard.probe1.route')).read()
        self.check('PD39ROUTE_DETOUR_PROBE prices sampled maze reroutes and leaves the route unchanged',
              m is not None and int(m.group(1)) > 0 and same and 'detour probe:' not in a,
              f'sampled {m.group(1) if m else None}; route identical: {same}')
        # Part 236: PD39ROUTE_REGION_SPEC=8 (trace only) -- the sequential region stage writes its per-round ceiling line,
        # and the route is byte for byte the route without it.
        b = self.run('residue', {**off, 'PD39ROUTE_REGION_SPEC': '8'}, 'spec8')
        a = self.run('residue', {**off}, 'base')
        m = re.search(r'^region spec round \d+: (\d+) reroutes, .*; B 8: replayed \d+ ', b, re.MULTILINE)
        same = open(os.path.join(work, 'residue.base.route')).read() == open(os.path.join(work, 'residue.spec8.route')).read()
        self.check('PD39ROUTE_REGION_SPEC tallies the region stage and leaves the route unchanged',
              m is not None and int(m.group(1)) > 0 and same and 'region spec' not in a,
              f'first round reroutes {m.group(1) if m else None}; route identical: {same}')

    def check_refine_keep(self):
        """PD39ROUTE_REFINE_KEEP_ABOVE keeps every reroute above N."""
        off = self.off
        # Part 213: PD39ROUTE_REFINE_KEEP_ABOVE -- refinement's own line when it starts: with N = 1 every refinement
        # entered with overflow keeps every reroute (no reverts in its iteration lines); with N far above, the configured
        # revert stays (the same refinement lines as without the setting).
        b = self.run('hard', {**off, 'PD39ROUTE_REFINE_KEEP_ABOVE': '1'}, 'keepabove1')
        c = self.run('hard', {**off, 'PD39ROUTE_REFINE_KEEP_ABOVE': '1000000000'}, 'keepabovehuge')
        a = self.run('hard', {**off, 'PD39ROUTE_REFINE_KEEP_ABOVE': '0'}, 'keepaboveoff')  # fast08.env sets it (Part 213)
        def rv(t):
            """The reverted counts of the refine iterations in a trace."""
            return [m.group(1) for m in re.finditer(r'^refine iter \d+ margin \d+: .*reverted (\d+)\)', t, re.MULTILINE)]
        self.check('PD39ROUTE_REFINE_KEEP_ABOVE keeps every reroute above N',
              re.search(r'^refinement: entering at \d+ units of 2D overflow, keeping every reroute', b, re.MULTILINE) is not None
              and rv(b) and all(v == '0' for v in rv(b)) and any(v != '0' for v in rv(a)),
              f'reverted per iteration {rv(b)[:4]} vs {rv(a)[:4]}')
        self.check('PD39ROUTE_REFINE_KEEP_ABOVE leaves revert below N',
              re.search(r'^refinement: entering at \d+ units of 2D overflow, acceptance unchanged', c, re.MULTILINE) is not None
              and rv(c) == rv(a), f'{rv(c)[:4]} vs {rv(a)[:4]}')

    def check_slow_searches(self):
        """PD39ROUTE_SLOW_SEARCHES makes fewer, fuller slow-tier batches."""
        # Part 193: PD39ROUTE_SLOW_SEARCHES -- batches must also hold K nets needing a search: the slow rounds' own trace
        # counts fewer batches than without.
        b = self.run('slow', {'PD39ROUTE_SLOW_SEARCHES': '200'}, 'slowsearches')
        nb, nb0 = slow_batches(b), slow_batches(self.run('slow', {}, 'base'))
        self.check('PD39ROUTE_SLOW_SEARCHES makes fewer, fuller slow-tier batches', 0 < nb < nb0, f'{nb} batches vs {nb0}')
        # Part 195: K,below -- the quota starts at the first slow round entered at <= below units (its own trace line), so
        # the run makes fewer batches than without it (not necessarily more than the ungated quota: once routes differ,
        # batch counts do too).
        c = self.run('slow', {'PD39ROUTE_SLOW_SEARCHES': '200,2000'}, 'slowsearchesgate')
        m = re.search(r'^slow tier search quota: from round (\d+) ', c, re.MULTILINE)
        nc = slow_batches(c)
        self.check('PD39ROUTE_SLOW_SEARCHES=K,below opens the quota mid-tier', bool(m) and int(m.group(1)) > 0 and nc < nb0,
              (m.group(0) if m else 'no quota line') + f'; {nc} batches (ungated {nb}, none {nb0})')

    def check_dumps(self):
        """Dump settings (search, layer assignment, replay) write their files and leave the routes unchanged."""
        work, off = self.work, self.off
        # refinement annealing: the refinement trace reports its temperature.
        prefix3 = os.path.join(work, 'searchdump')
        self.run('residue', {**off, 'PD39ROUTE_SEARCH_DUMP': prefix3 + ',1,0'}, 'searchdump')
        nfiles = len([f for f in os.listdir(work) if f.startswith('searchdump.') and f.endswith('.bin')])
        self.check('PD39ROUTE_SEARCH_DUMP writes region-stage search instances', nfiles > 0, f'{nfiles} instance files')
        # PD39ROUTE_LA_DUMP (Part 263, trace only): layer-assignment instances written, routes unchanged.
        prefix4 = os.path.join(work, 'ladump')
        self.run('residue', {**off, 'PD39ROUTE_LA_DUMP': prefix4 + ',50'}, 'ladump')
        nla = len([f for f in os.listdir(work) if f.startswith('ladump.') and f.endswith('.bin')])
        same = open(os.path.join(work, 'residue.ladump.route'), 'rb').read() == open(os.path.join(work, 'residue.base.route'), 'rb').read()
        self.check('PD39ROUTE_LA_DUMP writes layer-assignment instances and leaves the routes unchanged', nla > 0 and same,
              f'{nla} instance files' + ('' if same else ' -- ROUTES DIFFER'))
        # PD39ROUTE_REGION_A1 (Part 157, trace only): replay lines at the listed rounds, and the routes unchanged.
        b = self.run('residue', {**off, 'PD39ROUTE_REGION_A1': '0,3'}, 'a1')
        same = open(os.path.join(work, 'residue.a1.route'), 'rb').read() == open(os.path.join(work, 'residue.base.route'), 'rb').read()
        rep = [ln for ln in b.splitlines() if ln.startswith('region A1 round 3 batched B 64 net order')]
        self.check('PD39ROUTE_REGION_A1 replays the listed rounds and leaves the routes unchanged',
              len(rep) == 1 and any(ln.startswith('region A1 round 0 sequential') for ln in b.splitlines()) and same,
              (rep[0] if rep else 'no replay line') + ('' if same else ' -- ROUTES DIFFER'))

    def same_routes(self, a, b):
        """Whether the residue design's runs tagged a and b wrote the same bytes."""
        ra, rb = (open(os.path.join(self.work, f'residue.{t}.route'), 'rb').read() for t in (a, b))
        return ra == rb

    def check_region_batch(self):
        """PD39ROUTE_REGION_BATCH and its _UNTIL, _ADAPT, _ROUNDS, _MAX and _FALLBACK."""
        self.check_batch_threads()
        self.check_batch_until()
        self.check_batch_box_rule()
        self.check_batch_adapt()
        self.check_batch_rounds()
        self.check_batch_max()
        self.check_batch_fallback()

    def check_batch_threads(self):
        """PD39ROUTE_REGION_BATCH (Part 159): the round lines report batches; the same routes on 1 thread as on 8."""
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8'}, 'batch')
        self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8', 'PD37ROUTE_THREADS': '1'}, 'batch1')
        rl = lines(b, 'region round ')
        rb = [ln for ln in rl if ' batched B 4 spread 8: ' in ln]
        same = self.same_routes('batch', 'batch1')
        self.check('PD39ROUTE_REGION_BATCH batches the region rounds, the same routes on 1 and 8 threads',
              len(rb) > 0 and len(rb) == len(rl) and rl != self.rr0 and same,
              (rb[0][:150] if rb else 'no batched round line') + ('' if same else ' -- 1 AND 8 THREADS DIFFER'))

    def check_batch_until(self):
        """PD39ROUTE_REGION_BATCH_UNTIL (Part 160): batched rounds before K only."""
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8', 'PD39ROUTE_REGION_BATCH_UNTIL': '3'}, 'batchuntil')
        rl = lines(b, 'region round ')
        self.check('PD39ROUTE_REGION_BATCH_UNTIL batches rounds before K only',
              len(rl) > 3 and all(' batched B ' in ln for ln in rl[:3]) and not any(' batched B ' in ln for ln in rl[3:]),
              f'{sum(" batched B " in ln for ln in rl)} of {len(rl)} rounds batched')

    def check_batch_box_rule(self):
        """The box conflict rule (Part 160): reported, carries more than the plain rule, the same on 1 and 8 threads."""
        def carried(t):
            """Total nets carried over the region rounds of a trace."""
            return sum(int(m.group(1)) for ln in lines(t, 'region round ') for m in [re.search(r' carried (\d+)', ln)] if m)
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8,1'}, 'batchbox')
        self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8,1', 'PD37ROUTE_THREADS': '1'}, 'batchbox1')
        plain = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8'}, 'batch')
        same = self.same_routes('batchbox', 'batchbox1')
        self.check('PD39ROUTE_REGION_BATCH box rule carries more nets, the same routes on 1 and 8 threads',
              any(' box rule: ' in ln for ln in lines(b, 'region round ')) and carried(b) > carried(plain) and same,
              f'carried {carried(b)} vs {carried(plain)}' + ('' if same else ' -- 1 AND 8 THREADS DIFFER'))

    def check_batch_adapt(self):
        """PD39ROUTE_REGION_BATCH_ADAPT (Part 161): a batched stage that plateaus switches to sequential rounds."""
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8', 'PD39ROUTE_REGION_BATCH_ADAPT': '2',
                            'PD12ROUTE_REGION_PLATEAU': '3'}, 'batchadapt')
        rl = lines(b, 'region round ')
        sw = [ln for ln in b.splitlines() if ln.startswith('region stage: batched rounds stopped improving')]
        k = next((i for i, ln in enumerate(rl) if ' batched B ' not in ln), len(rl))
        self.check('PD39ROUTE_REGION_BATCH_ADAPT switches a plateaued batched stage to sequential rounds',
              len(sw) == 1 and 0 < k < len(rl) and not any(' batched B ' in ln for ln in rl[k:]),
              (sw[0][:120] if sw else 'no switch line') + f'; {k} batched then {len(rl) - k} sequential rounds')

    def check_batch_rounds(self):
        """PD39ROUTE_REGION_BATCH_ROUNDS (Part 163): the batched stage gets F x the rounds (here 2 x 40), all batched."""
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8', 'PD39ROUTE_REGION_BATCH_ROUNDS': '2'}, 'batchrounds')
        rl = lines(b, 'region round ')
        self.check('PD39ROUTE_REGION_BATCH_ROUNDS doubles the batched stage\'s rounds', region_rounds(b) == 80 and
              len(rl) == 80 and all(' batched B ' in ln for ln in rl), f'region rounds {region_rounds(b)}')

    def check_batch_max(self):
        """PD39ROUTE_REGION_BATCH_MAX (Part 165): above it the stage runs sequentially -- the plain sequential routes."""
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8', 'PD39ROUTE_REGION_BATCH_ROUNDS': '2',
                            'PD39ROUTE_REGION_BATCH_MAX': '1'}, 'batchmax')
        same = self.same_routes('batchmax', 'base')
        self.check('PD39ROUTE_REGION_BATCH_MAX runs a stage entering above it sequentially (the sequential routes)',
              'sequential rounds (above PD39ROUTE_REGION_BATCH_MAX 1)' in b and
              not any(' batched B ' in ln for ln in lines(b, 'region round ')) and same, '' if same else 'ROUTES DIFFER')

    def check_batch_fallback(self):
        """PD39ROUTE_REGION_BATCH_FALLBACK (Part 167): a batched stage that gains less than G reruns sequentially."""
        # with a G no stage can reach, the plain sequential routes; with G 1 a stage that beats its start keeps its
        # own (the batched routes).
        b = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8', 'PD39ROUTE_REGION_BATCH_FALLBACK': '1000000000'},
                'batchfb')
        c = self.run('residue', {**self.off, 'PD39ROUTE_REGION_BATCH': '4,8', 'PD39ROUTE_REGION_BATCH_FALLBACK': '1'}, 'batchfb1')
        rerun = [ln for ln in b.splitlines() if ln.startswith('region stage: ') and 'rerunning the stage with sequential' in ln]
        same, kept = self.same_routes('batchfb', 'base'), self.same_routes('batchfb1', 'batch')
        self.check('PD39ROUTE_REGION_BATCH_FALLBACK reruns a short batched stage sequentially (the sequential routes)',
              len(rerun) == 1 and any(' batched B ' in ln for ln in lines(b, 'region round ')) and same and kept and
              'rerunning the stage' not in c,
              (rerun[0][:140] if rerun else 'no rerun line') + ('' if same else ' -- NOT THE SEQUENTIAL ROUTES') +
              ('' if kept else ' -- G 1 CHANGED THE BATCHED ROUTES'))

    def check_batch_pf_forced(self):
        """Portfolio variants share the cores; PD39ROUTE_FORCED_REPORT."""
        work, off = self.work, self.off
        # portfolio variants running at once share the machine's cores (Part 165): two at once -> cores / 2 each (at
        # most the 8 threads), asked again every round; each variant's line gives the range it ran on.
        b = self.run('residue', {'PD39ROUTE_PORTFOLIO': 'lagr=0.2', 'PD39ROUTE_PORTFOLIO_WHEN': 'always',
                            'PD39ROUTE_REGION_BATCH': '4,8'}, 'batchpf')
        two = max(1, min(8, (os.cpu_count() or 1) // 2))
        pl = lines(b, 'late-stage portfolio: variant ')
        rng = [re.search(r'batched on (\d+)-(\d+) threads', ln) for ln in pl]
        self.check('portfolio variants share the machine\'s cores in their batched stages',
              f'batched rounds on {two} threads' in b and len(pl) == 2 and all(rng) and
              all(int(m.group(1)) == two and two <= int(m.group(2)) <= 8 for m in rng),
              f'expected {two} at the start; ' + '; '.join(ln[-60:] for ln in pl))
        # the forced-overflow report (Part 162): on by default when routes end with overflow; 0 turns it off; a path
        # also gets the crossing nets.
        rep = os.path.join(work, 'forced.txt')
        b = self.run('hard', {**off, 'PD39ROUTE_FORCED_REPORT': rep}, 'forced')
        c = self.run('hard', {**off, 'PD39ROUTE_FORCED_REPORT': '0'}, 'forcedoff')
        ok_file = os.path.exists(rep) and any(ln.startswith('hotspot 1 ') for ln in open(rep))
        self.check('PD39ROUTE_FORCED_REPORT reports hotspots, writes crossing nets, and 0 turns it off',
              any(ln.startswith('forced-overflow report: at least ') for ln in b.splitlines()) and ok_file and
              not any(ln.startswith('forced-overflow report') for ln in c.splitlines()),
              next((ln[:150] for ln in b.splitlines() if ln.startswith('  hotspot 1:')), 'no hotspot line'))

    def check_refused_combos(self):
        """Settings that cannot run together are refused at start-up."""
        work, off, router, base = self.work, self.off, self.router, self.base
        # settings that cannot run together are refused at start-up (Part 159: the WALL_H / BOX_EVIDENCE guard sat
        # before BOX_EVIDENCE was parsed and could not fire)
        for combo, needle in [({'PD39ROUTE_REGION_WALL_H': '8', 'PD39ROUTE_REGION_BOX_EVIDENCE': '2'}, 'WALL_H cannot be combined with PD39ROUTE_REGION_BOX_EVIDENCE'),
                              ({'PD39ROUTE_REGION_BATCH': '4', 'PD39ROUTE_REGION_DAMP': '0.5'}, 'REGION_BATCH cannot be combined'),
                              ({'PD39ROUTE_SEARCH_BIDIR': '1', 'PD39ROUTE_REGION_WALL_H': '8'}, 'SEARCH_BIDIR cannot be combined'),
                              ({'PD39ROUTE_REGION_EXPMULT': '0.5', 'PD39ROUTE_REGION_LAGRANGE': '1'}, 'EXPMULT cannot be combined')]:
            env = dict(base)
            env.update({**off, **combo})
            p = subprocess.run([router, os.path.join(work, 'residue.gr'), os.path.join(work, 'refused.route')], env=sealed(env),
                               capture_output=True, text=True)
            self.check('refused at start-up: ' + ' + '.join(combo), p.returncode != 0 and needle in p.stderr,
                  f'exit {p.returncode}')

    def check_refine(self):
        """The refinement settings: _SHIFT, _EVICT, _ANNEAL and _STOP."""
        off, base_res = self.off, self.base_res
        b = self.run('residue', {**off, 'PD39ROUTE_REFINE_SHIFT': '2'}, 'shift')
        m = re.search(r'^refine shift: k 2 radius 2: (\d+) legal nets', b, re.MULTILINE)
        self.check('PD39ROUTE_REFINE_SHIFT runs before refinement', bool(m), m.group(0) if m else 'no refine shift line')
        # Part 191: PD39ROUTE_REFINE_EVICT -- blocker eviction chains before refinement's first iteration: the pass's
        # own per-pass trace line (written only while it runs) and its summary after refinement.
        b = self.run('residue', {**off, 'PD39ROUTE_REFINE_EVICT': '50,10,8,1'}, 'evict')
        m = re.search(r'^refine evict: pass 0: (\d+) overflowed nets tried', b, re.MULTILINE)
        self.check('PD39ROUTE_REFINE_EVICT runs before refinement', bool(m) and int(m.group(1)) > 0 and
              bool(re.search(r'^refine evict: 2D overflow \d+ -> \d+', b, re.MULTILINE)), m.group(0) if m else 'no refine evict line')
        b = self.run('residue', {**off, 'PD39ROUTE_REFINE_ANNEAL': '5,0.9'}, 'anneal')
        self.check('PD39ROUTE_REFINE_ANNEAL runs in refinement', any(' anneal T ' in ln for ln in lines(b, 'refine iter ')))
        # Part 168: PD39ROUTE_REFINE_STOP=1 -- refinement stops at its first iteration without gain (residue design,
        # below PD12ROUTE_PLATEAU_MIN): its summary line says so and it runs fewer iterations than without.
        b = self.run('residue', {**off, 'PD39ROUTE_REFINE_STOP': '1'}, 'refstop')
        stop_line = [ln for ln in lines(b, 'refinement: 2D overflow')]
        base_line = [ln for ln in lines(base_res, 'refinement: 2D overflow')]
        self.check('PD39ROUTE_REFINE_STOP stops refinement without gain',
              bool(stop_line) and 'PD39ROUTE_REFINE_STOP' in stop_line[0] and bool(base_line) and
              'PD39ROUTE_REFINE_STOP' not in base_line[0], (stop_line or [''])[0] + ' | ' + (base_line or [''])[0])

    def check_box_cap_b(self):
        """PD39ROUTE_REGION_BOX_CAP_B changes only the reclaim path."""
        off = self.off
        # the reclaim path's own box cap: on the light design path B runs a region stage of its own.
        a = self.run('light', {**off}, 'base')
        b = self.run('light', {**off, 'PD39ROUTE_REGION_BOX_CAP_B': '1'}, 'capb')
        def wires(t):
            """The overflow and wire figures of the two runs in a trace."""
            return re.search(r'A overflow (\d+) wire (\d+), B overflow (\d+) wire (\d+)', t)
        wa, wb = wires(a), wires(b)
        self.check('PD39ROUTE_REGION_BOX_CAP_B changes only the reclaim path', bool(wa and wb) and wa.group(1, 2) == wb.group(1, 2)
              and wa.group(3, 4) != wb.group(3, 4), f'A {wb.group(1, 2) if wb else None} = {wa.group(1, 2) if wa else None}; '
              f'B {wb.group(3, 4) if wb else None} vs {wa.group(3, 4) if wa else None}')

    def check_rows25(self):
        """PD39ROUTE_TIMING_ROWS on a written ISPD 2025 design."""
        work = self.work
        # Part 215: PD39ROUTE_TIMING_ROWS -- an ISPD 2025 design (6 layers, 20 x 20 GCells, written here): one listed net's
        # own row forbids one horizontal wiring layer (metal3 / metal5; metal1 holds the pins), then the other, and the net's wire in the solution moves between them;
        # the run without the file is the reference. Run on the 2025 flow's settings (@standard.env @standard24.env
        # @fast24.env), with the timing bias on.
        cap, net = os.path.join(work, 'rows25.cap'), os.path.join(work, 'rows25.net')
        with open(cap, 'w') as f:
            f.write('6 20 20\n0.5 4 5 5 5 5 5 5 -1 -10 100 0.000001\n' + ' '.join(['4200'] * 19) + '\n' +
                    ' '.join(['4200'] * 19) + '\n')
            for nm, d in [('metal1', 0), ('metal2', 1), ('metal3', 0), ('metal4', 1), ('metal5', 0), ('metal6', 1)]:
                f.write(f'{nm} {d} 0\n')
                for _ in range(20):
                    f.write(' '.join(['8'] * 20) + '\n')
        with open(net, 'w') as f:
            f.write('crit\n(\nd0/Z, -1e-10, [(0, 1, 10)]\ns0/A, -1e-10, [(0, 18, 10)]\n)\n')
            for i in range(12):
                y = 2 + i
                f.write(f'n{i}\n(\nd{i+1}/Z, 2e-10, [(0, 2, {y})]\ns{i+1}/A, 2e-10, [(0, 16, {y})]\n)\n')
        b25, _, _ = settings_env.resolve(['@standard.env', '@standard24.env', '@fast24.env'])
        b25.update({'PD39ROUTE_TIMING_LAYERS': '0,0,1', 'PD39ROUTE_LAYER_R': '4,2,1,1,1,1'})
        self.cap, self.net, self.b25 = cap, net, b25
        rows = {}
        for tag, row in (('no3', '0 0 1000 0 0 0'), ('no5', '0 0 0 0 1000 0')):
            rows[tag] = os.path.join(work, f'rows25.{tag}.rows')
            with open(rows[tag], 'w') as f:
                f.write(f'# crit is net 0\n0 {row}\n')
        self.rows = rows
        w_no3 = self.run25({'PD39ROUTE_TIMING_ROWS': rows['no3']}, 'no3')
        w_no5 = self.run25({'PD39ROUTE_TIMING_ROWS': rows['no5']}, 'no5')
        self.check('PD39ROUTE_TIMING_ROWS sets a listed net\'s layers', w_no3.get('metal3', 0) == 0 and w_no3.get('metal5', 0) > 0
              and w_no5.get('metal5', 0) == 0 and w_no5.get('metal3', 0) > 0,
              f'crit horizontal wire by layer: metal3 forbidden {w_no3}, metal5 forbidden {w_no5}')

    def check_la_first_p3d(self):
        """PD39ROUTE_LA_FIRST and PD39ROUTE_P3D_DUMP on the same 2025 design."""
        work, router, cap, net, b25 = self.work, self.router, self.cap, self.net, self.b25
        # Part 279: PD39ROUTE_LA_FIRST -- the same design; net 7 listed: layer assignment's own trace line, written only
        # when it reorders, names it as the first net. Without the setting there is no such line.
        firstf = os.path.join(work, 'rows25.first')
        with open(firstf, 'w') as f:
            f.write('7\n3\n')
        errs = {}
        for tag, extra in (('off', {}), ('on', {'PD39ROUTE_LA_FIRST': firstf})):
            p = subprocess.run([router, cap, net, os.path.join(work, f'rows25.first{tag}.route')], env=sealed({**b25, **extra}),
                               capture_output=True, text=True)
            if p.returncode != 0:
                raise RuntimeError(f'rows25 first{tag}: router exited {p.returncode}\n' + p.stderr[-2000:])
            errs[tag] = p.stderr
        m = re.search(r'^layer assignment: (\d+) listed nets first, starting with net (\d+)$', errs['on'], re.MULTILINE)
        self.check('PD39ROUTE_LA_FIRST puts the listed nets first in layer assignment', bool(m) and m.groups() == ('2', '7')
              and 'listed nets first' not in errs['off'], f'trace {m.group(0) if m else None}')
        # PD39ROUTE_P3D_DUMP (Part 264, trace only): the same design on the 2024 flow's settings, whose 3D pattern passes
        # run; instances written, the solution unchanged.
        prefix5 = os.path.join(work, 'p3ddump')
        outs = {}
        for tag, extra in (('p3dref', {}), ('p3ddump', {'PD39ROUTE_P3D_DUMP': prefix5 + ',1'})):
            outs[tag] = os.path.join(work, f'rows25.{tag}.route')
            p = subprocess.run([router, cap, net, outs[tag]], env=sealed({**b25, **extra}), capture_output=True, text=True)
            if p.returncode != 0:
                raise RuntimeError(f'rows25 {tag}: router exited {p.returncode}\n' + p.stderr[-2000:])
        n3d = len([f for f in os.listdir(work) if f.startswith('p3ddump.') and f.endswith('.bin')])
        same = open(outs['p3dref'], 'rb').read() == open(outs['p3ddump'], 'rb').read()
        self.check('PD39ROUTE_P3D_DUMP writes 3D pattern instances and leaves the routes unchanged', n3d > 0 and same,
              f'{n3d} instance files' + ('' if same else ' -- ROUTES DIFFER'))

    def check_pin25(self):
        """PD39ROUTE_PIN_RESERVE on the 2024 flow's score-aware cost."""
        work, router, b25 = self.work, self.router, self.b25
        # Part 269: PD39ROUTE_PIN_RESERVE on the 2024 flow's score-aware cost. Its own small design (20 x 20 GCells, one
        # track per layer, so the pattern stage negotiates): ten nets share a pin GCell in the middle (10, 10), one net runs straight through it along row
        # 10. With the reservation the closing line counts reads priced against a reserved capacity, and the solution
        # differs from the run without it.
        cap2, net2 = os.path.join(work, 'pin25.cap'), os.path.join(work, 'pin25.net')
        with open(cap2, 'w') as f:
            f.write('6 20 20\n0.5 4 5 5 5 5 5 5 -1 -10 100 0.000001\n' + ' '.join(['4200'] * 19) + '\n' +
                    ' '.join(['4200'] * 19) + '\n')
            for nm, d in [('metal1', 0), ('metal2', 1), ('metal3', 0), ('metal4', 1), ('metal5', 0), ('metal6', 1)]:
                f.write(f'{nm} {d} 0\n')
                for _ in range(20):
                    f.write(' '.join(['1'] * 20) + '\n')
        with open(net2, 'w') as f:
            f.write('thru\n(\nd0/Z, 2e-10, [(0, 2, 10)]\ns0/A, 2e-10, [(0, 18, 10)]\n)\n')
            ends = [(10, 1), (10, 18), (1, 4), (18, 4), (1, 16), (18, 16), (4, 1), (16, 1), (4, 18), (16, 18)]
            for i, (x, y) in enumerate(ends):
                f.write(f'c{i}\n(\nd{i+1}/Z, 2e-10, [(0, 10, 10)]\ns{i+1}/A, 2e-10, [(0, {x}, {y})]\n)\n')
        outs2 = {}
        for tag, extra in (('ref', {}), ('pinres', {'PD39ROUTE_PIN_RESERVE': '1'})):
            outs2[tag] = os.path.join(work, f'pin25.{tag}.route')
            p = subprocess.run([router, cap2, net2, outs2[tag]], env=sealed({**b25, **extra}), capture_output=True, text=True)
            if p.returncode != 0:
                raise RuntimeError(f'pin25 {tag}: router exited {p.returncode}\n' + p.stderr[-2000:])
            if tag == 'pinres':
                m = re.search(r'^pin reserve: (\d+) wire-cost reads priced against a reserved capacity', p.stderr, re.MULTILINE)
        differs = open(outs2['ref'], 'rb').read() != open(outs2['pinres'], 'rb').read()
        self.check('PD39ROUTE_PIN_RESERVE prices the 2024 score-aware cost against a reserved capacity',
              bool(m) and int(m.group(1)) > 0 and differs,
              (m.group(0) if m else 'no closing pin-reserve line') + ('' if differs else ' -- SOLUTION UNCHANGED'))
        self.check_la_soft(cap2, net2)

    def check_la_soft(self, cap, net):
        """PD39ROUTE_LA_SOFT (Part 315): free overflow changes the nthu layers of the one-track design; refused with the score cost."""
        nthu = {**self.b25, 'PD33ROUTE_LA_COST': 'nthu', 'PD35ROUTE_PATTERN3D': '0', 'PD39ROUTE_TIMING_LAYERS': None, 'PD39ROUTE_LAYER_R': None}
        text, code = {}, {}
        for tag, extra in (('strict', {}), ('soft', {'PD39ROUTE_LA_SOFT': '0,0'}), ('refused', {'PD39ROUTE_LA_SOFT': '0,0', 'PD33ROUTE_LA_COST': 'score'})):
            out = os.path.join(self.work, f'lasoft.{tag}.route')
            p = subprocess.run([self.router, cap, net, out], env=sealed({**nthu, **extra}), capture_output=True, text=True)
            code[tag] = p.returncode, p.stderr
            text[tag] = open(out, 'rb').read() if os.path.exists(out) else b''
        self.check('PD39ROUTE_LA_SOFT changes the nthu cost\'s layers', code['strict'][0] == code['soft'][0] == 0
                   and text['strict'] != text['soft'], f'{len(text["strict"])} and {len(text["soft"])} bytes')
        self.check('refused at start-up: PD39ROUTE_LA_SOFT + the score cost', code['refused'][0] != 0
                   and 'PD39ROUTE_LA_SOFT cannot be combined with PD33ROUTE_LA_COST=score' in code['refused'][1], f'exit {code["refused"][0]}')

    def check_tree(self):
        """PD39ROUTE_TIMING_TREE gives a listed net path-aware rows."""
        work, router, cap, net, rows, b25 = self.work, self.router, self.cap, self.net, self.rows, self.b25
        # Part 227: PD39ROUTE_TIMING_TREE -- the same design; the net's row forbids metal5 (so its wire is on metal3), and
        # a tree file gives it path-aware rows from layer capacitances that make metal3 ten times dearer than metal5: its
        # wire moves to metal5, and layer assignment's trace counts the tree.
        tree = os.path.join(work, 'rows25.tree')
        with open(tree, 'w') as f:
            f.write('# crit is net 0: knet 1000, R_drv 10 kOhm, one sink (pin 1)\ntree 2.1 0\n0 1000 10 1 1 1 1\n')
        rc = {'PD39ROUTE_POWER_LAYERS': '0', 'PD39ROUTE_LAYER_C': '1,1,10,1,1,1'}
        w_rows = self.run25({**rc, 'PD39ROUTE_TIMING_ROWS': rows['no5']}, 'treeoff')
        p = subprocess.run([router, cap, net, os.path.join(work, 'rows25.treeon.route')],
                           env=sealed({**b25, **rc, 'PD39ROUTE_TIMING_ROWS': rows['no5'], 'PD39ROUTE_TIMING_TREE': tree}),
                           capture_output=True, text=True)
        w_tree = self.run25({**rc, 'PD39ROUTE_TIMING_ROWS': rows['no5'], 'PD39ROUTE_TIMING_TREE': tree}, 'treeon')
        m = re.search(r'^layer assignment round 0: path-aware timing rows on (\d+) net trees, (\d+) fell back', p.stderr, re.MULTILINE)
        self.check('PD39ROUTE_TIMING_TREE gives a listed net path-aware rows', bool(m) and m.group(1) != '0' and
              w_rows.get('metal3', 0) > 0 and w_rows.get('metal5', 0) == 0 and w_tree.get('metal5', 0) > 0 and
              w_tree.get('metal3', 0) == 0,
              f'trace {m.group(0) if m else None}; crit horizontal wire by layer: rows only {w_rows}, with the tree {w_tree}')

    def check_power(self):
        """PD39ROUTE_POWER_MULT scales a listed net's power term."""
        work = self.work
        # Part 245: PD39ROUTE_POWER_MULT -- the same design, the power term on (kp 50) and metal3's capacitance ten times the
        # others': the twelve unclassed nets' horizontal wire leaves metal3. A multiplier file that gives them 0 (they never
        # switch) frees them, and their wire comes back to metal3; the router's trace names the file and counts the nets.
        pmf = os.path.join(work, 'pm25.mult')
        with open(pmf, 'w') as f:
            f.write('# nets 1-12 (n0-n11) never switch\n' + ''.join(f'{i} 0\n' for i in range(1, 13)))
        pk = {'PD39ROUTE_POWER_LAYERS': '50', 'PD39ROUTE_LAYER_C': '1,1,10,1,1,1'}
        w_pk, _ = self.wire25(pk, 'uniform')
        w_pm, err = self.wire25({**pk, 'PD39ROUTE_POWER_MULT': pmf}, 'mult')
        m = re.search(r'^ISPD 2025 power: per-net multipliers from \S+: 12 nets listed, 12 at 0', err, re.MULTILINE)
        self.check('PD39ROUTE_POWER_MULT scales a listed net\'s power term', bool(m) and w_pk.get('metal3', 0) == 0 and
              w_pm.get('metal3', 0) > 0, f'trace {m.group(0)[:60] if m else None}; unclassed horizontal wire by layer: uniform '
              f'power term {w_pk}, multipliers 0 {w_pm}')

    def check_table(self):
        """The settings table stops a misspelled name or a non-number."""
        # Part 215 (2026-11-24): the settings table (pd39_settings.h). A misspelled name, or an Int / Real setting whose value
        # is not a number, stops the run before it reads the design, naming the setting; no route is written.
        ok, err = self.refused({'PD39ROUTE_SKIP_GAINT': '1'}, 'misspelled')
        self.check('a misspelled setting stops the run, naming the nearest one',
              ok and 'unknown setting PD39ROUTE_SKIP_GAINT (did you mean PD39ROUTE_SKIP_GIANT?)' in err, err[:90])
        ok, err = self.refused({'VROUTE_EPS': '0,1'}, 'badnumber')
        self.check('a setting whose value is not a number stops the run', ok and "VROUTE_EPS must be a number (got '0,1')" in err,
              err[:90])

    def check_cmdline(self):
        """The command line, the settings and the input are all checked before any work."""
        work = self.work
        # Part 216 (2026-11-24): the command line, the settings and the input are all checked before any work, and every
        # problem is reported -- numbered, in one report -- with no route written.
        rc, err, none = self.stopped(['--sharp', os.path.join(work, 'hard.gr'), os.path.join(work, 'opt.route')], {}, 'opt')
        self.check('an unknown option stops the run with its usage', rc == 2 and none and 'unknown option --sharp' in err and
              'usage:' in err, err.strip().splitlines()[1][:90] if err.strip() else 'no message')
        rc, err, none = self.stopped([os.path.join(work, 'nothere.gr'), os.path.join(work, 'two.route')], {'VROUTE_EPS': 'x'}, 'two')
        self.check('a missing design and a bad setting are both reported',
              rc != 0 and none and 'error: 2 problems' in err and 'cannot read the .gr file' in err and
              "VROUTE_EPS must be a number (got 'x')" in err, err.strip().splitlines()[0][:90] if err.strip() else '')
        bad = os.path.join(work, 'bad.gr')
        with open(os.path.join(work, 'hard.gr')) as f:
            text = f.read().split('\n')
        # the first net's name repeated on the second net, and the first pin moved off the grid
        first = next(i for i, ln in enumerate(text) if ln.startswith('num net')) + 1
        second = first + 1 + int(text[first].split()[2])  # after the first net's pin lines
        text[second] = text[first].split()[0] + ' ' + ' '.join(text[second].split()[1:])
        text[first + 1] = '99999999 ' + ' '.join(text[first + 1].split()[1:])
        with open(bad, 'w') as f:
            f.write('\n'.join(text))
        rc, err, none = self.stopped([bad, os.path.join(work, 'bad.route')], {}, 'bad')
        self.check('every problem in the design is reported, with its line',
              rc != 0 and none and 'error: 1 problem' in err and f'bad.gr:{first + 2}:' in err and 'outside the grid' in err
              and f'bad.gr:{second + 1}:' in err and 'appears twice' in err, ' | '.join(err.strip().splitlines()[1:3])[:110])
        rc, err, none = self.stopped([os.path.join(work, 'hard.gr'), os.path.join(work, 'no', 'such', 'folder.route')], {}, 'nofolder')
        self.check('an output folder that does not exist stops the run before routing', rc != 0 and 'does not exist' in err and
              'slow round' not in err, err.strip().splitlines()[1][:90] if err.strip() else '')

    def check_ignored(self):
        """A set setting that cannot act is logged as ignored."""
        work = self.work
        # Part 257 (the user, 2026-12-12): a setting that is set but cannot act is named in the log as ignored, and the
        # route is the same as without it -- here the slow tier's spread (from fast08.env) with the slow tier off, and an
        # ISPD 2025 setting on a 2008 design.
        self.run('hard', {'VROUTE_SLOW_ROUNDS': '0'}, 'noslow')  # its route file is read below
        e1 = self.run('hard', {'VROUTE_SLOW_ROUNDS': '0', 'PD39ROUTE_TIMING_ROWS': '/no/such.rows'}, 'noslow_ignored')
        same = open(os.path.join(work, 'hard.noslow.route')).read() == open(os.path.join(work, 'hard.noslow_ignored.route')).read()
        ign = lines(e1, 'setting ignored: ')
        self.check('a set setting that cannot act is logged as ignored, and the route is unchanged',
              same and any(ln.startswith('setting ignored: PD38ROUTE_SLOW_SPREAD=') and 'VROUTE_SLOW_ROUNDS=0' in ln for ln in ign)
              and any(ln.startswith('setting ignored: PD39ROUTE_TIMING_ROWS=/no/such.rows: read only for an ISPD 2024') for ln in ign)
              and not lines(self.run('hard', {}, 'base'), 'setting ignored: '), f'{len(ign)} ignored lines, routes {"identical" if same else "DIFFER"}')

    def check_sealed(self):
        """A flow's run is sealed; a leaked or unsealed setting is refused or reported."""
        work, router, base = self.work, self.router, self.base
        # Part 258 (the user, 2026-12-12: no leaked settings): a flow's run is sealed; a setting it did not give stops the
        # run before any work, naming it; a run without a seal (by hand) says so in its log
        self.check('a flow\'s run is sealed', 'settings: sealed, ' in self.run('hard', {}, 'base'))
        out = os.path.join(work, 'hard.leak.route')
        env = sealed(base)
        env['PD39ROUTE_SLOW_PLATEAU'] = '3,100,0'  # left in a shell, not given by the launcher
        p = subprocess.run([router, os.path.join(work, 'hard.gr'), out], env=env, capture_output=True, text=True)
        self.check('a setting the launcher did not seal stops the run, named, with no route',
              p.returncode != 0 and not os.path.exists(out) and
              'PD39ROUTE_SLOW_PLATEAU is set but not in GR_SETTINGS_SEAL' in p.stderr, p.stderr.strip().splitlines()[-1][:100]
              if p.stderr.strip() else '')
        env = dict(sealed(base))
        del env[settings_env.SEAL]
        p = subprocess.run([router, os.path.join(work, 'hard.gr'), os.path.join(work, 'hard.unsealed.route')], env=env,
                           capture_output=True, text=True)
        self.check('a run without a seal says so in its log', p.returncode == 0 and 'settings: unsealed, ' in p.stderr)

    def steps(self):
        """Every group of checks, in the order they run (later ones reuse earlier runs)."""
        return (self.check_slow_tier,
                self.check_slow_probe,
                self.check_region_abort,
                self.check_portfolio,
                self.check_region_stage,
                self.check_region_expmult,
                self.check_cost_bidir,
                self.check_price_seed,
                self.check_round0_giant,
                self.check_probe_spec,
                self.check_refine_keep,
                self.check_slow_searches,
                self.check_dumps,
                self.check_region_batch,
                self.check_batch_pf_forced,
                self.check_refused_combos,
                self.check_refine,
                self.check_box_cap_b,
                self.check_rows25,
                self.check_la_first_p3d,
                self.check_pin25,
                self.check_tree,
                self.check_power,
                self.check_table,
                self.check_cmdline,
                self.check_ignored,
                self.check_sealed)

    def run_all(self):
        """Runs every check in order, prints the tally and returns the exit code."""
        print(f'end-to-end settings check: {self.router}\n  work dir {self.work}')
        for step in self.steps():
            step()
        failed = [n for n, ok, _ in self.checks if not ok]
        print(f'\n{len(self.checks) - len(failed)} of {len(self.checks)} passed' + (': FAILED ' + ', '.join(failed) if failed else ''))
        return 1 if failed else 0


def main():
    """Runs every end-to-end check on the router given on the command line."""
    router = os.path.abspath(sys.argv[1])
    work = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix='e2e_settings_')
    os.makedirs(work, exist_ok=True)
    e2e = E2E(router, work)
    e2e.make_designs()
    sys.exit(e2e.run_all())


if __name__ == '__main__':
    main()
