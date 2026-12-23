#!/usr/bin/env python3
"""session_smoke.py -- a few minutes' check, before a long timing loop, that this machine's OpenROAD builds run every
measurement the loop makes on a small design without crashing, and agree with each other (HISTORY_COST_SWEEP.md
Part 243: a session-script bug crashed the cloud's mempool_cluster loop after 2.5 hours; ariane shows it in 75 s).

  python3 gr/session_smoke.py DESIGN_DIR WORK_DIR [--session OPENROAD | --no-session] [--slack-bands N]  |  --selftest

The design is routed twice with timing_loop.py's own route() (unbiased, then with the power term kp 1), then measured
as the loop measures, with the loop's slack bands (--slack-bands N; Part 258: an exported SLACK_BANDS no longer
reaches the scripts and is refused):
  session (unless --no-session): LOAD the first route, SCORE, SLACK; REPLACE with the second (only its changed nets),
           SCORE, SLACK -- every command the loop's long-lived session runs;
  fresh:   timing_slack.tcl on both routes with the original build, as `--no-session` and confirm_fresh() do.
Passes when nothing fails and, per route, the session finds the same failing nets as the fresh session with every
slack within 1.5e-6 ns (the printed digit; incremental timing after REPLACE can move it), TNS and WNS within 1e-6
relative and power within 1e-4 (confirm_fresh()'s tolerances). Exit 0 pass, 1 fail.
WORK_DIR must not contain a space (OpenROAD sources its script unquoted).
"""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import timing_loop as tl

TOL = {'tns': 1e-6, 'wns': 1e-6, 'power': 1e-4}
# a net's slack is printed to 1e-6 ns; after REPLACE the session's incremental timing can differ from a fresh session's
# in that last digit (visible ariane, Mac: 44 of 12529 nets by 1e-6 ns), as Part 227 saw in TNS (<= 3e-7 relative)
SLACK_TOL = 1.5e-6


def agree(a, b):
    """Problems between two measurements of one route (dicts with tns / wns / power and raw: the slack file)."""
    bad = []
    for k, t in TOL.items():
        if abs(a[k] - b[k]) > t * max(abs(a[k]), 1e-12):
            bad.append(f'{k} {a[k]} vs {b[k]}')
    sa, sb = slacks(a['raw']), slacks(b['raw'])
    if set(sa) != set(sb):
        bad.append(f"different failing nets: {len(set(sa) - set(sb))} only in {a['raw']}, "
                   f"{len(set(sb) - set(sa))} only in {b['raw']}")
    else:
        far = [n for n in sa if abs(sa[n] - sb[n]) > SLACK_TOL]
        if far:
            n = max(far, key=lambda n: abs(sa[n] - sb[n]))
            bad.append(f'{len(far)} nets\' slack differ by more than {SLACK_TOL} ns (largest: {n} {sa[n]} vs {sb[n]})')
    return bad


def slacks(path):
    """Reads a slack file: net name -> slack."""
    out = {}
    for line in open(path):
        if line.strip():
            n, v = line.rsplit(' ', 1)
            out[n] = float(v)
    return out


def measure(d, name, c, work, idx, tag):
    """Measures one candidate's timing, power and slack."""
    m = dict(c, tag=tag)
    tl.sta_slack(d, name, m, work, idx)
    raw = os.path.join(work, tag + '.slack_names')
    return {'tns': m['tns'], 'wns': m['wns'], 'power': m['power'], 'raw': raw, 'nets': m['slack_nets']}


def check_inputs(d, name, work):
    """Stops on a work folder OpenROAD cannot use or a design without its files; makes the work folder."""
    if ' ' in work:
        sys.exit('session_smoke.py: WORK_DIR must not contain a space (OpenROAD): ' + work)
    os.makedirs(work, exist_ok=True)
    for f in ('.cap', '.net'):
        if not os.path.exists(os.path.join(d, name + f)):
            sys.exit(f'session_smoke.py: no {name}{f} in {d}')


def run(d, work, session_bin):
    """Compares the one-shot scripts and the session on one design."""
    d = os.path.abspath(d.rstrip('/'))
    name = os.path.basename(d)
    work = os.path.abspath(work)
    check_inputs(d, name, work)
    idx = tl.net_index(os.path.join(d, name + '.net'))
    routes = [tl.route(d, name, work, 'smoke_base', 0, 0), tl.route(d, name, work, 'smoke_kp1', 0, 1)]
    got = {}
    if session_bin:
        tl.SESSION_BIN = session_bin
        for c in routes:  # LOAD, SCORE, SLACK; then REPLACE, SCORE, SLACK
            got[(c['tag'], 'session')] = measure(d, name, c, work, idx, c['tag'] + '_session')
        tl.SESSION.close()
        tl.SESSION, tl.SESSION_BIN = None, None
    for c in routes:
        got[(c['tag'], 'fresh')] = measure(d, name, c, work, idx, c['tag'] + '_fresh')
    bad = []
    for c in routes:
        f = got[(c['tag'], 'fresh')]
        print(f"{name}: {c['tag']}: fresh tns {f['tns']} wns {f['wns']} power {f['power']}, {f['nets']} failing nets")
        if session_bin:
            s = got[(c['tag'], 'session')]
            bad += [f"{c['tag']}: {p}" for p in agree(s, f)]
    if session_bin and not bad:
        print(f'{name}: the session (LOAD, REPLACE, SCORE, SLACK) agrees with fresh sessions on both routes')
    for b in bad:
        print('session_smoke.py: FAIL:', b)
    print('session_smoke:', 'FAIL' if bad else 'PASS', flush=True)
    return not bad


def selftest():
    """The self test: the comparison, on made-up measurements."""
    import tempfile
    t = tempfile.mkdtemp()
    a, b, c = (os.path.join(t, x) for x in 'abc')
    open(a, 'w').write('n1 -0.5\nn2 -0.1\n')
    shutil.copyfile(a, b)
    open(c, 'w').write('n1 -0.5\nn2 -0.2\n')
    m = {'tns': -100.0, 'wns': -0.5, 'power': 2.0, 'raw': a}
    ok = agree(m, dict(m, raw=b)) == []
    ok &= agree(m, dict(m, tns=-100.00005, raw=b)) == []          # 5e-7 relative: inside
    ok &= len(agree(m, dict(m, tns=-100.001, raw=b))) == 1       # 1e-5 relative: outside
    ok &= len(agree(m, dict(m, power=2.001, raw=b))) == 1        # 5e-4 relative: outside
    ok &= len(agree(m, dict(m, raw=c))) == 1                     # one slack differs by 0.1 ns
    open(c, 'w').write('n1 -0.500001\nn2 -0.1\n')
    ok &= agree(m, dict(m, raw=c)) == []                         # 1e-6 ns: the printed digit, inside
    open(c, 'w').write('n1 -0.5\nn3 -0.1\n')
    ok &= len(agree(m, dict(m, raw=c))) == 1                     # a different failing net
    print('session_smoke selftest', 'PASS' if ok else 'FAIL')
    return ok


if __name__ == '__main__':
    a = sys.argv[1:]
    if a == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    session_bin: str | None = tl.OPENROAD_INC
    if '--no-session' in a:
        a.remove('--no-session')
        session_bin = None
    if '--session' in a:
        k = a.index('--session')
        session_bin = a[k + 1]
        del a[k:k + 2]
    if 'SLACK_BANDS' in os.environ:  # Part 258: OpenROAD gets a clean environment; it would be dropped unseen
        sys.exit(f"session_smoke.py: SLACK_BANDS={os.environ['SLACK_BANDS']} is set in the environment, which no longer "
                 f"reaches the slack scripts (Part 258): give --slack-bands {os.environ['SLACK_BANDS']} instead")
    if '--slack-bands' in a:
        k = a.index('--slack-bands')
        if k + 1 >= len(a) or not a[k + 1].isdigit() or int(a[k + 1]) < 1:
            sys.exit('session_smoke.py: --slack-bands takes a band count >= 1')
        tl.SLACK_HELPERS = {'SLACK_BANDS': a[k + 1]}
        del a[k:k + 2]
    if len(a) != 2:
        sys.exit(__doc__)
    for b in [tl.OPENROAD, tl.ROUTER, tl.EVALUATOR] + ([session_bin] if session_bin else []):
        if not os.access(b, os.X_OK):
            sys.exit(f'session_smoke.py: not executable: {b}')
    sys.exit(0 if run(a[0], a[1], session_bin) else 1)
