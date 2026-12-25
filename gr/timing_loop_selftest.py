"""timing_loop_selftest.py -- the self-test that `timing_loop.py` runs on its self-test flag, split out of timing_loop.py in Part 286 (batch c8, 2026-12-21).

Not a program of its own: timing_loop.py imports it and sets `tl` to itself, and every name this part takes from the
main module, or that a test replaces at run time, is read as `tl.NAME` so a replacement reaches it.
"""

import contextlib
import filecmp
import io
import os
import re
import shutil
import subprocess
import sys
import time

import settings_env
import timing_loop_manifest as manifest
import timing_loop_swap
import timing_loop_stages as stages

tl = None  # the main module, set by timing_loop.py when it imports this part


@contextlib.contextmanager
def replaced(**names):
    """Gives names of the main module other values for the length of a `with` block, then puts the old ones back."""
    was = {k: getattr(tl, k) for k in names}
    try:
        for k, v in names.items():
            setattr(tl, k, v)
        yield
    finally:
        for k, v in was.items():
            setattr(tl, k, v)


class ScriptedLoop:
    """Refinement's stand-ins for the router and OpenROAD: routes and sessions that count themselves and give made-up
    numbers, in the folder pw."""

    def __init__(self, pw):
        """Starts with no sessions run."""
        self.pw, self.calls, self.made = pw, {}, 0
        self.power, self.wobble, self.drop = 0.0, None, False

    def slack(self, d_, nm, c, wk_, idx_):  # like sta_slack: reads c's timing and power, and writes its slack
        """Stands in for a slack session: gives the candidate made-up timing and slack."""
        if not (self.drop and c['tag'] != 'k180r'):  # drop: as a resumed slack file whose scores were never saved
            c.update(tns=0.0, wns=0.0, power=self.power * (1 + (self.wobble or 0.0)))
        tl.save(c)
        self.made += 1
        self.calls['slack'] += 1
        f = os.path.join(self.pw, f"s{self.made}.slack")
        open(f, 'w').write(f'# s\n{self.made} -1e-10\n')  # a new net each round, so the classes keep changing
        return f

    def sta(self, d_, nm, cands):
        """Stands in for a timing session over several candidates."""
        self.calls['sta'] += 1
        for c in cands:
            c.update(tns=0.0, wns=0.0, power=self.power)
            tl.save(c)

    def route(self, d_, nm, wk_, tag, *a, **k):  # like route: no timing or power until a session scores it
        """Stands in for the router: writes a route without scores."""
        r = os.path.join(self.pw, tag + '.route')
        open(r, 'w').write(tag)
        return {'tag': tag, 'route': r, 'k3': 180, 'kp': 0}

    def run(self, scores, pat, rounds=12, one=False, **made):
        """Runs the refinement on scripted scores; made: the power, its wobble in slack sessions, dropped scores."""
        self.power, self.wobble, self.drop = made.get('power', 0.0), made.get('wobble'), made.get('drop', False)
        self.made = 0
        self.calls.update(slack=0, sta=0)
        b_ = {'tag': 'base', 'route': os.path.join(self.pw, 'base.route')}
        best_ = {'tag': 'k180r', 'k3': 180, 'kp': 0, 'src': 'r', 'delta': -1.0, 'tns': 0.0, 'wns': 0.0, 'power': self.power,
                 'route': os.path.join(self.pw, 'k180r.route')}
        open(best_['route'], 'w').write('k180r')
        for f in os.listdir(self.pw):
            if f.startswith('merged'):
                os.remove(os.path.join(self.pw, f))
        with replaced(sta_slack=self.slack, route=self.route, sta=self.sta, net_index=lambda f: {}, PATIENCE=pat, ONE_SESSION=one,
                      delta=lambda c, *a: scores[int(re.search(r'm(\d+)$', c['tag']).group(1)) - 1]):
            new = tl.refine('/d', 'des', self.pw, b_, best_, [], None, 1, rounds)
        got = [c['tag'] for c in new], min([best_] + new, key=lambda c: c['delta'])['tag']
        return got + ([c['power'] for c in [best_] + new],) if self.wobble is not None else got


def selftest_scored_power(loop):
    """Which power a candidate keeps when a slack session measures it again: 4e-5 relative apart, the scored value;
    1e-3 apart, a different route, which stops the loop."""
    # 2026-11-23: a slack session whose power moves 4e-5 relative keeps the scored value; 1e-3 is a different route
    tl.CKPT = os.path.join(loop.pw, 'scores.jsonl')  # and --resume reads the scored value back, not the slack session's
    p1 = 0.14 * (1 + 4e-5)
    ok = True
    # 2026-11-24, one session: the incoming best is still re-measured (scored value kept); a new route's own session
    # is its score
    for one, power in ((False, 0.14), (True, p1)):
        got = loop.run([-1.1, -1.05], 0, power=0.14, wobble=4e-5, one=one)
        ok &= got == (['k180rm1', 'k180rm2'], 'k180rm1', [0.14, power, power])
        tl.DONE.clear()
        tl.load(tl.CKPT)
        ok &= tl.DONE['k180r']['power'] == 0.14 and tl.DONE['k180rm1']['power'] == power
        tl.DONE.clear()
        os.remove(tl.CKPT)
    tl.CKPT = None
    for one in (False, True):
        try:
            loop.run([-1.1, -1.05], 0, power=0.14, wobble=1e-3, one=one)
            ok = False
        except SystemExit:
            pass
    return ok


def selftest_patience(t):
    """Part 215, --patience and the one-session rounds: refinement on scripted round scores (routing and OpenROAD
    stubbed). Each case runs in both session modes; the decisions must agree, and the session counts must be the
    ones each mode promises."""
    pw = os.path.join(t, 'pat')
    os.makedirs(pw)
    loop = ScriptedLoop(pw)
    run, calls = loop.run, loop.calls
    ok = selftest_scored_power(loop)
    sc = [-1.1, -1.05, -1.08, -1.09, -1.2, -1.15, -1.1, -1.0, -0.9]  # m1 gains, m2-m4 do not, m5 gains, then none
    cases = [((sc, 0), (['k180rm1', 'k180rm2'], 'k180rm1')),  # patience 0: the first round without gain stops it
             ((sc, 2), (['k180rm1', 'k180rm2', 'k180rm3', 'k180rm4'], 'k180rm1')),
             ((sc, 3), ([f'k180rm{i}' for i in range(1, 10)], 'k180rm5')),  # m6-m8 go on, m9 stops it
             ((sc, 3, 6), ([f'k180rm{i}' for i in range(1, 7)], 'k180rm5'))]  # the round cap still binds
    for args, want in cases:
        r = len(want[0])  # rounds run
        ok &= run(*args) == want and calls == {'slack': r, 'sta': r}  # two sessions: the last route's slack unmeasured
        ok &= run(*args, one=True) == want and calls == {'slack': r + 1, 'sta': 0}  # one per round, plus the best's
        ok &= run(*args, one=True, drop=True) == want and calls == {'slack': r + 1, 'sta': r}  # --resume: scored anyway
    return ok


def selftest_elmore_tags():
    """Part 227: an Elmore candidate's class file is its parent's; is_elmore tells the stage's candidates apart."""
    src = '/x'
    ok = stages.reused_classes({'tag': 'k180rp1m8e70', 'src': 'r'}, src) == ('/x/merged8.slack', 'replace')
    ok &= stages.reused_classes({'tag': 'k180rp1m8e70t', 'src': 'r'}, src) == ('/x/merged8.slack', 'replace')
    ok &= stages.reused_classes({'tag': 'k180im1e35', 'src': 'i'}, src) == ('/x/merged1.slack', 'min')
    ok &= stages.reused_classes({'tag': 'k540re140', 'src': 'r'}, src) == ('/x/base.slack', 'replace')
    ok &= stages.reused_classes({'tag': 'k180rp1m8', 'src': 'r'}, src) == ('/x/merged8.slack', 'replace')
    ok &= [stages.is_elmore({'tag': t}) for t in ('k180rp1m8e70', 'k540re2.5t', 'k180rp1m8', 'base', 'k20i')] == \
        [True, True, False, False, False]
    print('timing_loop elmore tags:', 'pass' if ok else 'FAIL')
    return ok


class ElmoreStage:
    """The Elmore stage run with stand-ins that note what it routed (routed) and which gradient each build got (cmds)."""

    def __init__(self, t):
        """Works in folders under t."""
        self.t, self.routed, self.cmds = t, [], []

    def route(self, d_, nm, wk_, tag, k3, kp, *a, **k):
        """Stands in for the router: notes the tag it was asked for."""
        self.routed.append(tag)
        return {'tag': tag, 'k3': k3, 'kp': kp, 'route': os.path.join(wk_, tag + '.route'), 'of': 1.0, 'opens': 0}

    def sta(self, d_, nm, cands):
        """Stands in for a timing session: gives every candidate the same scores."""
        for c in cands:
            c.update(wns=-1.0, tns=-5.0, power=1.0)
        return 10

    def cmd(self, d_, sf, sm, rows, K, kp, tree=None, grad=None):
        """Stands in for the Elmore command: notes grad; its command makes empty files."""
        self.cmds.append(grad)
        return [sys.executable, '-c', f'open({rows!r}, "w"); {tree!r} and open({tree!r}, "w")']

    def run(self, folder, gfile, lean=False, only=False):
        """Runs the stage at K 70 with the gradient file gfile; returns (tags routed, gradients built with, tags returned)."""
        self.routed.clear()
        self.cmds.clear()
        b = {'tag': 'base', 'k3': 0, 'kp': 0, 'wns': -1.0, 'tns': -9.0, 'power': 1.0, 'of': 1.0, 'delta': 0.0}
        best = {'tag': 'k540r', 'k3': 540, 'kp': 0, 'src': 'r', 'sf': None, 'smode': 'replace', 'delta': -1.0,
                'route': os.path.join(self.t, 'k540r.route')}
        wk = os.path.join(self.t, folder)
        os.makedirs(wk, exist_ok=True)
        with replaced(route=self.route, sta=self.sta, elmore_cmd=self.cmd, ELMORE_GIVEN=True, TREE=True, GRAD=0.05,
                      LEAN=lean, GRAD_ONLY=only, grad_file=lambda d_, wk_, n_: gfile):
            out = tl.elmore('/x/d', 'des', wk, b, best, [-1, -10, 1, 1e-8], 10, [70.0])
        return self.routed, self.cmds, [c['tag'] for c in out]


def selftest_grad_options(t):
    """Part 254: which command lines get --grad-ref-min, which designs the gradient ladder, and a failing gradient."""
    ok = tl.GRAD_REF_MIN == 0.1  # the default since 2026-12-12
    args = '/d', None, 'replace', '/r', 70, 0, '/t'
    ok &= tl.elmore_cmd(*args, '/g')[-4:] == ['--grad', '/g', '--grad-ref-min', '0.1']
    ok &= '--grad-ref-min' not in tl.elmore_cmd(*args)
    with replaced(GRAD_REF_MIN=0.0):
        ok &= '--grad-ref-min' not in tl.elmore_cmd(*args, '/g')
    # Part 254 (the user, 2026-12-12): no gradient ladder on the mempool_group / mempool_cluster designs unless asked
    ok &= not tl.grad_wanted('/x/blind/mempool_group', {}) and not tl.grad_wanted('/x/visible/mempool_cluster/', {})
    ok &= tl.grad_wanted('/x/blind/mempool_group', {'--grad': None})
    ok &= tl.grad_wanted('/x/visible/mempool_cluster', {'--grad-only': None})
    ok &= tl.grad_wanted('/x/blind/mempool_tile_wrap', {}) and tl.grad_wanted('/x/visible/ariane', {})
    ok &= not tl.grad_wanted('/x/visible/ariane', {'--no-grad': None}) and tl.grad_wanted(None, {})
    with replaced(GRAD=0.05):  # the real grad_file on a folder with no design: a warning and None, never an exception
        ok &= tl.grad_file(os.path.join(t, 'nodesign'), t, 10) is None
    return ok


def selftest_grad_beside(t):
    """Part 253 (the user, 2026-12-12: standard): the Elmore stage runs its ladder with the slack classes' weights and
    again with the arc gradient's -- the second ladder's tags end in d and only its elmore_rows.py calls get --grad --
    in both scoring modes; without a gradient (--no-grad, or grad_arcs.py failing) only the first runs, and a failing
    gradient warns instead of stopping the loop."""
    stage = ElmoreStage(t)
    both, slack_only = ['k540re70t', 'k540re70td'], ['k540re70t']
    ok = True
    for lean in (False, True):
        ok &= stage.run(f'gb_{lean}', '/x/g', lean=lean) == (both, [None, '/x/g'], both)
    ok &= stage.run('gb_none', None) == (slack_only, [None], slack_only)  # no gradient: the slack ladder all the same
    ok &= stage.run('gb_only', '/x/g', only=True) == (['k540re70td'], ['/x/g'], ['k540re70td'])  # Part 254: --grad-only
    ok &= stage.run('gb_only2', None, only=True) == (slack_only, [None], slack_only)
    ok &= selftest_grad_options(t)
    print('timing_loop grad beside:', 'pass' if ok else f'FAIL {stage.routed} {stage.cmds}')
    return ok


def earlier_loop(t):
    """Writes a small design and an earlier loop on it whose best is an Elmore candidate; returns (loop, new work, design)
    folders."""
    src, wk, dd = os.path.join(t, 'rt_src'), os.path.join(t, 'rt_wk'), os.path.join(t, 'des2')
    for f in (src, wk, dd):
        os.makedirs(f, exist_ok=True)
    open(os.path.join(dd, 'des2.cap'), 'w').write('x\n1 1 -1 -10 2 1e-8\n')
    open(os.path.join(src, 'merged11.slack'), 'w').write('# m\n1 -1e-10\n')
    open(os.path.join(src, 'merged10.slack'), 'w').write('# m\n1 -1e-10\n')
    open(os.path.join(src, 'k540rp1m10e560.route'), 'w').write('A\n')  # the earlier loop's answer, left unpacked
    open(os.path.join(src, 'loop.tsv'), 'w').write(
        'tag\tk3\tkp\twns\ttns\tpower\tof\topens\tdelta\n'
        'base\t0\t0\t-1\t-100\t2\t10\t0\t+0\n'
        'k540rp1m10\t540\t1\t-1\t-60\t2\t10\t0\t-4\n'
        'k540rp1m11\t540\t1\t-1\t-61\t2\t10\t0\t-3.9\n'  # a patience round after the best
        'k540rp1m10e560\t540\t1\t-1\t-50\t2\t10\t0\t-5\n# best k540rp1m10e560 delta -5; weights x; endpoints 100; 1 s\n')
    return src, wk, dd


def reuse_elmore(src, wk, dd):
    """Runs --reuse with the Elmore stage at K 560 on earlier_loop's folders, router and OpenROAD stubbed; returns the
    answer and the tags routed."""
    score = {'A\n': -50.0, 'B\n': -55.0}  # what OpenROAD would measure on each route's content (B is worse)
    routed = []

    def fake_route(d_, nm, wk_, tag, k3, kp, *a, **k):
        """Stands in for the router: writes a small route."""
        p = os.path.join(wk_, tag + '.route')
        open(p, 'w').write('B\n')
        routed.append(tag)
        return {'tag': tag, 'k3': k3, 'kp': kp, 'route': p, 'of': 10.0, 'opens': 0}

    def fake_sta(d_, nm, cands):
        """Stands in for a timing session: scores each route by its text."""
        for c in cands:
            tl.unpack(c)
            c.update(wns=-1.0, tns=score[open(c['route']).read()], power=2.0, by_session=bool(tl.SESSION_BIN))
            tl.save(c)
        return 100
    try:
        with replaced(route=fake_route, sta=fake_sta, CKPT=os.path.join(wk, 'scores.jsonl'), SESSION_BIN='/x/openroad_inc',
                      ELMORE_GIVEN=True, TREE=False, GRAD=None, elmore_cmd=lambda d_, sf, sm, rows, K, kp, tree=None, grad=None:
                      [sys.executable, '-c', 'open(%r, "w")' % rows]):
            return tl.reuse(dd, 'des2', wk, src, 0, time.time(), [560.0]), routed
    finally:
        tl.DONE.clear()
        tl.RESERVED.clear()


def selftest_reuse_tags(t):
    """Part 251: --reuse with the Elmore stage re-run from the same parent (Part 250) made a new candidate under a reused
    row's tag: both shared one route path (the new route overwrote where the reused one is restored) and one scores
    entry (the reused row took the new one's by_session, and its "fresh" re-score measured the new route). Here the
    reused row A is the better one: it must stay the answer, with its own route, and the new candidates must get tags
    no reused row has -- in the Elmore stage and in refinement's rounds (a patience run leaves rounds after its best)."""
    src, wk, dd = earlier_loop(t)
    top, routed = reuse_elmore(src, wk, dd)
    reused = {'base', 'k540rp1m10', 'k540rp1m11', 'k540rp1m10e560'}
    ok = len(routed) == 1 and routed[0] not in reused and stages.is_elmore({'tag': routed[0]})
    tl.unpack(top)  # as main() does before copying the answer to --out
    ok &= top['tag'] == 'k540rp1m10e560' and top['tns'] == -50.0 and open(top['route']).read() == 'A\n'
    rows = [ln.split('\t')[0] for ln in open(os.path.join(wk, 'refine.tsv')) if not ln.startswith(('#', 'tag\t'))]
    ok &= len(rows) == len(set(rows)) == 5
    # refinement from a reused best numbers its rounds past every reused round of the same strength and power term
    ok &= stages.refine_start({'tag': 'k540rp1m10', 'k3': 540, 'src': 'r', 'kp': 1}, reused) == 12
    ok &= stages.refine_start({'tag': 'k540rp1m10e560', 'k3': 540, 'src': 'r', 'kp': 1}, reused) == 12
    ok &= stages.refine_start({'tag': 'k540rp1m10', 'k3': 540, 'src': 'r', 'kp': 1}, {'k540rp1m10'}) == 11
    ok &= stages.refine_start({'tag': 'k20i', 'k3': 20, 'src': 'i', 'kp': 0}, {'k20i', 'k540rp1m3'}) == 1
    print('timing_loop reuse tags:', 'pass' if ok else f'FAIL (routed {routed}, top {top["tag"]} {top["tns"]}, rows {rows})')
    return ok


def selftest_session_script():
    """Part 227: timing_server.tcl loads the design exactly as timing_slack.tcl does (its lines from DESIGN_NAME to
    setRC.tcl are the slack script's, line for line), and walks the failing paths with the same steps."""
    def block(path):
        """The design-loading lines of a script."""
        lines = open(path).read().split('\n')
        i = next(k for k, ln in enumerate(lines) if ln.startswith('set DESIGN_NAME'))
        j = next((k for k, ln in enumerate(lines) if ln.startswith('source') and 'NanGate45/setRC' in ln), len(lines))
        return lines[i:j + 1]
    srv, slk = open(tl.SERVER_TCL).read(), open(tl.SLACK_TCL).read()
    ok = block(tl.SERVER_TCL) == block(tl.SLACK_TCL)
    for key in ('find_timing_paths -path_delay max -group_count 100000000 -endpoint_count 1 -slack_max 0.0',
                '-slack_min [lindex $edges $i] -slack_max [lindex $edges [expr {$i + 1}]]]',
                'set key "[get_full_name [get_property $p endpoint]] [get_property $p endpoint_clock]"',
                'if {![dict exists $worst $nm] || $s < [dict get $worst $nm]} { dict set worst $nm $s }',
                'lappend edges [expr {$wns_ui / pow(2.0, $k)}]'):
        ok &= key in srv and key in slk
    # Part 243: with_output_to_variable around report_power frees a temporary-string slot OpenSTA hands out again
    # (heap-use-after-free; the cloud session crashed on it), so the session writes its reports through the file redirect
    code = '\n'.join(ln.split('#')[0] for ln in srv.split('\n'))
    ok &= 'with_output_to_variable' not in code and 'sta::redirect_file_begin' in code
    # Part 243: `get_property ... points` leaks one unowned PathRef per point, every walk (~30 GB per walk on
    # mempool_cluster): the session walks `[$p path] pins` up to `startpoint` instead
    ok &= re.search(r'get_property\s+\S+\s+points', code) is None and '[$p path] pins' in code
    print('timing_loop session script:', 'pass' if ok else 'FAIL')
    return ok


BASE_MANIFEST = {'design': {'name': 'x'}, 'router': 'r1', 'router_settings': {'A': '1'}, 'openroad': 'o', 'evaluator': 'e',
                 'scripts': {'s.py': 'h1'}, 'endpoints': None, 'power': 'uniform', 'rows_activity': False,
                 'grad': {'gamma': 0.05, 'ref_min': 0.1}, 'refine': 48, 'patience': 3, 'lean': False, 'session': None,
                 'two_sessions': False, 'k3': [20, 180, 540], 'classes': 'both', 'elmore': [35.0], 'tree': True,
                 'grad_on': True, 'grad_only': False}
GRAD_2 = {'grad': {'gamma': 0.1, 'ref_min': 0.1}}
# Resume checks on BASE_MANIFEST: (changes to the earlier run's, to this run's, the kind of candidate cached, words of
# the one problem expected; none expected if empty)
RESUME_CASES: tuple[tuple[dict, dict, str, tuple[str, ...]], ...] = (
    ({}, {}, 'power', ()),
    ({}, {}, 'grad', ()),  # Part 297: the same gradient settings with a gradient candidate cached were refused
    ({}, {'router': 'r2'}, 'plain', ('router differs',)),  # another router build
    ({}, {'router_settings': {'A': '2', 'B': '3'}}, 'plain', ('A 1 -> 2', 'B unset -> 3')),  # a leaked or changed setting
    ({}, {'power': 'activity'}, 'power', ('power differs',)),  # Part 256's clash, other way round
    ({'power': 'activity'}, {'power': 'uniform'}, 'power', ('power differs',)),  # --no-activity on an activity run (item 2)
    ({'power': {'file': '/a', 'sha256': 'h'}}, {'power': {'file': '/b', 'sha256': 'h2'}}, 'power', ('power differs',)),
    ({'power': {'file': '/a', 'sha256': 'h'}}, {'power': {'file': '/b', 'sha256': 'h'}}, 'power', ()),  # same file
    ({}, {'rows_activity': True}, 'power', ('rows_activity differs',)),  # item 2: --rows-activity toggled
    ({}, {'rows_activity': True}, 'plain', ()),
    ({}, GRAD_2, 'grad', ('grad differs',)),  # item 1
    ({}, GRAD_2, 'plain', ()),
    ({'scripts': {'s.py': 'h0'}}, {}, 'plain', ('s.py changed',)),
)
CACHED = {'plain': {'base': 0, 'k20i': 0}, 'power': {'base': 0, 'k20i': 0, 'k20ip1': 1},
          'grad': {'base': 0, 'k20i': 0, 'k20im1e35td': 0}}


def selftest_manifest_compare():
    """Part 257: the resume check (compare_manifest) on made-up manifests: each field that must match, the allowed changes, a reseeded legacy folder."""
    base, ok = BASE_MANIFEST, True
    for old, new, cached, words in RESUME_CASES:
        pr, no = manifest.compare_manifest({**base, **old}, {**base, **new}, CACHED[cached], set())
        good = len(pr) == (1 if words else 0) and all(w in pr[0] for w in words)
        if not good:
            print(f'timing_loop resume check: {old} -> {new} with {cached} candidates cached gave {pr}')
        ok &= good
    kp0, kp1 = CACHED['plain'], CACHED['power']
    ok &= manifest.compare_manifest(base, dict(base), kp1, set()) == ([], [])
    pr, no = manifest.compare_manifest(base, {**base, 'router': 'r2'}, kp0, {'router'})
    ok &= pr == [] and any('allowed by --allow-changed router' in x for x in no)
    pr, no = manifest.compare_manifest(base, {**base, 'power': 'activity'}, kp0, set())  # nothing cached that it applies
    ok &= pr == [] and any(x.startswith('power:') for x in no)  # to: allowed, noted
    reseeded = {f: 'unrecorded' for f in manifest.MUST if f not in ('power', 'rows_activity', 'grad')}
    reseeded.update(power=None, rows_activity=None, grad=None)
    pr, no = manifest.compare_manifest(reseeded, {**base, 'power': 'activity'}, kp0, set())  # a reseeded legacy folder
    ok &= len(pr) == len(manifest.MUST) - 3 and all('cannot be verified' in x for x in pr)
    pr, no = manifest.compare_manifest(reseeded, {**base, 'power': 'activity'}, kp0, set(), True)
    ok &= pr == [] and sum('NOT VERIFIED' in x for x in no) == len(manifest.MUST) - 3
    pr, no = manifest.compare_manifest(base, {**base, 'refine': 4, 'k3': [20]}, kp1, set())  # loop control: allowed, noted
    ok &= pr == [] and sum('changed from' in x for x in no) == 2
    return ok


def selftest_manifest_ignored(t):
    """Part 257: the ignored options and the router-settings listing (from a stand-in router)."""
    ok = True
    # ignored options (logged)
    ig = dict(manifest.ignored_options({'--tree': None, '--refine': '0', '--patience': '2', '--two-sessions': None,
                               '--rows': None, '--grad-gamma': '0.1'}, [], False))
    ok &= set(ig) == {'--tree', '--patience', '--two-sessions', '--rows', '--grad-gamma'}
    ig = dict(manifest.ignored_options({'--grad-ref-min': '0.2'}, [35.0], False))  # a GRAD_SKIP design without --grad
    ok &= 'GRAD_SKIP' in ig.get('--grad-ref-min', '')
    ok &= manifest.ignored_options({'--grad-ref-min': '0.2', '--refine': '4', '--patience': '1'}, [35.0], True) == []
    # the router's settings listing, from a stand-in router
    fake = os.path.join(t, 'fake_router.sh')
    with open(fake, 'w') as f:
        f.write('#!/bin/sh\necho "PD39ROUTE_A   int   a thing  [default: 1]  [set: 7]"\n'
                'echo "PD39ROUTE_B   int   b thing  [default: 2]"\n')
    os.chmod(fake, 0o755)
    ok &= tl.router_settings(fake, dict(os.environ)) == {'PD39ROUTE_A': '7'}
    return ok


def check_run_problems(argv):
    """What check_run prints on stderr for this command line."""
    e = io.StringIO()
    with contextlib.redirect_stderr(e), contextlib.redirect_stdout(io.StringIO()):
        try:
            tl.check_run(argv)
        except SystemExit:
            pass
    return e.getvalue()


def selftest_manifest_check_run(t):
    """Part 257 / 258: check_run's refusals of options that would be ignored or would clash."""
    # check_run's refusals (the rest of its problems -- tools missing on CI -- are ignored here)
    src, design, w = os.path.join(t, 'oldloop'), os.path.join(t, 'des'), os.path.join(t, 'w')
    os.makedirs(src, exist_ok=True)
    open(os.path.join(src, 'loop.tsv'), 'w').write('tag\\n')
    os.makedirs(design, exist_ok=True)
    txt = check_run_problems([design, w, '--reuse', src, '--k3', '20', '--classes', 'input'])
    ok = '--k3 has no effect with --reuse' in txt and '--classes has no effect with --reuse' in txt
    ok &= 'has no activity.mult' in txt  # item 6
    ok &= 'has no activity.mult' not in check_run_problems([design, w, '--reuse', src, '--no-activity'])
    txt = check_run_problems([design, w, '--rows-activity', '--no-activity', '--allow-changed', 'router,bogus',
                              '--accept-unrecorded'])
    ok &= '--rows-activity and --no-activity contradict' in txt and 'got bogus' in txt
    ok &= '--allow-changed applies only to --resume or --reuse' in txt
    ok &= '--accept-unrecorded applies only to --resume or --reuse' in txt
    # Part 258: an exported SLACK_BANDS is refused (it would no longer reach the scripts); --slack-bands is checked
    os.environ['SLACK_BANDS'] = '16'
    try:
        txt = check_run_problems([design, w, '--slack-bands', '0'])
    finally:
        del os.environ['SLACK_BANDS']
    ok &= 'give --slack-bands 16 instead' in txt and "--slack-bands takes a band count >= 1 (got '0')" in txt
    ok &= 'SLACK_BANDS' not in check_run_problems([design, w, '--slack-bands', '16'])
    return ok


def selftest_manifest_environments():
    """Part 258: every candidate's environment is built from nothing and sealed; a script's is built from nothing."""
    ok = True
    # Part 258: every candidate's environment is built from nothing and sealed; a script's is built from nothing
    os.environ['PD39ROUTE_SLOW_PLATEAU'] = '3,1,0'
    try:
        env = settings_env.clean_env(tl.route_env(180, 1, extra={'PD39ROUTE_TIMING_ROWS': 'x.rows'}))
        tenv = tl.tool_env({'DESIGN': 'ariane', 'SLACK_BANDS': '16'})
        notes = manifest.settings_notes()
    finally:
        del os.environ['PD39ROUTE_SLOW_PLATEAU']
    seal = set(env[settings_env.SEAL].split(','))
    ok &= 'PD39ROUTE_SLOW_PLATEAU' not in env and seal == {k for k in env if settings_env.SETTING_SHAPE.match(k)} - \
        {settings_env.SEAL} and {'PD39ROUTE_TIMING_ROWS', 'PD39ROUTE_TIMING_LAYERS', 'PD37ROUTE_THREADS'} <= seal
    ok &= tenv.get('DESIGN') == 'ariane' and tenv.get('SLACK_BANDS') == '16' and settings_env.SEAL not in tenv and \
        not any(settings_env.SETTING_SHAPE.match(k) for k in tenv)
    rec = manifest.candidate_record(tl.route_env(180, 1, extra={'PD39ROUTE_TIMING_ROWS': 'x.rows'}))
    ok &= rec.startswith('record: router ') and 'config @standard.env @standard24.env @fast24.env PD37ROUTE_THREADS=8' in rec \
        and 'PD39ROUTE_TIMING_ROWS=x.rows' in rec and 'PD39ROUTE_TIMING_LAYERS=45.0,90.0,180' in rec
    ok &= any(n.startswith('ignored: PD39ROUTE_SLOW_PLATEAU=3,1,0 in the shell environment') for n in notes) and \
        any(n.startswith('settings: PD5ROUTE_REGION=0 from fast24.env:') for n in notes)
    return ok


def selftest_manifest(t):
    """Part 257: the resume check (compare_manifest), the ignored options, the router-settings listing, and check_run's
    refusals of options that would be ignored or would clash. Each case fails on the code before Part 257."""
    ok = selftest_manifest_compare()
    ok &= selftest_manifest_ignored(t)
    ok &= selftest_manifest_check_run(t)
    ok &= selftest_manifest_environments()
    print('timing_loop manifest:', 'pass' if ok else 'FAIL')
    return ok


def selftest_activity_resume():
    """Part 245: --resume refuses uniform-power scores under the activity term."""
    import tempfile
    keep_done = dict(tl.DONE)
    with tempfile.TemporaryDirectory() as td:
        tl.DONE.clear()
        tl.DONE.update({'k180r': {'kp': 0}, 'k180rp1': {'kp': 1}})
        ok = tl.activity_resume_check(td) is not None and 'k180rp1' in tl.activity_resume_check(td)
        open(os.path.join(td, 'activity.mult'), 'w').close()
        ok &= tl.activity_resume_check(td) is None
        tl.DONE.clear()
        tl.DONE.update({'k180r': {'kp': 0}})
        os.remove(os.path.join(td, 'activity.mult'))
        ok &= tl.activity_resume_check(td) is None
        tl.DONE.clear()
        tl.DONE.update(keep_done)
    return ok


def selftest_power_mult():
    """Part 245 / 253: --power-mult and --grad reach the candidates that use them and no others; --resume refuses uniform-power scores under the activity term."""
    args = '/x/d', None, 'replace', '/x/r', 70
    # Part 245: --power-mult reaches every candidate with the power term on, and no other
    with replaced(POWER_MULT='/x/vmg.mult', ROWS_ACTIVITY=False):
        env = tl.route_env(180, 4)
        ok_pm = env.get('PD39ROUTE_POWER_MULT') == '/x/vmg.mult' and env['PD39ROUTE_POWER_LAYERS'] == '4'
        ok_pm &= 'PD39ROUTE_POWER_MULT' not in tl.route_env(180, 0)
        ok_pm &= '--power-mult' not in tl.elmore_cmd(*args, 1, '/x/t')  # off by default
        tl.ROWS_ACTIVITY = True
        ok_pm &= tl.elmore_cmd(*args, 1, '/x/t')[-2:] == ['--power-mult', '/x/vmg.mult']
        ok_pm &= '--power-mult' not in tl.elmore_cmd(*args, 0)
        tl.POWER_MULT = None
        ok_pm &= 'PD39ROUTE_POWER_MULT' not in tl.route_env(180, 4) and '--power-mult' not in tl.elmore_cmd(*args, 1)
    # Part 253: --grad passes the gradient file to elmore_rows.py, and its tags (...eKtd) are Elmore tags that keep
    # their parent's round (the class source of a reused one)
    ok_pm &= tl.elmore_cmd(*args, 1, '/x/t', '/x/g')[-4:] == ['--grad', '/x/g', '--grad-ref-min', '0.1']  # Part 254: floor 0.1 by default
    ok_pm &= '--grad' not in tl.elmore_cmd(*args, 1, '/x/t')
    ok_pm &= stages.is_elmore({'tag': 'k540rp1m10e70td'}) and stages.is_elmore({'tag': 'k540rp1m10e70tdg2'})
    ok_pm &= stages.reused_classes({'tag': 'k540rp1m10e70td', 'src': 'r'}, '/s') == ('/s/merged10.slack', 'replace')
    if not ok_pm:
        print('timing_loop selftest: --power-mult / --grad FAIL')
    return ok_pm & selftest_activity_resume()


def selftest_merge_slack(t):
    """The merge keeps every net and its worst slack and ignores comments; returns the merged slacks."""
    a, b = os.path.join(t, 'a.slack'), os.path.join(t, 'b.slack')
    open(a, 'w').write('# a\n3 -1.0e-10\n7 -5.0e-10\n')
    open(b, 'w').write('# b\n7 -2.0e-10\n9 -3.0e-10\n\n')
    got = {int(ln.split()[0]): float(ln.split()[1]) for ln in open(tl.merge_slack([a, b], os.path.join(t, 'm')))
           if not ln.startswith('#')}
    return got


def selftest_settle_fresh():
    """Part 247: settle_fresh re-scores the leader; when its fresh numbers drop it behind a rival, the rival is re-scored."""
    # Part 247: settle_fresh re-scores the leader; when its fresh numbers drop it behind a rival, the rival is re-scored
    real_cf, calls = tl.confirm_fresh, []

    def fake_cf(d, name, c):
        """Stands in for the fresh confirmation: shifts the candidate's timing."""
        calls.append(c['tag'])
        c['by_session'] = False
        c['tns'] += {'a': 50.0, 'r': 1.0}[c['tag']]  # a's fresh TNS is worse (higher delta); r's barely moves

    tl.confirm_fresh = fake_cf
    try:
        b0 = {'tag': 'base', 'wns': 0.0, 'tns': 0.0, 'power': 1.0, 'of': 0.0, 'delta': 0.0}
        a = {'tag': 'a', 'wns': 0.0, 'tns': -100.0, 'power': 1.0, 'of': 0.0, 'by_session': True}
        r = {'tag': 'r', 'wns': 0.0, 'tns': -90.0, 'power': 1.0, 'of': 0.0, 'by_session': True}
        w0 = [0.0, 1.0, 0.0, 0.0]  # delta = TNS change: a -100 leads r -90 until a's fresh TNS is -50
        for c in (a, r):
            c['delta'] = tl.delta(c, b0, w0, 1)
        top = tl.settle_fresh('/x', 'x', [b0, a, r], b0, w0, 1)
        ok_sf = top is r and calls == ['a', 'r'] and abs(r['delta'] + 89.0) < 1e-9
    finally:
        tl.confirm_fresh = real_cf
    print('timing_loop settle_fresh:', 'pass' if ok_sf else f'FAIL ({calls}, {top["tag"]})')
    return ok_sf


def selftest_lean(t):
    """--lean: a pruned route is compressed, the kept one is not, and unpack restores it exactly; leaves y.route in t."""
    r1, r2 = os.path.join(t, 'x.route'), os.path.join(t, 'y.route')
    open(r1, 'w').write('net0\n(\n0 0 1 0 5 1\n)\n')
    shutil.copyfile(r1, r2)
    c1, c2 = {'route': r1}, {'route': r2}
    with replaced(LEAN=True):
        tl.prune([c1, c2], c2)
        ok = not os.path.exists(r1) and os.path.exists(r1 + '.xz') and os.path.exists(r2)
        tl.unpack(c1)
        ok &= filecmp.cmp(r1, r2, shallow=False)
    return ok


def selftest_scores_file(t):
    """scores.jsonl: every field round-trips exactly, the latest value wins, the endpoints are kept."""
    tl.CKPT, tl.N_SAVED = os.path.join(t, 'scores.jsonl'), None
    tl.save({'tag': 'k20r', 'k3': 20, 'kp': 0, 'route': os.path.join(t, 'x.route'), 'of': 178597927.0813, 'opens': 0})
    tl.save({'tag': 'k20r', 'wns': -0.28017923, 'tns': -63180.6796875, 'power': 23.466699 + 1e-12})
    tl.save(n=1443997)
    keep_done = dict(tl.DONE)
    tl.DONE.clear()
    tl.N_SAVED = None
    tl.load(tl.CKPT)
    ok = tl.DONE == keep_done and tl.N_SAVED == 1443997 and 'route' not in tl.DONE['k20r']
    ok &= tl.DONE['k20r']['power'] == 23.466699 + 1e-12 and tl.DONE['k20r']['of'] == 178597927.0813
    tl.DONE.clear()
    tl.CKPT, tl.N_SAVED = None, None
    return ok


def selftest_counts(t):
    """Part 215: the slack session's skip counts, and the endpoint count a score is divided by."""
    # from the fixed script's line and from the older one's
    ok = tl.slack_counts('x\nSKIPPEDPATHS 0 BADPOINTS 6278\nSLACKNETS 9263\n') == (0, 6278)
    ok &= tl.slack_counts('SKIPPEDPATHS 6278\n') == (6278, None)
    # --endpoints replaces the measured count in the score change
    b0 = {'wns': -1.0, 'tns': -100.0, 'power': 1.0, 'of': 0.0}
    c0 = {'wns': -1.0, 'tns': -50.0, 'power': 1.0, 'of': 0.0}
    ok &= abs(tl.delta(c0, b0, [0, -1, 0, 0], 10) - -5.0) < 1e-12
    with replaced(N_ENDPOINTS=25):
        ok &= abs(tl.delta(c0, b0, [0, -1, 0, 0], 10) - -2.0) < 1e-12
    # the contest's counts: a blind design's folder, by path or through a symlink; a visible one gets none
    ok &= tl.contest_endpoints('/x/blind/mempool_tile_wrap') == 13350 and tl.contest_endpoints('/x/blind/mempool_group/') == 347869
    ok &= tl.contest_endpoints('/x/visible/mempool_tile_wrap') is None and tl.contest_endpoints('/x/blind/unknown') is None
    os.makedirs(os.path.join(t, 'blind', 'ariane'))
    os.symlink(os.path.join(t, 'blind', 'ariane'), os.path.join(t, 'ariane_link'))
    return ok & (tl.contest_endpoints(os.path.join(t, 'ariane_link')) == 20218)


def selftest_reused_routes(t):
    """--reuse: the class source of an earlier loop's candidate, and a route restored from the loop's copy; needs
    selftest_lean's y.route."""
    ok = stages.reused_classes({'tag': 'k20ip1m1', 'src': 'i'}, '/s') == ('/s/merged1.slack', 'min')
    ok &= stages.reused_classes({'tag': 'k540rm3', 'src': 'r'}, '/s') == ('/s/merged3.slack', 'replace')
    ok &= stages.reused_classes({'tag': 'k180r', 'src': 'r'}, '/s') == ('/s/base.slack', 'replace')
    ok &= stages.reused_classes({'tag': 'k20ip1', 'src': 'i'}, '/s') == (None, 'replace')
    src, r2 = os.path.join(t, 'src'), os.path.join(t, 'y.route')
    os.makedirs(src)
    subprocess.run(['xz', '-k', '-c', r2], stdout=open(os.path.join(src, 'z.route.xz'), 'wb'), check=True)
    c3 = {'route': os.path.join(t, 'z.route'), 'packed': os.path.join(src, 'z.route.xz')}
    tl.unpack(c3)
    ok &= filecmp.cmp(c3['route'], r2, shallow=False) and not os.path.exists(c3['route'] + '.tmp')
    # Part 227: an earlier loop run without --lean left its route uncompressed; a route found nowhere stops the loop
    shutil.copyfile(r2, os.path.join(src, 'v.route'))
    c4 = {'tag': 'v', 'route': os.path.join(t, 'v.route'), 'packed': os.path.join(src, 'v.route.xz'),
          'orig': os.path.join(src, 'v.route')}
    ok &= not os.path.exists(c4['route'])
    tl.unpack(c4)
    ok &= filecmp.cmp(c4['route'], r2, shallow=False)
    try:
        tl.unpack({'tag': 'w', 'route': os.path.join(t, 'w.route'), 'packed': os.path.join(src, 'w.route.xz')})
        ok = False
    except SystemExit:
        pass
    return ok


def selftest_files_and_counts(t):
    """Tags, the lean pack / unpack of routes, the scores file, the slack counts, the endpoint count and the reused classes."""
    ok = tl.tag_of({'k3': 540, 'src': 'r', 'kp': 0}, 1) == 'k540rm1'
    ok &= tl.tag_of({'k3': 180, 'src': 'i', 'kp': 4}, 2) == 'k180ip4m2'
    ok &= selftest_lean(t)
    ok &= selftest_scores_file(t)
    ok &= selftest_counts(t)
    ok &= selftest_reused_routes(t)
    return ok


def selftest_reuse_stage(t):
    """Part 215 / 227: --reuse --refine 0 hands the Elmore stage the strengths it was given and the best's classes; returns whether it held and what the stage saw."""
    ok = True
    # --reuse --refine 0 hands the Elmore stage the strengths it was given and the best's classes (2026-11-21: a
    # local list of merged-file numbers once shadowed the strengths, and blind mempool_cluster was routed at K 1)
    src, wk, dd = os.path.join(t, 'loopsrc'), os.path.join(t, 'wk'), os.path.join(t, 'des')
    for f in (src, wk, dd):
        os.makedirs(f, exist_ok=True)
    open(os.path.join(dd, 'des.cap'), 'w').write('x\n1 1 -1 -10 2 1e-8\n')
    for f in ('merged1.slack', 'merged2.slack'):
        open(os.path.join(src, f), 'w').write('# m\n1 -1e-10\n')
    open(os.path.join(src, 'loop.tsv'), 'w').write(
        'tag\tk3\tkp\twns\ttns\tpower\tof\topens\tdelta\n'
        'base\t0\t0\t-1\t-100\t2\t10\t0\t+0\n'
        'k20ip1m1\t20\t1\t-0.5\t-50\t2\t10\t0\t-1\n# best k20ip1m1 delta -1; weights x; endpoints 100; 1 s\n')
    seen, real = {}, tl.elmore
    tl.elmore = lambda d_, nm, wk_, b_, best_, w_, n_, ks_: seen.update(ks=list(ks_), sf=best_['sf'], tag=best_['tag']) or []
    tl.reuse(dd, 'des', wk, src, 0, time.time(), [35.0, 70.0])
    tl.elmore = real
    tl.RESERVED.clear()
    ok &= seen == {'ks': [35.0, 70.0], 'sf': os.path.join(src, 'merged1.slack'), 'tag': 'k20ip1m1'}
    ok &= not os.path.exists(os.path.join(wk, 'k20ip1m1.route'))  # the best's route is not unpacked for the stage
    return ok, seen


def selftest_elmore_ladder():
    """Part 229: which strengths the Elmore stage tries, and where the tree or the rows are used."""
    ok = True
    # 2026-11-22: the higher strengths are tried at timing strength 540 only, never when --elmore was given
    was, tl.ELMORE_GIVEN = tl.ELMORE_GIVEN, False
    ok &= stages.elmore_ks({'k3': 540}, tl.ELMORE_LADDER) == [35, 70, 140, 280, 560]
    ok &= stages.elmore_ks({'k3': 180}, tl.ELMORE_LADDER) == [35, 70, 140] and stages.elmore_ks({'k3': 540}, []) == []
    ok &= stages.elmore_ks({'k3': 540}, [280, 1000]) == [280, 1000, 560]
    tl.ELMORE_GIVEN = True
    ok &= stages.elmore_ks({'k3': 540}, [35.0]) == [35.0]
    # Part 229: the tree below, the rows at the added 280 / 560; a strength given by --elmore keeps the tree
    tr_was, tl.TREE = tl.TREE, True
    ok &= stages.elmore_plan({'k3': 540}, [280.0, 560.0]) == [(280.0, True), (560.0, True)]
    tl.ELMORE_GIVEN = False
    ok &= stages.elmore_plan({'k3': 540}, tl.ELMORE_LADDER_TREE) == [(35, True), (50, True), (70, True), (100, True),
                                                            (140, True), (280, False), (560, False)]
    ok &= stages.elmore_plan({'k3': 180}, tl.ELMORE_LADDER_TREE) == [(k, True) for k in tl.ELMORE_LADDER_TREE]
    tl.TREE = False
    ok &= stages.elmore_plan({'k3': 540}, tl.ELMORE_LADDER) == [(k, False) for k in [35, 70, 140, 280, 560]]
    tl.TREE = tr_was
    tl.ELMORE_GIVEN = was
    return ok


def selftest():
    """The Part 188 helpers on hand-made files: the merge keeps every net and its worst slack, ignores
    comments, and the refined candidate's tag names its strength, source, power term and round."""
    import tempfile
    t = tempfile.mkdtemp()
    tl.SWAPS_OFF = 'self-test'  # Part 310: only its own test runs the swap stage
    ok_pm = selftest_power_mult()
    got = selftest_merge_slack(t)
    ok = got == {3: -1.0e-10, 7: -5.0e-10, 9: -3.0e-10}
    ok &= ok_pm
    ok &= selftest_settle_fresh()
    ok &= selftest_files_and_counts(t)
    ok_r, seen = selftest_reuse_stage(t)
    ok &= ok_r
    ok &= selftest_elmore_ladder()
    ok &= selftest_patience(t)
    ok &= selftest_elmore_tags()
    ok &= selftest_reuse_tags(t)
    ok &= selftest_grad_beside(t)
    ok &= selftest_session_script()
    ok &= selftest_manifest(t)
    ok &= timing_loop_swap.selftest(replaced)
    print('timing_loop selftest:', 'pass' if ok else f'FAIL {got} {seen}')
    shutil.rmtree(t)
    return ok
