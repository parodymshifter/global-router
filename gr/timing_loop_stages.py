"""timing_loop_stages.py -- the loop's stages: refine, Elmore, reuse and the run's three stage functions, split out of timing_loop.py in Part 286 (batch c8, 2026-12-21).

Not a program of its own: timing_loop.py imports it and sets `tl` to itself, and every name this part takes from the
main module, or that a test replaces at run time, is read as `tl.NAME` so a replacement reaches it.
"""

import filecmp
import itertools
import os
import re
import shutil
import subprocess
import sys
import time

import timing_loop_manifest as manifest
import timing_loop_swap

tl = None  # the main module, set by timing_loop.py when it imports this part


def same_classes(merged, prev):
    """Whether two merged slack files hold the same slacks (their first line, a comment, aside)."""
    return os.path.exists(prev) and open(merged).read().split('\n', 1)[1] == open(prev).read().split('\n', 1)[1]


class Refinement:
    """Refinement's rounds from one best candidate: the best so far (top) and the rounds since it (misses)."""

    def __init__(self, d, name, work, b, best, w, n):
        """Starts from the best candidate; b is the unbiased one, w the design's weights, n its endpoints."""
        self.d, self.name, self.work, self.b, self.best, self.w, self.n = d, name, work, b, best, w, n
        self.idx = tl.net_index(os.path.join(d, name + '.net'))
        self.top, self.misses = best, 0

    def route_round(self, it, merged):
        """Routes round `it` with the merged slack's classes and scores it; returns the candidate and, when the session
        that scored it also measured its slack (ONE_SESSION), that slack's file, else None."""
        best, slack = self.best, None
        c = dict(tl.route(self.d, self.name, self.work, tl.tag_of(best, it), best['k3'], best['kp'], merged,
                          'replace' if best['src'] == 'r' else 'min'), src=best['src'])
        if tl.ONE_SESSION:  # 2026-11-24: one session scores c and measures its slack for the next round
            slack = tl.sta_slack(self.d, self.name, c, self.work, self.idx)
        if not tl.ONE_SESSION or not all(k in c for k in tl.SCORED):  # the latter with --resume: its slack was written
            tl.sta(self.d, self.name, [c])  # before its scores were saved
        c['delta'] = tl.delta(c, self.b, self.w, self.n)
        c['classed'] = sum(1 for _ in open(merged)) - 1  # nets in its classes (its own slack_nets is set if measured)
        tl.save(c)
        return c, slack

    def goes_on(self, it, c, cur):
        """Takes in round `it`'s candidate c, routed from cur; whether another round should follow."""
        tl.unpack(cur)  # --resume: cur's slack may have been measured before and its route left packed
        tl.unpack(c)  # --resume with --lean (Part 215): a replayed round's route may have been packed by a later prune
        if filecmp.cmp(c['route'], cur['route'], shallow=False):
            tl.pack(c)
            return False
        if c['delta'] < self.top['delta']:
            if self.top is not cur:
                tl.pack(self.top)
            self.top, self.misses = c, 0
            return True
        self.misses += 1  # --patience (Part 215): go on from this round's route up to PATIENCE rounds without a new best
        if self.misses > tl.PATIENCE:
            tl.pack(c)
            return False
        print(f"{self.name}: refine {it}: no gain on {self.top['tag']} {self.top['delta']:+.4f} ({self.misses} of "
              f"{tl.PATIENCE}), going on", flush=True)
        return True


def refine(d, name, work, b, best, measured, w, n, rounds, start=1):
    """Part 188, sticky re-classification: measure the best route's own failing-path slack, merge it
    with every slack measured so far (per net, the worst), and re-route at the best's strength and power
    term with those classes (routed source: replace; input source: the input slack lowered by them).
    Repeat while the new route beats the best, up to `rounds` times (numbered from `start`). Returns the
    new candidates. With PATIENCE > 0 (--patience, Part 215; 3 since 2026-11-24) a round that does not beat the best
    does not stop it: the next round goes on from that round's route (its slack merged in), until PATIENCE + 1 rounds
    in a row have not beaten the best; the best is still the candidate with the lowest change. With ONE_SESSION (since
    2026-11-24; --two-sessions turns it off) each new route is scored by the session that measures its slack."""
    run = Refinement(d, name, work, b, best, w, n)
    measured, out, cur = list(measured), [], best
    slack = None  # cur's slack file, when the session that scored cur measured it (ONE_SESSION)
    for it in range(start, start + rounds):
        if cur is b:
            break
        measured.append(slack if slack is not None else tl.remeasured(d, name, cur, work, run.idx))
        merged = tl.merge_slack(measured, os.path.join(work, f'merged{it}.slack'))
        if same_classes(merged, os.path.join(work, f'merged{it - 1}.slack')):
            print(f"{name}: refine {it}: the classes did not change, stopped", flush=True)
            break
        c, slack = run.route_round(it, merged)
        out.append(c)
        print(f"{name}: refine {it}: {c['tag']} delta {c['delta']:+.4f} (from {cur['tag']} {cur['delta']:+.4f}, "
              f"{c['classed']} nets classed)", flush=True)
        if not run.goes_on(it, c, cur):
            break
        if cur is not run.top:
            tl.pack(cur)
        cur = c
    if cur is not run.top:
        tl.pack(cur)
    return out


def elmore_ks(best, ks):
    """The Elmore stage's strengths for this best: the ladder, plus ELMORE_HIGH when the best's timing strength is at
    least ELMORE_HIGH_K3 and the ladder was not given by --elmore."""
    if ks and not tl.ELMORE_GIVEN and best['k3'] >= tl.ELMORE_HIGH_K3:
        return list(ks) + [k for k in tl.ELMORE_HIGH if k not in ks]
    return list(ks)


def elmore_plan(best, ks):
    """The Elmore stage's (strength, tree?) pairs: elmore_ks's strengths, each with the tree when TREE is on -- except the
    ELMORE_HIGH strengths added at timing strength ELMORE_HIGH_K3, which use the rows (Part 229, the user 2026-12-02: on
    visible ariane the tree's best at 140-800 was -4.2603 against the rows' -4.2695, both at K 560). A strength given by
    --elmore keeps the tree."""
    added = [k for k in elmore_ks(best, ks) if k not in ks]
    return [(k, tl.TREE and k not in added) for k in elmore_ks(best, ks)]


def build_rows(d, name, best, K, rows, tree, gfile):
    """Builds the delay rows (and the tree weights, unless tree is None) of Elmore strength K, for the best's classes."""
    if tl.RESUME and os.path.exists(rows) and (not tree or os.path.exists(tree)):
        return
    # in its own process (2026-11-21): mempool_cluster's build peaks at 24 GB of footprint, which this process would
    # otherwise keep through the route and the OpenROAD session; written to .tmp first, so a stopped build is not taken
    # as done by --resume
    info = subprocess.run(tl.elmore_cmd(d, best.get('sf'), best.get('smode') or 'replace', rows + '.tmp', K, best['kp'],
                                        tree and tree + '.tmp', gfile),
                          capture_output=True, text=True, check=True).stdout.strip()
    if tree:
        os.replace(tree + '.tmp', tree)
    os.replace(rows + '.tmp', rows)
    print(f"{name}: elmore K {K:g}: {info}", flush=True)


def elmore(d, name, work, b, best, w, n, ks):
    """Part 215: the best candidate rerouted with Elmore-delay rows (gr/elmore_rows.py, PD39ROUTE_TIMING_ROWS) at each
    strength in ks, from the classes it was routed with; returns the new candidates (all scored in one session)."""
    if best is b or not ks:
        return []
    plan = elmore_plan(best, ks)
    print(f"{name}: Elmore strengths for {best['tag']}: "
          + ','.join(f"{k:g}{'t' if tr else ''}" for k, tr in plan), flush=True)
    gfile = tl.grad_file(d, work, tl.N_ENDPOINTS or n) if tl.GRAD is not None else None
    # Part 253 (the user, 2026-12-12): the ladder with the slack classes' weights, then the same ladder with the arc
    # gradient's (tags ...d) -- the best of both kept
    jobs = ([] if tl.GRAD_ONLY and gfile else [(K, tr, None) for K, tr in plan]) + [(K, tr, gfile) for K, tr in plan if gfile]

    def one(K, use_tree, gfile):
        """Routes one candidate at Elmore strength K, with the arc gradient if gfile is given."""
        # Part 227: t, the path-aware weights beside the rows (Part 229: not at 280 / 560); Part 253: d, the arc
        # gradient's weights; Part 251: not a reused row's tag
        tag = fresh_tag(f"{best['tag']}e{K:g}{'t' if use_tree else ''}{'d' if gfile else ''}")
        rows = os.path.join(work, f"{tag}.rows")
        tree = os.path.join(work, f"{tag}.tree") if use_tree else None
        build_rows(d, name, best, K, rows, tree, gfile)
        extra = {'PD39ROUTE_TIMING_ROWS': rows, **({'PD39ROUTE_TIMING_TREE': tree} if tree else {})}
        return dict(tl.route(d, name, work, tag, best['k3'], best['kp'], best.get('sf'), best.get('smode') or 'replace',
                             extra), src=best['src'])

    def score(g):
        """Scores the candidates in g and prints their deltas."""
        tl.sta(d, name, g)
        for c in g:
            c['delta'] = tl.delta(c, b, w, n)
            print(f"{name}: elmore {c['tag']} delta {c['delta']:+.4f} (from {best['tag']} {best['delta']:+.4f})",
                  flush=True)
    if tl.LEAN:
        return elmore_lean(best, jobs, one, score)
    out = [one(*job) for job in jobs]
    score(out)
    return out


def elmore_lean(best, jobs, one, score):
    """The Elmore stage with --lean (2026-11-21): one(*job) routes one candidate at a time; every other route packed while it is scored, so
    only the candidate sits uncompressed during an OpenROAD session (mempool_cluster: 12.4 GB per route)."""
    out, keep = [], best
    for job in jobs:
        c = one(*job)
        tl.prune([best] + out, c)
        score([c])
        out.append(c)
        keep = min([keep, c], key=lambda x: x['delta'])
        tl.prune([best] + out, keep)
    return out


def grad_file(d, work, n):
    """Part 253: the arc gradient (gr/grad_arcs.py) of design d with n endpoints, written once to WORK/grad.arcs (from
    the .net's per-pin slacks, so the same for every candidate); returns its path."""
    path = os.path.join(work, 'grad.arcs')
    if not os.path.exists(path):
        r = subprocess.run([sys.executable, os.path.join(tl.GR, 'grad_arcs.py'), d, '--gamma', repr(float(tl.GRAD)),
                            '--endpoints', str(int(n)), '--out', path + '.tmp'], capture_output=True, text=True)
        if r.returncode != 0:  # the slack classes' ladder still runs: a missing gradient must not stop a long loop
            print(f"{os.path.basename(d.rstrip('/'))}: WARNING arc gradient failed (exit {r.returncode}), its ladder "
                  f"skipped: " + ' '.join(ln.strip() for ln in r.stderr.splitlines()  # flowcheck's numbered problems, or the exception
                                         if re.match(r'\s+\d+\. |\w*(Error|Exception)\b', ln))[:400], flush=True)
            return None
        info = r.stdout.strip()
        os.replace(path + '.tmp', path)
        print(f"{os.path.basename(d.rstrip('/'))}: arc gradient (gamma {tl.GRAD:g}, {int(n)} endpoints): "
              + info.replace(chr(10), '; '), flush=True)
    return path


def elmore_cmd(d, sf, smode, rows, K, kp, tree=None, grad=None):
    """The elmore_rows.py command for one strength. Part 250: with --rows-activity (off by default), the power term on
    and per-net multipliers (POWER_MULT), the rows carry them too -- the router scales class and tree rows by
    PD39ROUTE_POWER_MULT but takes a net's own row as given. Measured not to help (visible bsg_chip K 560 -2.4773 ->
    -2.4770, K 280 -2.4473 -> -2.4315; tree candidates and designs with few classed nets unchanged)."""
    return ([sys.executable, os.path.join(tl.GR, 'elmore_rows.py'), d, sf or 'none', 'min' if not sf else smode, rows,
             repr(float(K)), repr(float(kp))] + (['--tree', tree] if tree else [])
            + (['--power-mult', tl.POWER_MULT] if tl.ROWS_ACTIVITY and tl.POWER_MULT and kp > 0 else [])
            + (['--grad', grad] if grad else [])
            + (['--grad-ref-min', repr(float(tl.GRAD_REF_MIN))] if grad and tl.GRAD_REF_MIN > 0 else []))


def write_tsv(path, allc, best, w, n, t0):
    """Writes the table of all candidates, and which is best."""
    with open(path, 'w') as f:
        f.write('tag\tk3\tkp\twns\ttns\tpower\tof\topens\tdelta\tslack_nets\tunmatched\tclassed\n')
        f.writelines(f"{c['tag']}\t{c['k3']}\t{c['kp']}\t{c['wns']}\t{c['tns']}\t{c['power']}\t{c['of']}\t{c['opens']}"
                    f"\t{c['delta']:+.4f}\t{c.get('slack_nets', '')}\t{c.get('slack_unmatched', '')}\t{c.get('classed', '')}\n" for c in allc)
        f.write(f"# best {best['tag']} delta {best['delta']:+.4f}; weights {w}; endpoints {tl.N_ENDPOINTS or n}"
                f"{' (contest)' if tl.N_ENDPOINTS else ''}; "
                f"{time.time() - t0:.0f} s for {len(allc)} candidates\n")


ELMORE_TAG = r'e[0-9.]+t?d?(?:g\d+)?'  # Part 227: the Elmore stage's tag suffix (K, t with --tree; Part 251: gN;


def fresh_tag(tag):
    """Part 251: tag, or -- when a --reuse row already has it (the Elmore stage re-run from the same parent, Part 250)
    -- tag + gN, the lowest N >= 2 no row has. A shared tag meant a shared route path and scores entry: the new route
    overwrote the one the reused row is restored to, and the reused row's fresh re-score measured the new route."""
    if tag not in tl.RESERVED:
        return tag
    return next(f'{tag}g{k}' for k in itertools.count(2) if f'{tag}g{k}' not in tl.RESERVED)


def refine_start(best, taken):
    """The first refinement round from best (--reuse): one past best's own round (Part 188), and (Part 251) past every
    round of the same strength, source and power term that a reused row has -- a patience run (Part 215) leaves rounds
    after its best, and refining from an Elmore best restarted at 1."""
    m = re.search(r'm(\d+)$', best['tag'])
    start = int(m.group(1)) + 1 if m else 1
    pre = re.escape(tl.tag_of(best, '')) + r'(\d+)$'
    return max([start] + [int(m.group(1)) + 1 for t in taken for m in [re.match(pre, t)] if m])


def is_elmore(c):
    """Part 227: candidate c came from the Elmore stage."""
    return re.search(ELMORE_TAG + '$', c['tag']) is not None and re.match(r'k\d+', c['tag']) is not None


def reused_classes(c, src):
    """The class source an earlier loop routed candidate c with (--reuse, Part 215): a refined candidate (tag ...mK)
    used mergedK.slack, a stage 1-2 one with routed classes base.slack, with input classes the input slack (None).
    Part 227: an Elmore candidate (tag ...eK or ...eKt) was routed with its parent's classes."""
    m = re.search(r'm(\d+)(?:' + ELMORE_TAG + r')?$', c['tag'])
    if m:
        return os.path.join(src, f'merged{m.group(1)}.slack'), 'replace' if c['src'] == 'r' else 'min'
    return (os.path.join(src, 'base.slack') if c['src'] == 'r' else None), 'replace'


def read_loop_table(src, work):
    """An earlier loop's candidates (SRC/refine.tsv, else loop.tsv), their files taken from SRC and their routes placed in
    WORK; and its endpoint count."""
    rows, n = [], None
    tsv = os.path.join(src, 'refine.tsv')
    for line in open(tsv if os.path.exists(tsv) else os.path.join(src, 'loop.tsv')):
        if line.startswith('# best'):
            n = int(re.search(r'endpoints (\d+)', line).group(1))
        elif not line.startswith('tag\t') and line.strip():
            f = line.rstrip('\n').split('\t')
            if timing_loop_swap.is_swap(f[0]):  # Part 310: made again from this run's answer
                continue
            m = re.match(r'k\d+([ri])', f[0])
            c = {'tag': f[0], 'k3': int(f[1]), 'kp': int(f[2]), 'wns': float(f[3]), 'tns': float(f[4]),
                 'power': float(f[5]), 'of': float(f[6]), 'opens': int(f[7]), 'delta': float(f[8]),
                 'src': m.group(1) if m else '', 'route': os.path.join(work, f[0] + '.route'),
                 'packed': os.path.join(src, f[0] + '.route.xz'), 'orig': os.path.join(src, f[0] + '.route')}
            c['sf'], c['smode'] = reused_classes(c, src)
            rows.append(c)
    return rows, n


def reused_slack(src, best):
    """The slack an earlier loop measured: its latest mergedK.slack, which holds all of it, else its base.slack."""
    base_slack = os.path.join(src, 'base.slack')
    its = [int(m.group(1)) for f in os.listdir(src) for m in [re.match(r'merged(\d+)\.slack$', f)] if m]
    measured = ([os.path.join(src, f'merged{max(its)}.slack')] if its else
                [base_slack] if os.path.exists(base_slack) else [])
    if best['src'] == 'r' and not measured:
        raise SystemExit('timing_loop.py: --reuse: routed classes but no base.slack in ' + src)
    return measured


def stop_on_shared(allc):
    """Part 251: stops if two candidates share a tag or a route path."""
    tags = [c['tag'] for c in allc]
    if len(set(tags)) != len(tags) or len({c['route'] for c in allc}) != len(allc):
        raise SystemExit('timing_loop.py: --reuse: two candidates share a tag or a route path: '
                         + ' '.join(sorted({x for x in tags if tags.count(x) > 1})))


def reuse(d, name, work, src, rounds, t0, ks=()):
    """--reuse SRC: refine an earlier loop's result (SRC/loop.tsv, its route files and base.slack) instead
    of re-running stages 0-2. Writes WORK/refine.tsv. SRC may itself be a refined loop (its refine.tsv and
    its latest mergedK.slack, which holds every slack measured there): rounds then continue from K + 1.
    Part 215: then the Elmore stage at ks from the best; with --refine 0 only the Elmore stage runs (the best's
    route is not unpacked unless it is the answer)."""
    rows, n = read_loop_table(src, work)
    w = tl.weights(os.path.join(d, name + '.cap'))
    tl.RESERVED.update(c['tag'] for c in rows)  # Part 251: no new candidate takes a reused row's tag
    for c in rows:  # loop.tsv prints the change to 4 decimals; recompute it from the full-precision terms
        c['delta'] = tl.delta(c, rows[0], w, n)
    b, best = rows[0], min(rows, key=lambda c: c['delta'])
    if ks and best is not b and best['sf'] and not os.path.exists(best['sf']):  # the Elmore stage reads its classes
        raise SystemExit(f"timing_loop.py: --reuse: no class file {best['sf']} for {best['tag']}")
    if rounds > 0:
        tl.unpack(best)
    measured = reused_slack(src, best)
    new = tl.refine(d, name, work, b, best, measured, w, n, rounds, refine_start(best, tl.RESERVED)) if rounds > 0 else []
    if ks:  # Part 215: the Elmore stage at the best so far -- Part 227: the best that is not itself an Elmore
        # candidate, as a fresh loop does (an Elmore candidate's best would put its tag and K into the new ones')
        base = min((c for c in rows + new if not is_elmore(c)), key=lambda c: c['delta'])
        new += tl.elmore(d, name, work, b, base, w, n, ks)
        tl.prune(new, min(rows + new, key=lambda c: c['delta']))
    allc = rows + new
    stop_on_shared(allc)
    top = timing_loop_swap.finish(d, name, work, allc, b, w, n)  # fresh numbers (Part 227), then layer swaps (Part 310)
    write_tsv(os.path.join(work, 'refine.tsv'), allc, top, w, n, t0)
    print(f"{name}: reused {best['tag']} {best['delta']:+.4f} -> best {top['tag']} {top['delta']:+.4f}, "
          f"{len(new)} new, {time.time() - t0:.0f} s", flush=True)
    return top


def run_reuse(d, name, work, opts, rounds, t0, ks, out):
    """--reuse: refine an earlier loop's result instead of running stages 0-2."""
    if tl.ACTIVITY:  # Part 245: the earlier loop's multipliers (Part 257: check_run refuses a loop without them)
        print(f"{name}: activity multipliers: {tl.POWER_MULT} (the earlier loop's)", flush=True)
    # Part 215: --refine 0 with --reuse skips refinement (it ran one round before), so only the Elmore stage runs
    top = tl.reuse(d, name, work, os.path.abspath(opts['--reuse']), rounds, t0, ks)
    if out:
        tl.unpack(top)
        shutil.copyfile(top['route'], out)


def stage_unbiased(d, name, work, mode):
    """Stage 0: the unbiased route, the power multipliers made from it, and the class sources (routed slack and input slack).
    Returns (the unbiased candidate, the class sources)."""
    b = tl.route(d, name, work, 'base', 0, 0)
    if tl.ACTIVITY:  # Part 245: before any candidate with the power term
        tl.POWER_MULT = tl.activity_mult(d, name, work, b)
        manifest.MANIFEST_NOW['power'] = {'file': tl.POWER_MULT, 'sha256': manifest.sha256_file(tl.POWER_MULT)}  # Part 257: what was made
        manifest.write_manifest(work, manifest.MANIFEST_NOW)
    srcs = {}
    if mode in ('both', 'routed'):  # stage 0: the unbiased route scored, its failing-path nets' slack measured
        srcs['r'] = tl.sta_slack(d, name, b, work, tl.net_index(os.path.join(d, name + '.net')))
    if mode in ('both', 'input'):
        srcs['i'] = None  # the input pin slack
    if 'r' in srcs:
        tl.pack(b)  # --lean: the unbiased route is not read again
    b['delta'], b['src'] = 0.0, ''
    return b, srcs


def stage_classes(d, name, work, b, srcs, w):
    """Stage 1: the timing-strength ladder for each class source. Returns (candidates, endpoint count, best so far)."""
    if tl.LEAN:  # one class source per session; the best so far stays unpacked
        s1, n, best = [], None, b
        for t, sf in srcs.items():
            g = [dict(tl.route(d, name, work, f'k{k}{t}', k, 0, sf), src=t) for k in tl.K3_LADDER]
            m = tl.sta(d, name, ([b] if 'wns' not in b else []) + g)  # b: scored with the first group if not by stage 0
            if n is not None and m != n:
                raise SystemExit(f'timing_loop.py: endpoint count {m} != {n}')
            n = m
            for c in g:
                c['delta'] = tl.delta(c, b, w, n)
            s1 += g
            best = min([b] + s1, key=lambda c: c['delta'])
            tl.prune([b] + s1, best)
    else:
        s1 = [dict(tl.route(d, name, work, f'k{k}{t}', k, 0, sf), src=t) for t, sf in srcs.items() for k in tl.K3_LADDER]
        n = tl.sta(d, name, ([b] if 'wns' not in b else []) + s1)
        for c in s1:
            c['delta'] = tl.delta(c, b, w, n)
        best = min([b] + s1, key=lambda c: c['delta'])
    return s1, n, best


def stage_power(d, name, work, b, s1, best, srcs, w, n):
    """Stage 2: the power-term ladder at the best class source. Returns (all candidates so far, best)."""
    sf = srcs.get(best['src']) if best['src'] else srcs.get('r')
    s2 = [dict(tl.route(d, name, work, f'k{best["k3"]}{best["src"]}p{kp}', best['k3'], kp, sf), src=best['src'])
          for kp in tl.KP_LADDER]
    tl.sta(d, name, s2)
    for c in s2:
        c['delta'] = tl.delta(c, b, w, n)
    allc = [b] + s1 + s2
    best = min(allc, key=lambda c: c['delta'])
    tl.prune(allc, best)
    return allc, best
