#!/usr/bin/env python3
"""timing_loop.py -- ISPD 2025 with the contest's timing engine in the loop (HISTORY_COST_SWEEP.md Part 134).

The timing bias's best strength differs by design in a way neither the score weights nor wire geometry
predicts (Part 133: weight rules sum -14.1 / -14.4 over ten designs, a geometric estimate leave-one-out
-9.9, the best per design -17.0). So measure it: route the design at several strengths, score every
candidate with the contest's own OpenROAD (timing, power -- one session for all of them) and congestion
evaluator, and keep the best by the contest score's change against the unbiased route.

  python3 gr/timing_loop.py DESIGN_DIR WORK_DIR [--out OUT.route] [--classes both|routed|input]
      [--refine N] [--reuse EARLIER_WORK_DIR] [--router PATH] [--lean] [--resume] [--k3 a,b,c] [--elmore K1,K2,...|0]
      [--endpoints N|measured] [--patience P] [--two-sessions] [--rows] [--power-mult FILE | --no-activity]
      [--session OPENROAD | --no-session] | --selftest

The ISPD 2025 standard flow (2026-10-16). Without OpenROAD, `@standard25.env` is the one-route fallback.
Since 2026-12-10 (the user, Part 245) the power term is weighted per net by switching activity: after the unbiased
route, gr/activity_dump.tcl (one session of the contest's OpenROAD) and gr/power_mult.py write WORK/activity.mult, and
every candidate with the power term on gets PD39ROUTE_POWER_MULT (visible mempool_group -9.40 -> -15.99, blind -2.04 ->
-3.04). `--no-activity` gives the uniform term back; `--power-mult FILE` uses FILE instead of making one.
`--rows-activity` (Part 250, off by default) also scales the Elmore rows' power term per net; measured no gain.

DESIGN_DIR holds <name>.cap/.net/.def/.sdc (the name is the folder's). Stage 1: unbiased plus top-class
timing strengths k3 in K3_LADDER (classes k3/4, k3/2, k3; power off; absolute, not weight-scaled).
Stage 0 (Part 134): the unbiased route is scored and OpenROAD measures its slack on every failing
endpoint's worst path. Stage 1 runs the ladder twice: classes from that routed slack (PD39ROUTE_TIMING_SLACK,
replace mode: other nets unclassed; tag suffix r) and from the input pin slack (suffix i) -- neither wins
everywhere (routed: visible ariane -3.31 vs -2.27; input: blind mempool_tile_wrap -1.15 vs -0.21, whose
unbiased route seemed to fail on only 665 nets -- Part 215: a slack-script bug dropped 81% of its failing paths;
fixed, 9263 nets, and routed classes win there too). `--classes routed|input` runs one. Stage 2: at the best, the power
term at KP_LADDER with the same classes. Stage 3 (Part 188, default since 2026-11-06; `--refine N`, 0 = off,
default 2, 12 since 2026-11-20, 24 then 48 since 2026-11-24, Parts 215-216): sticky re-classification -- the best route's own failing-path
slack merged with every slack measured before (per net, the worst), and a re-route at the best's setting, while it gains (ten
designs -23.97 -> -25.11, none worse). Since 2026-11-24 (`--patience P`, default 3; 0 = the old rule) a round without gain
does not stop it until P + 1 rounds in a row have none, and each round's route is scored by the session that measures its
slack (`--two-sessions`: a scoring session, then a slack session, as before). Every candidate is logged to WORK_DIR/loop.tsv.
`--lean` (Part 189, for designs whose routes are ~11 GB each, mempool_cluster): every route that can no
longer be the best is compressed (xz) once scored, and stage 1 is scored one class source at a time, so at
most four routes sit uncompressed (the scores are the same: each route is scored on its own in a session).
Every score is also written to WORK_DIR/scores.jsonl as soon as it is measured (Part 189: a guard kill 2 h 31 min
into a session lost a whole day's scores, which lived only in memory). `--resume` restarts a stopped loop in
the same WORK_DIR: a route that was compressed or evaluated before is not routed again, a candidate already
scored is not scored again, and a slack file already written is not measured again -- the rest runs as
before, so the result is the same as an uninterrupted run's.
Stage 4, the Elmore stage (Part 215; default since 2026-11-21, `--elmore K1,K2,...` to change the strengths, `--elmore
0` = off): after refinement, the best rerouted with per-net Elmore-delay rows (`gr/elmore_rows.py`,
`PD39ROUTE_TIMING_ROWS`) at each strength K in ELMORE_LADDER (35, 70, 140: the best of blind ariane, mempool_tile_wrap
and mempool_group; since 2026-11-22 also 280 and 560 when the best's timing strength is 540, unless --elmore is given), from the classes it was routed with, all scored in one session (`--lean`: one at a time); the best
kept as before (blind mempool_tile_wrap 0.4879 -> 0.1768 at K 70, ariane 1.4605 -> 1.4368, mempool_group 1.2959 ->
1.0946 at K 140, contest score). `--lean`: every other route stays compressed while a candidate is scored.
`--reuse EARLIER_WORK_DIR` (Part 188) refines an earlier loop's best instead of rerunning stages 0-2, then runs the
Elmore stage from the class file that best was routed with; `--reuse ... --refine 0` (Part 215) runs only the Elmore
stage (before 2026-11-21 it still ran one refinement round).
The path-aware tree (Part 227; the user, 2026-12-01: standard): the Elmore stage also writes `elmore_rows.py --tree`'s
file and routes with `PD39ROUTE_TIMING_TREE` beside the rows -- path-aware weights per tree edge, candidates tagged
`...eKt` -- at ELMORE_LADDER 35 / 50 / 70 / 100 / 140 (best against best never worse than the rows on the six blind
designs: mempool_group -0.188, mempool_cluster -0.0137, ariane and mempool_tile_wrap -0.0115, bsg_chip -0.0007, NVDLA 0).
The 280 / 560 added at timing strength 540 stay rows (Part 229, the user 2026-12-02: visible ariane's tree -4.2603 against
the rows' -4.2695 there); strengths given by --elmore keep the tree.
`--rows` gives the rows-only stage at 35 / 70 / 140 back (the standard until 2026-12-01; `--tree` is still accepted).
The long-lived session (Part 227, #2; the user, 2026-12-01: standard; `--session OPENROAD` names another binary,
`--no-session` gives the old fresh sessions back): one session of OPENROAD_INC -- the contest
fork patched with `openroad/grt_replace_segments.bsd3.patch` (replace_global_route_segments) -- measures every slack
(and scores every candidate scored alone) through `gr/timing_server.tcl`: the design is loaded once, and each new route
replaces only the nets that differ from the route loaded before (`gr/route_diff.py`). The session runs with
GR_POWER_CACHE=1 and GR_TNS_RESUM=1 (a local OpenSTA patch; without it the numbers are the same, only slower). Visible
ariane: slack files byte-identical to a fresh session's, power exact, TNS / WNS within 3e-7 relative. The loop's answer
is re-scored by a fresh session (OPENROAD) and those numbers are the recorded ones.
Endpoint count (Part 215; default since 2026-11-21): candidates are ranked with the contest's published N_endpoint
for the blind designs (CONTEST_ENDPOINTS, a DESIGN_DIR inside a folder named `blind`) and with the count OpenROAD
reports (registers + outputs) otherwise; they differ on the mempool designs (tile 13350 vs 19000), and twice that
changed the pick. `--endpoints N` gives the count; `--endpoints measured` uses OpenROAD's everywhere.
Router runs wait for a free slot (at most 3 tracked runs machine-wide, CLAUDE.md) and run under
/usr/bin/time -l. Standard library only.
"""
import atexit
import filecmp
import itertools
import json
import os
import re
import shutil
import subprocess
import sys
import time

import flowcheck  # Part 216: every problem reported before any work
import route_diff  # Part 227: --session's changed nets
import settings_env  # Part 258: settings files, clean and sealed environments

GR = os.path.dirname(os.path.abspath(__file__))
EVAL_DIR = os.path.expanduser('~/Code/GlobalRouterRuns/ispd25eval')       # NanGate45 libraries, setRC.tcl
def pinned(path):
    """A build's `<binary>.pinned` launcher where there is one (the binary run against its own copy of the Homebrew
    libraries it was built with; openroad/README.md), otherwise the binary."""
    path = os.path.expanduser(path)
    return path + '.pinned' if os.access(path + '.pinned', os.X_OK) else path


OPENROAD = pinned('~/Code/OpenROAD_ISPD25/build/src/openroad')  # the contest's fork
EVALUATOR = os.path.join(EVAL_DIR, 'evaluator')                             # the contest's congestion score
MULTI_TCL = os.path.join(GR, 'timing_loop.tcl')
SLACK_TCL = os.path.join(GR, 'timing_slack.tcl')
SERVER_TCL = os.path.join(GR, 'timing_server.tcl')  # --session (Part 227)
# Part 134: the classes come from the unbiased route's slack as OpenROAD measures it (every net on a
# failing endpoint's worst path; the rest unclassed) -- on visible ariane -2.90 vs -2.27 from the input
# slack at the same strength, with a third less added overflow. `--classes input` keeps the input slack.
# (Re-classifying from the best biased route instead dropped the nets the bias had fixed: -1.53.)
# 2026-10-16 (Part 134, the user: fewer steps): 20 / 180 / 540 -- dropping 60 and 1600 loses nothing on the
# ten scored designs (each was best only on blind bsg_chip, by 0.0006); 8 routes per design -> 6
K3_LADDER = [20, 180, 540]
# Part 215 (the user, 2026-11-21: standard): the Elmore stage's strengths -- the best K was 35 on blind ariane, 70 on
# blind mempool_tile_wrap, 140 on blind mempool_group (bsg_chip and NVDLA indifferent)
ELMORE_LADDER = [35, 70, 140]
# Part 215 (the user, 2026-11-22: standard): a design whose best timing strength is the k3 ladder's top, 540, also tries
# these -- visible ariane -4.0584 -> -4.2695 and bsg_chip -2.0877 -> -2.2218, both at K 560 (1120 and 2240 worse on both);
# designs at 180 or below do not (blind mempool_group: K 140 1.0946, K 280 1.2214; blind bsg_chip indifferent)
ELMORE_HIGH, ELMORE_HIGH_K3 = [280, 560], 540
ELMORE_GIVEN = False  # --elmore K1,K2,... given: exactly those
# Part 227 (the user, 2026-12-01: standard): the tree's strengths -- its best K was 35 on blind bsg_chip and mempool_cluster,
# 50 on ariane, 85 on mempool_tile_wrap (70 / 100 within 0.002), 100 on mempool_group
ELMORE_LADDER_TREE = [35, 50, 70, 100, 140]
TREE = True  # Part 227 (the user, 2026-12-01: standard): the Elmore stage adds PD39ROUTE_TIMING_TREE (--rows: off)
# Part 227, #2 (the user, 2026-12-01: standard): the patched fork (replace_global_route_segments, GR_POWER_CACHE,
# GR_TNS_RESUM) built in its own tree; `--no-session` gives the fresh sessions back
OPENROAD_INC = pinned('~/Code/OpenROAD_ISPD25_inc/build/src/openroad')
SESSION_BIN, SESSION = None, None  # the long-lived session's binary (None: fresh sessions), and its running session
# Part 215 (the user, 2026-11-23: test; 2026-11-24: standard): refinement's rounds without a new best before it stops
# (--patience P; 0: the first such round stops it, the standard until 2026-11-24). Visible mempool_tile_wrap's classic
# refinement stopped at m8 after m7 -1.1423; three more rounds were needed for a new best (m11 -1.1897). Nine designs at
# patience 3, cap 24: never worse; visible mempool_tile_wrap -1.4049 -> -1.6469, blind mempool_group 0.9689 -> 0.8855
PATIENCE = 3
REFINE_ROUNDS = 48  # --refine N (Part 188: 2; 2026-11-20: 12; 2026-11-24, with patience 3: 24 -- it bound on both gainers;
# 2026-11-24 15:33, the user: 48 -- visible mempool_tile_wrap gained to m32, -1.6469 -> -1.6738; patience stops it earlier
# wherever rounds stop gaining, so only designs still gaining at 24 run longer, Part 216)
# Part 215 (the user, 2026-11-24: standard): a refinement round's route is scored by the OpenROAD session that measures
# its slack (that session reads timing and power too), not by a scoring session first and a slack session in the next
# round -- the same measurements, one session per round instead of two (blind mempool_group: ~17 of every ~40 min).
# --two-sessions gives the old way back
ONE_SESSION = True
# Part 215 (the user, 2026-11-21: standard): the contest's N_endpoint for its blind designs (github.com/liangrj2014/
# ISPD25_contest index.md, read 2026-11-20). OpenROAD's registers + outputs agree on ariane and NVDLA and not on the
# mempool designs (19000 / 438269 / 1443997) or bsg_chip (214955). The visible designs' contest counts are not
# published there; for them the measured count is used (unverified whether it is the contest's on the mempool ones).
CONTEST_ENDPOINTS = {'ariane': 20218, 'bsg_chip': 214915, 'NV_NVDLA_partition_c': 45925, 'mempool_tile_wrap': 13350,
                     'mempool_group': 347869, 'mempool_cluster': 1082397}
KP_LADDER = [1, 4]
ROUTER = os.path.join(GR, 'pd39route')  # --router PATH to use another build
LEAN = False  # --lean (Part 189)
CKPT, RESUME, DONE, N_SAVED = None, False, {}, None  # scores.jsonl and --resume (Part 189)
SLACK_HELPERS = {}  # Part 258: --slack-bands N gives the slack scripts SLACK_BANDS=N (the shell's no longer reaches them)
ROWS_ACTIVITY = False  # --rows-activity (Part 250): the multipliers also in the Elmore rows (measured: no gain)
POWER_MULT = None  # --power-mult FILE (Part 245): PD39ROUTE_POWER_MULT on every candidate with the power term on
GRAD_LIB_DIR = os.path.join(GR, 'bench', 'ispd25', 'ISPD2025_benchmarks', 'NanGate45', 'lib')
# Part 253 (the user, 2026-12-12: standard, beside the slack classes): the Elmore stage also runs its ladder with the arc
# gradient's weights (gr/grad_arcs.py), gamma GRAD x |WNS|; --grad-gamma G changes it, --no-grad (None) turns it off
GRAD = 0.05
GRAD_REF_MIN = 0.1  # Part 254: --grad-ref-min R, the gradient's weight scale at least R (score per ns of delay);
# 0.1 the default since 2026-12-12 (the user), 0 gives Part 253's own-percentile scale back
GRAD_ONLY = False  # Part 254: --grad-only, the gradient's ladder alone (an experiment: the slack classes' skipped)
# Part 254 (the user, 2026-12-12): designs whose gradient ladder is not run -- on mempool_group it lost at every K at
# either scale (visible -15.0015 vs the slack ladder's -15.9740, blind -2.9514 vs -3.0407) for ~1 h per design;
# mempool_cluster (never run with it) is skipped with it. --grad runs the gradient ladder on them anyway.
GRAD_SKIP = ('mempool_group', 'mempool_cluster')


def grad_wanted(d, opts):
    """Part 254: whether the Elmore stage runs the gradient ladder for design folder d (None: unknown) -- not with
    --no-grad, nor on a GRAD_SKIP design unless --grad or --grad-only asks for it."""
    if '--no-grad' in opts:
        return False
    if '--grad' in opts or '--grad-only' in opts or d is None:
        return True
    return not any(os.path.basename(x.rstrip('/')) in GRAD_SKIP for x in (d, os.path.realpath(d)))
ACTIVITY = True  # Part 245 (the user, 2026-12-10: standard): the multipliers made from the unbiased route; --no-activity off
SAVED = ('tag', 'k3', 'kp', 'src', 'of', 'opens', 'wns', 'tns', 'power', 'slack_nets', 'slack_unmatched', 'classed',
         'slack_skipped', 'slack_badpoints', 'by_session')
SCORED = ('wns', 'tns', 'power')
RESERVED = set()  # Part 251: --reuse's rows' tags -- a new candidate never takes one (fresh_tag, refine_start)


def save(c=None, n=None):
    """Append a candidate's measured fields (or the endpoint count) to scores.jsonl at once."""
    global N_SAVED
    if not CKPT:
        return
    rec = {'endpoints': n} if c is None else {k: c[k] for k in SAVED if k in c}
    with open(CKPT, 'a') as f:
        f.write(json.dumps(rec) + '\n')
    if c is None:
        N_SAVED = n
    else:
        DONE.setdefault(c['tag'], {}).update(rec)


def load(path):
    """scores.jsonl -> DONE (per tag, the latest value of every field) and N_SAVED."""
    global N_SAVED
    for line in open(path):
        if line.strip():
            rec = json.loads(line)
            if 'endpoints' in rec:
                N_SAVED = rec['endpoints']
            else:
                DONE.setdefault(rec['tag'], {}).update(rec)


def env_file(path):
    """One settings file's values (Part 258: through gr/settings_env.py, which knows `override NAME=value`)."""
    return {k: v for k, v, _, _ in settings_env.parse_file(path)}


def tool_env(helpers):
    """Part 258: an OpenROAD session's environment, built from nothing -- system variables and the script's own
    variables (DESIGN, ROUTE, ...), no router setting and nothing else from the launching shell."""
    return settings_env.clean_env(helpers=helpers, seal=False)


def weights(cap):
    with open(cap) as f:
        f.readline()
        return [float(x) for x in f.readline().split()[-4:]]


# the routers run under /usr/bin/time: -l (resource use) on macOS, -v (verbose) on Linux's GNU time -- `-l` stopped
# the first cloud loop (2026-12-07, Ubuntu 22.04: GNU time has no -l); main() checks the flag works before any work
HERE = os.path.dirname(os.path.abspath(__file__))
TIME_CMD = ['/usr/bin/time', '-l' if sys.platform == 'darwin' else '-v']


def wait_slot():
    while int(subprocess.run(f"pgrep -f '^{' '.join(TIME_CMD)} ' | wc -l", shell=True, capture_output=True,
                             text=True).stdout.strip() or 0) >= 3:
        time.sleep(5)


def route(d, name, work, tag, k3, kp, slack_file=None, slack_mode='replace', extra=None):
    """One candidate: the 2024 standard plus the timing bias at top-class strength k3 and the power
    term kp; slack_file (the routed-slack file) replaces the input slack as the classes' source
    (slack_mode 'min': lowers the input slack where the file's is worse)."""
    base = route_env(k3, kp, slack_file, slack_mode, extra)
    return route_with(d, name, work, tag, k3, kp, slack_file, slack_mode, base)


def route_env(k3, kp, slack_file=None, slack_mode='replace', extra=None):
    """route()'s settings for one candidate (the 2024 standard, the timing bias, the power term)."""
    base, _, _ = settings_env.resolve(['@standard.env', '@standard24.env', '@fast24.env'])  # Part 258
    s25 = env_file(os.path.join(GR, 'standard25.env'))
    base['PD37ROUTE_THREADS'] = '8'
    if k3 > 0 or kp > 0:
        base['PD39ROUTE_TIMING_LAYERS'] = f'{k3 / 4},{k3 / 2},{k3}'
        base['PD39ROUTE_POWER_LAYERS'] = str(kp)
        base['PD39ROUTE_LAYER_R'] = s25['PD39ROUTE_LAYER_R']
        base['PD39ROUTE_LAYER_C'] = s25['PD39ROUTE_LAYER_C']
    if slack_file and (k3 > 0 or kp > 0):
        base['PD39ROUTE_TIMING_SLACK'] = slack_file
        base['PD39ROUTE_TIMING_SLACK_MODE'] = slack_mode
    if POWER_MULT and kp > 0:  # Part 245: --power-mult, the power term weighted per net (switching activity)
        base['PD39ROUTE_POWER_MULT'] = POWER_MULT
    base.update(extra or {})  # Part 215: e.g. PD39ROUTE_TIMING_ROWS (the Elmore stage)
    return base


def route_with(d, name, work, tag, k3, kp, slack_file, slack_mode, base):
    cls_src = {'sf': slack_file, 'smode': slack_mode}  # the classes this candidate was routed with (the Elmore stage)
    if tag in RESERVED:  # Part 251: its route and scores would be taken for the reused row's
        raise SystemExit(f'timing_loop.py: new candidate {tag} has a reused row\'s tag (fresh_tag / refine_start)')
    sol = os.path.join(work, f'{tag}.route')
    got = DONE.get(tag, {}) if RESUME else {}
    if 'of' in got and (os.path.exists(sol) or os.path.exists(sol + '.xz')):  # --resume: routed and evaluated
        print(f'{name}: resume: {tag} routed and evaluated before', flush=True)
        return {'tag': tag, 'k3': k3, 'kp': kp, 'route': sol, 'of': got['of'], 'opens': got['opens'], **cls_src}
    if RESUME and os.path.exists(sol + '.xz'):  # --resume: a route packed by --lean is complete; evaluate it
        print(f'{name}: resume: {tag} routed before, evaluating it', flush=True)
        with open(sol + '.tmp', 'wb') as g:
            subprocess.run(['xz', '-dc', sol + '.xz'], stdout=g, check=True)
        os.replace(sol + '.tmp', sol)
    else:
        wait_slot()
        with open(os.path.join(work, f'{tag}.err'), 'w') as err:
            err.write(candidate_record(base) + '\n')  # 2026-12-13: the build and configuration this candidate ran
            err.flush()
            subprocess.run(TIME_CMD + [ROUTER, os.path.join(d, name + '.cap'),
                            os.path.join(d, name + '.net'), sol], env=settings_env.clean_env(base), stdout=subprocess.DEVNULL,
                           stderr=err, check=True)
    ev = subprocess.run([EVALUATOR, os.path.join(d, name + '.cap'), os.path.join(d, name + '.net'), sol],
                        capture_output=True, text=True).stdout
    m = re.search(r'^overflow cost ([\d.eE+-]+)', ev, re.MULTILINE)
    opens = re.search(r'open nets : (\d+)', ev)
    c = {'tag': tag, 'k3': k3, 'kp': kp, 'route': sol, 'of': float(m.group(1)) if m else float('nan'),
         'opens': int(opens.group(1)) if opens else -1, **cls_src}
    save(c)
    return c


def activity_mult(d, name, work, b):
    """Part 245 (the user, 2026-12-10: standard): per-net power multipliers from switching activity, made once from the
    unbiased route -- gr/activity_dump.tcl in the contest's OpenROAD (each net's driver activity, OpenSTA's propagation
    from default input rates, and its wire capacitance), then gr/power_mult.py (m = activity / the wire-weighted mean).
    Activity does not depend on the route; the wire capacitance only sets the reference. WORK/activity.mult is reused
    when it exists (--resume). Returns its path."""
    mult = os.path.join(work, 'activity.mult')
    if os.path.exists(mult):
        print(f"{name}: activity multipliers: {mult} (made before)", flush=True)
        return mult
    unpack(b)
    tcl, dump = os.path.join(work, 'activity_dump.tcl'), os.path.join(work, 'act.tsv')
    shutil.copyfile(os.path.join(HERE, 'activity_dump.tcl'), tcl)
    env = tool_env({'DESIGN': name, 'DESIGN_DIR': os.path.dirname(d.rstrip('/')), 'ROUTE': b['route'], 'OUT': dump})
    t = time.time()
    with open(os.path.join(work, 'activity.log'), 'w') as log:
        r = subprocess.run(TIME_CMD + [OPENROAD, '-exit', tcl], cwd=EVAL_DIR, env=env, stdout=log, stderr=subprocess.STDOUT)
        if r.returncode != 0 or not os.path.exists(dump):
            raise SystemExit(f"timing_loop.py: the activity dump failed (exit {r.returncode}); see {log.name}")
        r = subprocess.run([sys.executable, os.path.join(HERE, 'power_mult.py'), dump, os.path.join(d, name + '.net'),
                            mult + '.tmp'], stdout=log, stderr=subprocess.STDOUT)
        if r.returncode != 0:
            raise SystemExit(f"timing_loop.py: power_mult.py failed (exit {r.returncode}); see {log.name}")
    os.replace(mult + '.tmp', mult)
    if LEAN:
        subprocess.run(['xz', '-T8', '-2', '-f', dump], check=True)
    head = [ln[1:].strip() for ln in open(mult) if ln.startswith('#')]
    print(f"{name}: activity multipliers made in {time.time() - t:.0f} s: {mult}" + (f" ({'; '.join(head)})" if head else ''),
          flush=True)
    return mult


def activity_resume_check(work):
    """--resume with the activity term on: an earlier run that scored power candidates (kp > 0) without
    WORK/activity.mult ran them with the uniform term, and its saved scores would be reused under the same tags."""
    if os.path.exists(os.path.join(work, 'activity.mult')):
        return None
    old = sorted(t for t, c in DONE.items() if c.get('kp', 0) > 0)
    if old:
        return (f"--resume: {len(old)} power candidates in scores.jsonl (e.g. {old[0]}) were scored without activity "
                f"multipliers (no {os.path.join(work, 'activity.mult')}); resume with --no-activity, or start a fresh run")
    return None


def pack(c):
    """--lean: compress a scored candidate's route (it can be unpacked again)."""
    if LEAN and os.path.exists(c['route']):
        subprocess.run(['xz', '-T8', '-2', '-f', c['route']], check=True)


def unpack(c):
    """Restore a packed route: from its own .xz, else (--reuse, Part 215) from the earlier loop's copy -- packed, or
    (Part 227: an earlier loop run without --lean) as it is. A route found nowhere stops the loop."""
    if not os.path.exists(c['route']):
        for xz in (c['route'] + '.xz', c.get('packed')):
            if xz and os.path.exists(xz):
                with open(c['route'] + '.tmp', 'wb') as g:
                    subprocess.run(['xz', '-dc', xz], stdout=g, check=True)
                os.replace(c['route'] + '.tmp', c['route'])
                return
        if c.get('orig') and os.path.exists(c['orig']):
            shutil.copyfile(c['orig'], c['route'] + '.tmp')
            os.replace(c['route'] + '.tmp', c['route'])
            return
        raise SystemExit(f"timing_loop.py: no route for {c['tag']}: {c['route']}, its .xz"
                         + ''.join(f', {x}' for x in (c.get('packed'), c.get('orig')) if x))


def prune(cands, keep):
    """--lean: compress every scored candidate but `keep` (the best so far)."""
    for c in cands:
        if c is not keep:
            pack(c)


class Session:
    """--session (Part 227, #2): one OpenROAD process running gr/timing_server.tcl for the whole loop. measure(c)
    brings candidate c's route into it -- the first by LOAD, every later one by REPLACE with the nets that differ from
    the route loaded before (gr/route_diff.py, against the session's own copy, so --lean may pack the candidates) --
    then SCOREs it, and with slack_raw also runs the slack walk. Returns text in the one-shot scripts' format."""

    def __init__(self, d, name, work):
        self.work, self.loaded, self.t = work, os.path.join(work, 'session.route'), 0.0
        tcl = os.path.join(work, 'timing_server.tcl')
        shutil.copyfile(SERVER_TCL, tcl)
        env = tool_env({'DESIGN': name, 'DESIGN_DIR': os.path.dirname(d.rstrip('/')), 'GR_POWER_CACHE': '1',
                        'GR_TNS_RESUM': '1', **SLACK_HELPERS})
        self.err = open(os.path.join(work, 'session.err'), 'a')
        self.p = subprocess.Popen([SESSION_BIN, '-exit', tcl], cwd=EVAL_DIR, env=env, stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=self.err, text=True, bufsize=1)
        self.wait('READY')
        self.have = False

    def wait(self, what):
        for line in self.p.stdout:
            if line.startswith(what):
                return line.strip()
        raise SystemExit(f'timing_loop.py: the OpenROAD session ended while waiting for {what} '
                         f'(see {self.err.name})')

    def cmd(self, *words):
        self.p.stdin.write(' '.join(words) + '\n')
        self.p.stdin.flush()
        r = self.wait('DONE ')
        if not r.startswith(f'DONE {words[0]} ok'):
            raise SystemExit(f'timing_loop.py: OpenROAD session: {" ".join(words)}: {r}')

    def measure(self, c, slack_raw=None):
        t0 = time.time()
        unpack(c)
        if not self.have:
            self.cmd('LOAD', c['route'])
            self.have = True
        else:
            diff = os.path.join(self.work, 'session.diff.route')
            k, tot = route_diff.diff(self.loaded, c['route'], diff)
            self.cmd('REPLACE', diff)
            os.remove(diff)
        shutil.copyfile(c['route'], self.loaded)
        score = os.path.join(self.work, 'session.score')
        self.cmd('SCORE', score)
        txt = f"ROUTE {c['route']}\n" + open(score).read()
        if slack_raw:
            outf = os.path.join(self.work, 'session.out')
            self.cmd('SLACK', slack_raw, outf)
            txt += '\n' + open(outf).read()
        c['by_session'] = True
        self.t += time.time() - t0
        return txt

    def close(self):
        if self.p.poll() is None:
            self.p.stdin.write('QUIT\n')
            self.p.stdin.close()
            self.p.wait()


def session(d, name, work):
    """The loop's OpenROAD session (--session), started on first use."""
    global SESSION
    if SESSION is None:
        SESSION = Session(d, name, work)
        atexit.register(SESSION.close)
    return SESSION


def confirm_fresh(d, name, c):
    """--session: the answer re-scored by a fresh session of the unpatched OPENROAD; its numbers are kept. The session's
    should agree to 1e-6 relative (TNS, WNS; Part 227 measured <= 3e-7) and power to 1e-4 (remeasured()'s rule); a larger
    gap is reported, not fatal (Part 247: blind mempool_tile_wrap's answer, TNS 1.9e-5 relative, a 1e-5 change of its
    score against a 0.007 lead) -- settle_fresh() re-scores whichever candidate then leads."""
    global SESSION_BIN
    if not (c.get('by_session') or DONE.get(c['tag'], {}).get('by_session')):  # --resume: as saved
        return
    keep = {k: c[k] for k in SCORED}
    c['by_session'] = False  # saved with the fresh numbers
    bin_, SESSION_BIN = SESSION_BIN, None
    try:
        for k in SCORED:
            DONE.get(c['tag'], {}).pop(k, None)  # --resume must not take the session's numbers as this session's
        sta(d, name, [c])
    finally:
        SESSION_BIN = bin_
    for k, v in keep.items():
        tol = (1e-4 if k == 'power' else 1e-6) * max(abs(v), 1e-12)
        if abs(c[k] - v) > tol:
            print(f"{name}: --session: WARNING {c['tag']} {k} {v} in the session, {c[k]} fresh "
                  f"({abs(c[k] - v) / max(abs(v), 1e-12):.1e} relative; the fresh value is kept)", flush=True)
    print(f"{name}: --session: {c['tag']} re-scored fresh (tns {keep['tns']} -> {c['tns']}, wns {keep['wns']} -> "
          f"{c['wns']}, power {keep['power']} -> {c['power']}); session time {SESSION.t if SESSION else 0:.0f} s",
          flush=True)


def settle_fresh(d, name, allc, b, w, n):
    """--session: re-score the leader fresh (confirm_fresh); if its fresh numbers put another candidate ahead, re-score
    that one too, until the leader carries fresh numbers. Returns it, its delta from the fresh numbers."""
    while True:
        top = min(allc, key=lambda c: c['delta'])
        if not (top.get('by_session') or DONE.get(top['tag'], {}).get('by_session')):
            top['delta'] = delta(top, b, w, n)
            return top
        confirm_fresh(d, name, top)
        top['delta'] = delta(top, b, w, n)


def sta(d, name, cands):
    """One OpenROAD session: timing and power of every candidate route, and the endpoint count. With
    --resume, candidates scored before take their saved numbers and only the rest are scored."""
    todo = [c for c in cands if not (RESUME and all(k in DONE.get(c['tag'], {}) for k in SCORED))]
    for c in cands:
        if all(c is not t for t in todo):
            c.update({k: DONE[c['tag']][k] for k in SCORED})
            print(f"{name}: resume: {c['tag']} scored before", flush=True)
    if not todo:
        return N_SAVED
    cands = todo
    if SESSION_BIN and len(cands) == 1 and N_SAVED is not None:  # --session: a candidate scored alone
        c = cands[0]
        out = session(d, os.path.basename(d.rstrip('/')), os.path.dirname(c['route'])).measure(c)
        c['tns'] = float(re.search(r'^tns (\S+)', out, re.MULTILINE).group(1))
        c['wns'] = float(re.search(r'^wns (\S+)', out, re.MULTILINE).group(1))
        c['power'] = float(re.search(r'^Total\s+\S+\s+\S+\s+\S+\s+(\S+)', out, re.MULTILINE).group(1))
        save(c)
        return N_SAVED
    for c in cands:
        unpack(c)
    env = tool_env({'DESIGN': name, 'DESIGN_DIR': os.path.dirname(d.rstrip('/')),
                    'ROUTES': ' '.join(c['route'] for c in cands)})
    # OpenROAD sources its script unquoted, so the script's path must not contain a space ("Global Router")
    tcl = os.path.join(os.path.dirname(cands[0]['route']), 'timing_loop.tcl')
    shutil.copyfile(MULTI_TCL, tcl)
    if ' ' in tcl:
        raise SystemExit('timing_loop.py: the work folder must not contain a space (OpenROAD): ' + tcl)
    out = subprocess.run([OPENROAD, '-exit', tcl], cwd=EVAL_DIR, env=env, capture_output=True, text=True).stdout
    if 'ENDPOINTS' not in out:
        raise SystemExit('timing_loop.py: OpenROAD failed:\n' + out[-2000:])
    blocks = out.split('\nROUTE ')[1:]
    for c, b in zip(cands, blocks):
        c['tns'] = float(re.search(r'^tns (\S+)', b, re.MULTILINE).group(1))
        c['wns'] = float(re.search(r'^wns (\S+)', b, re.MULTILINE).group(1))
        c['power'] = float(re.search(r'^Total\s+\S+\s+\S+\s+\S+\s+(\S+)', b, re.MULTILINE).group(1))
        save(c)
    n = int(re.search(r'ENDPOINTS (\d+)', out).group(1))
    save(n=n)
    return n


def net_index(net_path):
    """Net name -> its index in the .net's order (the router's net id)."""
    idx = {}
    with open(net_path) as f:
        for line in f:
            line = line.strip()
            if line and line not in '()' and ',' not in line:
                idx[line.replace('\\', '')] = len(idx)
    return idx


def sta_slack(d, name, c, work, idx):
    """One OpenROAD session: candidate c's timing and power, and its failing-path nets' slack, written
    as the router's routed-slack file (net index, seconds). Returns that file."""
    raw, out = os.path.join(work, c['tag'] + '.slack_names'), os.path.join(work, c['tag'] + '.slack')
    if RESUME and os.path.exists(out) and os.path.exists(raw):  # measured before (written after the session)
        c['slack_nets'] = sum(1 for _ in open(out)) - 1
        c['slack_unmatched'] = sum(1 for _ in open(raw)) - c['slack_nets']
        got = DONE.get(c['tag'], {})
        if all(k in got for k in SCORED):  # otherwise the next scoring session scores c
            c.update({k: got[k] for k in SCORED})
        print(f"{name}: resume: {c['tag']} slack measured before", flush=True)
        save(c)
        return out
    unpack(c)  # --resume: the best of a stopped run may have been packed
    if SESSION_BIN:  # --session (Part 227): the same walk in the loop's long-lived session
        txt = session(d, name, work).measure(c, raw)
    else:
        tcl = os.path.join(work, 'timing_slack.tcl')
        shutil.copyfile(SLACK_TCL, tcl)
        env = tool_env({'DESIGN': name, 'DESIGN_DIR': os.path.dirname(d.rstrip('/')), 'ROUTE': c['route'],
                        'SLACK_OUT': raw, **SLACK_HELPERS})
        txt = subprocess.run([OPENROAD, '-exit', tcl], cwd=EVAL_DIR, env=env, capture_output=True, text=True).stdout
    if 'SLACKNETS' not in txt:
        raise SystemExit('timing_loop.py: OpenROAD (slack) failed:\n' + txt[-2000:])
    c['slack_skipped'], c['slack_badpoints'] = slack_counts(txt)
    print(f"{name}: slack of {c['tag']}: {c['slack_skipped']} failing paths skipped, {c['slack_badpoints']} "
          f"unnamed points skipped", flush=True)
    c['tns'] = float(re.search(r'^tns (\S+)', txt, re.MULTILINE).group(1))
    c['wns'] = float(re.search(r'^wns (\S+)', txt, re.MULTILINE).group(1))
    c['power'] = float(re.search(r'^Total\s+\S+\s+\S+\s+\S+\s+(\S+)', txt, re.MULTILINE).group(1))
    missing = 0
    with open(raw) as f, open(out, 'w') as g:
        g.write(f"# routed slack of {c['tag']} (seconds), from OpenROAD\n")
        for line in f:
            nm, v = line.rsplit(' ', 1)
            i = idx.get(nm.replace('\\', ''))
            if i is None:
                missing += 1
                continue
            g.write(f'{i} {float(v) * 1e-9:.6e}\n')
    c['slack_nets'] = sum(1 for _ in open(out)) - 1
    c['slack_unmatched'] = missing
    save(c)
    return out


def slack_counts(txt):
    """Part 215: timing_slack.tcl's SKIPPEDPATHS / BADPOINTS (paths without a slack or points; points without a
    net name, skipped one by one). An older script printed only SKIPPEDPATHS: BADPOINTS is then None."""
    m = re.search(r'^SKIPPEDPATHS (\d+)(?: BADPOINTS (\d+))?', txt, re.MULTILINE)
    if not m:
        raise SystemExit('timing_loop.py: OpenROAD (slack) printed no SKIPPEDPATHS line')
    return int(m.group(1)), (int(m.group(2)) if m.group(2) is not None else None)


N_ENDPOINTS = None  # Part 215: the contest's endpoint count, in place of the one OpenROAD reports (None: OpenROAD's)


def contest_endpoints(d):
    """Part 215: the contest's published N_endpoint for a blind design's folder (by its path as given or resolved), else
    None."""
    for p in (d, os.path.realpath(d)):
        p = p.rstrip('/')
        if os.path.basename(os.path.dirname(p)) == 'blind':
            return CONTEST_ENDPOINTS.get(os.path.basename(p))
    return None


def delta(c, b, w, n):
    """The contest score's change from the unbiased candidate (lower is better)."""
    n = N_ENDPOINTS or n
    return (w[0] * (c['wns'] - b['wns']) + w[1] * (c['tns'] - b['tns']) / n + w[2] * (c['power'] - b['power'])
            + w[3] * (c['of'] - b['of']))


def merge_slack(files, out):
    """Per net, the worst slack over several routed-slack files: a net that failed on any route measured
    so far stays classed (Part 188 -- re-classifying from one biased route alone dropped the nets its bias
    had fixed, Part 134)."""
    worst = {}
    for fn in files:
        for line in open(fn):
            if line.startswith('#') or not line.strip():
                continue
            i, v = line.split()
            worst[int(i)] = min(float(v), worst.get(int(i), float('inf')))
    with open(out, 'w') as g:
        g.write('# worst routed slack (seconds) over ' + ' '.join(os.path.basename(f) for f in files) + '\n')
        for i in sorted(worst):
            g.write(f'{i} {worst[i]:.6e}\n')
    return out


def tag_of(best, it):
    return f"k{best['k3']}{best['src']}" + (f"p{best['kp']}" if best['kp'] else '') + f'm{it}'


def remeasured(d, name, c, work, idx):
    """The slack of a candidate scored in an earlier session (refinement's first round, or every round with
    --two-sessions): the slack session's timing and power must agree with that session's, whose are kept."""
    keep = {k: c[k] for k in SCORED}
    out = sta_slack(d, name, c, work, idx)
    for k, v in keep.items():  # the same route: OpenROAD's numbers must agree with the scoring session
        # Part 215 (2026-11-23): power to 1e-4 relative -- visible mempool_tile_wrap's k180rp1m4 read 0.141794011 in
        # its slack session against 0.141788095 when scored, with TNS and WNS exact; the same route re-measured alone
        # gave 0.141788095 in two slack sessions and a scoring one. The scoring session's numbers are kept
        tol = 1e-4 * abs(v) if k == 'power' else 1e-6 * max(1.0, abs(v))
        if abs(c[k] - v) > tol:
            raise SystemExit(f"timing_loop.py: {c['tag']} {k} {v} re-measured as {c[k]}")
        if c[k] != v:
            print(f"{name}: {c['tag']} {k} {v} re-measured as {c[k]} (within {tol:.1e}; scored value kept)",
                  flush=True)
            c[k] = v
            save(c)  # sta_slack saved the re-measured value; --resume must read the scored one
    return out


def refine(d, name, work, b, best, measured, w, n, rounds, start=1):
    """Part 188, sticky re-classification: measure the best route's own failing-path slack, merge it
    with every slack measured so far (per net, the worst), and re-route at the best's strength and power
    term with those classes (routed source: replace; input source: the input slack lowered by them).
    Repeat while the new route beats the best, up to `rounds` times (numbered from `start`). Returns the
    new candidates. With PATIENCE > 0 (--patience, Part 215; 3 since 2026-11-24) a round that does not beat the best
    does not stop it: the next round goes on from that round's route (its slack merged in), until PATIENCE + 1 rounds
    in a row have not beaten the best; the best is still the candidate with the lowest change. With ONE_SESSION (since
    2026-11-24; --two-sessions turns it off) each new route is scored by the session that measures its slack."""
    idx = net_index(os.path.join(d, name + '.net'))
    measured, out, cur = list(measured), [], best
    top, misses = best, 0  # the best so far, and rounds since it (--patience)
    slack = None  # cur's slack file, when the session that scored cur measured it (ONE_SESSION)
    for it in range(start, start + rounds):
        if cur is b:
            break
        measured.append(slack if slack is not None else remeasured(d, name, cur, work, idx))
        slack = None
        merged = merge_slack(measured, os.path.join(work, f'merged{it}.slack'))
        prev = os.path.join(work, f'merged{it - 1}.slack')
        if os.path.exists(prev) and open(merged).read().split('\n', 1)[1] == \
                open(prev).read().split('\n', 1)[1]:
            print(f"{name}: refine {it}: the classes did not change, stopped", flush=True)
            break
        c = dict(route(d, name, work, tag_of(best, it), best['k3'], best['kp'], merged,
                       'replace' if best['src'] == 'r' else 'min'), src=best['src'])
        if ONE_SESSION:  # 2026-11-24: one session scores c and measures its slack for the next round
            slack = sta_slack(d, name, c, work, idx)
            if not all(k in c for k in SCORED):  # --resume: its slack was written before its scores were saved
                sta(d, name, [c])
        else:
            sta(d, name, [c])
        c['delta'] = delta(c, b, w, n)
        c['classed'] = sum(1 for _ in open(merged)) - 1  # nets in its classes (its own slack_nets is set if measured)
        save(c)
        out.append(c)
        print(f"{name}: refine {it}: {c['tag']} delta {c['delta']:+.4f} (from {cur['tag']} {cur['delta']:+.4f}, "
              f"{c['classed']} nets classed)", flush=True)
        unpack(cur)  # --resume: cur's slack may have been measured before and its route left packed
        unpack(c)  # --resume with --lean (Part 215): a replayed round's route may have been packed by a later prune
        if filecmp.cmp(c['route'], cur['route'], shallow=False):
            pack(c)
            break
        if c['delta'] < top['delta']:
            if top is not cur:
                pack(top)
            top, misses = c, 0
        else:  # --patience (Part 215): go on from this round's route up to PATIENCE rounds without a new best
            misses += 1
            if misses > PATIENCE:
                pack(c)
                break
            print(f"{name}: refine {it}: no gain on {top['tag']} {top['delta']:+.4f} ({misses} of {PATIENCE}), "
                  f"going on", flush=True)
        if cur is not top:
            pack(cur)
        cur = c
    if cur is not top:
        pack(cur)
    return out


def elmore_ks(best, ks):
    """The Elmore stage's strengths for this best: the ladder, plus ELMORE_HIGH when the best's timing strength is at
    least ELMORE_HIGH_K3 and the ladder was not given by --elmore."""
    if ks and not ELMORE_GIVEN and best['k3'] >= ELMORE_HIGH_K3:
        return list(ks) + [k for k in ELMORE_HIGH if k not in ks]
    return list(ks)


def elmore_plan(best, ks):
    """The Elmore stage's (strength, tree?) pairs: elmore_ks's strengths, each with the tree when TREE is on -- except the
    ELMORE_HIGH strengths added at timing strength ELMORE_HIGH_K3, which use the rows (Part 229, the user 2026-12-02: on
    visible ariane the tree's best at 140-800 was -4.2603 against the rows' -4.2695, both at K 560). A strength given by
    --elmore keeps the tree."""
    added = [k for k in elmore_ks(best, ks) if k not in ks]
    return [(k, TREE and k not in added) for k in elmore_ks(best, ks)]


def elmore(d, name, work, b, best, w, n, ks):
    """Part 215: the best candidate rerouted with Elmore-delay rows (gr/elmore_rows.py, PD39ROUTE_TIMING_ROWS) at each
    strength in ks, from the classes it was routed with; returns the new candidates (all scored in one session)."""
    if best is b or not ks:
        return []
    plan = elmore_plan(best, ks)
    ks = [k for k, _ in plan]
    use_tree = dict(plan)
    print(f"{name}: Elmore strengths for {best['tag']}: "
          + ','.join(f"{k:g}{'t' if tr else ''}" for k, tr in plan), flush=True)
    sf, smode = best.get('sf'), best.get('smode') or 'replace'
    out, keep = [], best
    gfile = grad_file(d, work, N_ENDPOINTS or n) if GRAD is not None else None
    # Part 253 (the user, 2026-12-12): the ladder with the slack classes' weights, then the same ladder with the arc
    # gradient's (tags ...d) -- the best of both kept
    jobs = ([] if GRAD_ONLY and gfile else [(K, None) for K in ks]) + [(K, gfile) for K in ks if gfile]

    def one(K, gfile):
        t = 't' if use_tree[K] else ''  # Part 227: the path-aware weights beside the rows (Part 229: not at 280 / 560)
        t += 'd' if gfile else ''  # Part 253: the arc gradient's weights
        tag = fresh_tag(f"{best['tag']}e{K:g}{t}")  # Part 251: not a reused row's tag
        rows = os.path.join(work, f"{tag}.rows")
        tree = os.path.join(work, f"{tag}.tree") if use_tree[K] else None
        if not (RESUME and os.path.exists(rows) and (not tree or os.path.exists(tree))):  # in its own process (2026-11-21): mempool_cluster's build peaks at
            # 24 GB of footprint, which this process would otherwise keep through the route and the OpenROAD session;
            # written to .tmp first, so a stopped build is not taken as done by --resume
            info = subprocess.run(elmore_cmd(d, sf, smode, rows + '.tmp', K, best['kp'], tree and tree + '.tmp', gfile),
                                  capture_output=True, text=True, check=True).stdout.strip()
            if tree:
                os.replace(tree + '.tmp', tree)
            os.replace(rows + '.tmp', rows)
            print(f"{name}: elmore K {K:g}: {info}", flush=True)
        extra = {'PD39ROUTE_TIMING_ROWS': rows, **({'PD39ROUTE_TIMING_TREE': tree} if tree else {})}
        return dict(route(d, name, work, tag, best['k3'], best['kp'], sf, smode, extra),
                    src=best['src'])

    def scored(g):
        for c in g:
            c['delta'] = delta(c, b, w, n)
            print(f"{name}: elmore {c['tag']} delta {c['delta']:+.4f} (from {best['tag']} {best['delta']:+.4f})",
                  flush=True)
    if LEAN:  # 2026-11-21: one route at a time; every other route packed while it is scored, so only the candidate
        for K, g in jobs:  # sits uncompressed during an OpenROAD session (mempool_cluster: 12.4 GB per route)
            c = one(K, g)
            prune([best] + out, c)
            sta(d, name, [c])
            scored([c])
            out.append(c)
            keep = min([keep, c], key=lambda x: x['delta'])
            prune([best] + out, keep)
    else:
        out = [one(K, g) for K, g in jobs]
        sta(d, name, out)
        scored(out)
    return out


def grad_file(d, work, n):
    """Part 253: the arc gradient (gr/grad_arcs.py) of design d with n endpoints, written once to WORK/grad.arcs (from
    the .net's per-pin slacks, so the same for every candidate); returns its path."""
    path = os.path.join(work, 'grad.arcs')
    if not os.path.exists(path):
        r = subprocess.run([sys.executable, os.path.join(GR, 'grad_arcs.py'), d, '--gamma', repr(float(GRAD)),
                            '--endpoints', str(int(n)), '--out', path + '.tmp'], capture_output=True, text=True)
        if r.returncode != 0:  # the slack classes' ladder still runs: a missing gradient must not stop a long loop
            print(f"{os.path.basename(d.rstrip('/'))}: WARNING arc gradient failed (exit {r.returncode}), its ladder "
                  f"skipped: " + ' '.join(l.strip() for l in r.stderr.splitlines()  # flowcheck's numbered problems, or the exception
                                         if re.match(r'\s+\d+\. |\w*(Error|Exception)\b', l))[:400], flush=True)
            return None
        info = r.stdout.strip()
        os.replace(path + '.tmp', path)
        print(f"{os.path.basename(d.rstrip('/'))}: arc gradient (gamma {GRAD:g}, {int(n)} endpoints): "
              + info.replace(chr(10), '; '), flush=True)
    return path


def elmore_cmd(d, sf, smode, rows, K, kp, tree=None, grad=None):
    """The elmore_rows.py command for one strength. Part 250: with --rows-activity (off by default), the power term on
    and per-net multipliers (POWER_MULT), the rows carry them too -- the router scales class and tree rows by
    PD39ROUTE_POWER_MULT but takes a net's own row as given. Measured not to help (visible bsg_chip K 560 -2.4773 ->
    -2.4770, K 280 -2.4473 -> -2.4315; tree candidates and designs with few classed nets unchanged)."""
    return ([sys.executable, os.path.join(GR, 'elmore_rows.py'), d, sf or 'none', 'min' if not sf else smode, rows,
             repr(float(K)), repr(float(kp))] + (['--tree', tree] if tree else [])
            + (['--power-mult', POWER_MULT] if ROWS_ACTIVITY and POWER_MULT and kp > 0 else [])
            + (['--grad', grad] if grad else [])
            + (['--grad-ref-min', repr(float(GRAD_REF_MIN))] if grad and GRAD_REF_MIN > 0 else []))


def write_tsv(path, allc, best, w, n, t0):
    with open(path, 'w') as f:
        f.write('tag\tk3\tkp\twns\ttns\tpower\tof\topens\tdelta\tslack_nets\tunmatched\tclassed\n')
        f.writelines(f"{c['tag']}\t{c['k3']}\t{c['kp']}\t{c['wns']}\t{c['tns']}\t{c['power']}\t{c['of']}\t{c['opens']}"
                    f"\t{c['delta']:+.4f}\t{c.get('slack_nets', '')}\t{c.get('slack_unmatched', '')}\t{c.get('classed', '')}\n" for c in allc)
        f.write(f"# best {best['tag']} delta {best['delta']:+.4f}; weights {w}; endpoints {N_ENDPOINTS or n}"
                f"{' (contest)' if N_ENDPOINTS else ''}; "
                f"{time.time() - t0:.0f} s for {len(allc)} candidates\n")


ELMORE_TAG = r'e[0-9.]+t?d?(?:g\d+)?'  # Part 227: the Elmore stage's tag suffix (K, t with --tree; Part 251: gN;
                                      # Part 253: d with --grad)


def fresh_tag(tag):
    """Part 251: tag, or -- when a --reuse row already has it (the Elmore stage re-run from the same parent, Part 250)
    -- tag + gN, the lowest N >= 2 no row has. A shared tag meant a shared route path and scores entry: the new route
    overwrote the one the reused row is restored to, and the reused row's fresh re-score measured the new route."""
    if tag not in RESERVED:
        return tag
    return next(f'{tag}g{k}' for k in itertools.count(2) if f'{tag}g{k}' not in RESERVED)


def refine_start(best, taken):
    """The first refinement round from best (--reuse): one past best's own round (Part 188), and (Part 251) past every
    round of the same strength, source and power term that a reused row has -- a patience run (Part 215) leaves rounds
    after its best, and refining from an Elmore best restarted at 1."""
    m = re.search(r'm(\d+)$', best['tag'])
    start = int(m.group(1)) + 1 if m else 1
    pre = re.escape(tag_of(best, '')) + r'(\d+)$'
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


def reuse(d, name, work, src, rounds, t0, ks=()):
    """--reuse SRC: refine an earlier loop's result (SRC/loop.tsv, its route files and base.slack) instead
    of re-running stages 0-2. Writes WORK/refine.tsv. SRC may itself be a refined loop (its refine.tsv and
    its latest mergedK.slack, which holds every slack measured there): rounds then continue from K + 1.
    Part 215: then the Elmore stage at ks from the best; with --refine 0 only the Elmore stage runs (the best's
    route is not unpacked unless it is the answer)."""
    rows, n = [], None
    tsv = os.path.join(src, 'refine.tsv')
    for line in open(tsv if os.path.exists(tsv) else os.path.join(src, 'loop.tsv')):
        if line.startswith('# best'):
            n = int(re.search(r'endpoints (\d+)', line).group(1))
        elif not line.startswith('tag\t') and line.strip():
            f = line.rstrip('\n').split('\t')
            m = re.match(r'k\d+([ri])', f[0])
            c = {'tag': f[0], 'k3': int(f[1]), 'kp': int(f[2]), 'wns': float(f[3]), 'tns': float(f[4]),
                 'power': float(f[5]), 'of': float(f[6]), 'opens': int(f[7]), 'delta': float(f[8]),
                 'src': m.group(1) if m else '', 'route': os.path.join(work, f[0] + '.route'),
                 'packed': os.path.join(src, f[0] + '.route.xz'), 'orig': os.path.join(src, f[0] + '.route')}
            c['sf'], c['smode'] = reused_classes(c, src)
            rows.append(c)
    w = weights(os.path.join(d, name + '.cap'))
    RESERVED.update(c['tag'] for c in rows)  # Part 251: no new candidate takes a reused row's tag
    for c in rows:  # loop.tsv prints the change to 4 decimals; recompute it from the full-precision terms
        c['delta'] = delta(c, rows[0], w, n)
    b, best = rows[0], min(rows, key=lambda c: c['delta'])
    if ks and best is not b and best['sf'] and not os.path.exists(best['sf']):  # the Elmore stage reads its classes
        raise SystemExit(f"timing_loop.py: --reuse: no class file {best['sf']} for {best['tag']}")
    if rounds > 0:
        unpack(best)
    base_slack = os.path.join(src, 'base.slack')
    its = [int(m.group(1)) for f in os.listdir(src) for m in [re.match(r'merged(\d+)\.slack$', f)] if m]
    measured = ([os.path.join(src, f'merged{max(its)}.slack')] if its else
                [base_slack] if os.path.exists(base_slack) else [])
    if best['src'] == 'r' and not measured:
        raise SystemExit('timing_loop.py: --reuse: routed classes but no base.slack in ' + src)
    new = refine(d, name, work, b, best, measured, w, n, rounds, refine_start(best, RESERVED)) if rounds > 0 else []
    allc = rows + new
    top = min(allc, key=lambda c: c['delta'])
    if ks:  # Part 215: the Elmore stage at the best so far -- Part 227: the best that is not itself an Elmore
        # candidate, as a fresh loop does (an Elmore candidate's best would put its tag and K into the new ones')
        base = min((c for c in allc if not is_elmore(c)), key=lambda c: c['delta'])
        new += elmore(d, name, work, b, base, w, n, ks)
        allc = rows + new
        top = min(allc, key=lambda c: c['delta'])
        prune(new, top)
    tags = [c['tag'] for c in allc]
    if len(set(tags)) != len(tags) or len({c['route'] for c in allc}) != len(allc):  # Part 251
        raise SystemExit('timing_loop.py: --reuse: two candidates share a tag or a route path: '
                         + ' '.join(sorted({x for x in tags if tags.count(x) > 1})))
    top = settle_fresh(d, name, allc, b, w, n)  # --session (Part 227): the answer's numbers from a fresh session
    write_tsv(os.path.join(work, 'refine.tsv'), allc, top, w, n, t0)
    print(f"{name}: reused {best['tag']} {best['delta']:+.4f} -> best {top['tag']} {top['delta']:+.4f}, "
          f"{len(new)} new, {time.time() - t0:.0f} s", flush=True)
    return top


def selftest_patience(t):
    """Part 215, --patience and the one-session rounds: refinement on scripted round scores (routing and OpenROAD
    stubbed). Each case runs in both session modes; the decisions must agree, and the session counts must be the
    ones each mode promises."""
    global sta_slack, route, sta, delta, net_index, PATIENCE, ONE_SESSION
    ok = True
    saved = (sta_slack, route, sta, delta, net_index, PATIENCE, ONE_SESSION)
    pw = os.path.join(t, 'pat')
    os.makedirs(pw)
    calls = {}

    def run(scores, pat, rounds=12, power=0.0, wobble=None, one=False, drop=False):
        global PATIENCE, ONE_SESSION
        PATIENCE, ONE_SESSION, cnt = pat, one, [0]
        calls.update(slack=0, sta=0)

        def fake_slack(d_, nm, c, wk_, idx_):  # like sta_slack: reads c's timing and power, and writes its slack
            if not (drop and c['tag'] != 'k180r'):  # drop: as a resumed slack file whose scores were never saved
                c.update(tns=0.0, wns=0.0, power=power * (1 + (wobble or 0.0)))
            save(c)
            cnt[0] += 1
            calls['slack'] += 1
            f = os.path.join(pw, f"s{cnt[0]}.slack")
            open(f, 'w').write(f'# s\n{cnt[0]} -1e-10\n')  # a new net each round, so the classes keep changing
            return f

        def fake_sta(d_, nm, cands):
            calls['sta'] += 1
            for c in cands:
                c.update(tns=0.0, wns=0.0, power=power)
                save(c)

        def fake_route(d_, nm, wk_, tag, *a, **k):  # like route: no timing or power until a session scores it
            r = os.path.join(pw, tag + '.route')
            open(r, 'w').write(tag)
            return {'tag': tag, 'route': r, 'k3': 180, 'kp': 0}
        global sta_slack, route, sta, delta, net_index
        sta_slack, route, sta, net_index = fake_slack, fake_route, fake_sta, (lambda f: {})
        delta = (lambda c, *a: scores[int(re.search(r'm(\d+)$', c['tag']).group(1)) - 1])
        b_ = {'tag': 'base', 'route': os.path.join(pw, 'base.route')}
        best_ = {'tag': 'k180r', 'k3': 180, 'kp': 0, 'src': 'r', 'delta': -1.0, 'route': os.path.join(pw, 'k180r.route'),
                 'tns': 0.0, 'wns': 0.0, 'power': power}
        open(best_['route'], 'w').write('k180r')
        for f in os.listdir(pw):
            if f.startswith('merged'):
                os.remove(os.path.join(pw, f))
        new = refine('/d', 'des', pw, b_, best_, [], None, 1, rounds)
        got = [c['tag'] for c in new], min([best_] + new, key=lambda c: c['delta'])['tag']
        return got + ([c['power'] for c in [best_] + new],) if wobble is not None else got
    # 2026-11-23: a slack session whose power moves 4e-5 relative keeps the scored value; 1e-3 is a different route
    global CKPT
    CKPT = os.path.join(pw, 'scores.jsonl')  # and --resume reads the scored value back, not the slack session's
    ok &= run([-1.1, -1.05], 0, power=0.14, wobble=4e-5) == (['k180rm1', 'k180rm2'], 'k180rm1', [0.14, 0.14, 0.14])
    DONE.clear()
    load(CKPT)
    ok &= DONE['k180r']['power'] == 0.14 and DONE['k180rm1']['power'] == 0.14
    # 2026-11-24, one session: the incoming best is still re-measured (scored value kept); a new route's own session
    # is its score
    DONE.clear()
    os.remove(CKPT)
    p1 = 0.14 * (1 + 4e-5)
    ok &= run([-1.1, -1.05], 0, power=0.14, wobble=4e-5, one=True) == (['k180rm1', 'k180rm2'], 'k180rm1', [0.14, p1, p1])
    DONE.clear()
    load(CKPT)
    ok &= DONE['k180r']['power'] == 0.14 and DONE['k180rm1']['power'] == p1
    DONE.clear()
    CKPT = None
    for one in (False, True):
        try:
            run([-1.1, -1.05], 0, power=0.14, wobble=1e-3, one=one)
            ok = False
        except SystemExit:
            pass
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
    sta_slack, route, sta, delta, net_index, PATIENCE, ONE_SESSION = saved
    return ok


def selftest_elmore_tags():
    """Part 227: an Elmore candidate's class file is its parent's; is_elmore tells the stage's candidates apart."""
    src = '/x'
    ok = reused_classes({'tag': 'k180rp1m8e70', 'src': 'r'}, src) == ('/x/merged8.slack', 'replace')
    ok &= reused_classes({'tag': 'k180rp1m8e70t', 'src': 'r'}, src) == ('/x/merged8.slack', 'replace')
    ok &= reused_classes({'tag': 'k180im1e35', 'src': 'i'}, src) == ('/x/merged1.slack', 'min')
    ok &= reused_classes({'tag': 'k540re140', 'src': 'r'}, src) == ('/x/base.slack', 'replace')
    ok &= reused_classes({'tag': 'k180rp1m8', 'src': 'r'}, src) == ('/x/merged8.slack', 'replace')
    ok &= [is_elmore({'tag': t}) for t in ('k180rp1m8e70', 'k540re2.5t', 'k180rp1m8', 'base', 'k20i')] == \
        [True, True, False, False, False]
    print('timing_loop elmore tags:', 'pass' if ok else 'FAIL')
    return ok


def selftest_grad_beside(t):
    """Part 253 (the user, 2026-12-12: standard): the Elmore stage runs its ladder with the slack classes' weights and
    again with the arc gradient's -- the second ladder's tags end in d and only its elmore_rows.py calls get --grad --
    in both scoring modes; without a gradient (--no-grad, or grad_arcs.py failing) only the first runs, and a failing
    gradient warns instead of stopping the loop."""
    global route, sta, elmore_cmd, grad_file, ELMORE_GIVEN, TREE, GRAD, LEAN, GRAD_ONLY, GRAD_REF_MIN
    was = (route, sta, elmore_cmd, grad_file, ELMORE_GIVEN, TREE, GRAD, LEAN)
    was_ref = GRAD_REF_MIN
    real_grad_file = grad_file
    routed, cmds = [], []

    def fake_route(d_, nm, wk_, tag, k3, kp, *a, **k):
        routed.append(tag)
        return {'tag': tag, 'k3': k3, 'kp': kp, 'route': os.path.join(wk_, tag + '.route'), 'of': 1.0, 'opens': 0}

    def fake_sta(d_, nm, cands):
        for c in cands:
            c.update(wns=-1.0, tns=-5.0, power=1.0)
        return 10

    def fake_cmd(d_, sf, sm, rows, K, kp, tree=None, grad=None):
        cmds.append(grad)
        return [sys.executable, '-c', f'open({rows!r}, "w"); {tree!r} and open({tree!r}, "w")']
    b = {'tag': 'base', 'k3': 0, 'kp': 0, 'wns': -1.0, 'tns': -9.0, 'power': 1.0, 'of': 1.0, 'delta': 0.0}
    best = {'tag': 'k540r', 'k3': 540, 'kp': 0, 'src': 'r', 'sf': None, 'smode': 'replace', 'delta': -1.0,
            'route': os.path.join(t, 'k540r.route')}
    ok = True
    try:
        route, sta, elmore_cmd, ELMORE_GIVEN, TREE, GRAD = fake_route, fake_sta, fake_cmd, True, True, 0.05
        for lean, gf, want_tags, want_cmds in ((False, '/x/g', ['k540re70t', 'k540re70td'], [None, '/x/g']),
                                               (True, '/x/g', ['k540re70t', 'k540re70td'], [None, '/x/g']),
                                               (False, None, ['k540re70t'], [None])):
            routed.clear()
            cmds.clear()
            LEAN = lean
            grad_file = lambda d_, wk_, n_, gf=gf: gf
            wk = os.path.join(t, f'gb_{lean}_{bool(gf)}')
            os.makedirs(wk, exist_ok=True)
            out = elmore('/x/d', 'des', wk, b, best, [-1, -10, 1, 1e-8], 10, [70.0])
            ok &= routed == want_tags and cmds == want_cmds and [c['tag'] for c in out] == want_tags
        # Part 254: --grad-only skips the slack ladder; --grad-ref-min reaches the builds
        ok &= was_ref == 0.1  # the default since 2026-12-12
        GRAD_ONLY, routed[:], cmds[:] = True, [], []
        grad_file = lambda d_, wk_, n_: '/x/g'
        os.makedirs(os.path.join(t, 'gb_only'), exist_ok=True)
        elmore('/x/d', 'des', os.path.join(t, 'gb_only'), b, best, [-1, -10, 1, 1e-8], 10, [70.0])
        ok &= routed == ['k540re70td'] and cmds == ['/x/g']
        GRAD_ONLY, grad_file = False, lambda d_, wk_, n_: None  # no gradient: the slack ladder all the same
        routed.clear()
        os.makedirs(os.path.join(t, 'gb_only2'), exist_ok=True)
        elmore('/x/d', 'des', os.path.join(t, 'gb_only2'), b, best, [-1, -10, 1, 1e-8], 10, [70.0])
        ok &= routed == ['k540re70t']
        GRAD_REF_MIN = 0.1
        ok &= was[2]('/d', None, 'replace', '/r', 70, 0, '/t', '/g')[-4:] == ['--grad', '/g', '--grad-ref-min', '0.1']
        ok &= '--grad-ref-min' not in was[2]('/d', None, 'replace', '/r', 70, 0, '/t')
        GRAD_REF_MIN = 0.0
        ok &= '--grad-ref-min' not in was[2]('/d', None, 'replace', '/r', 70, 0, '/t', '/g')
        # Part 254 (the user, 2026-12-12): no gradient ladder on the mempool_group / mempool_cluster designs unless asked
        ok &= not grad_wanted('/x/blind/mempool_group', {}) and not grad_wanted('/x/visible/mempool_cluster/', {})
        ok &= grad_wanted('/x/blind/mempool_group', {'--grad': None})
        ok &= grad_wanted('/x/visible/mempool_cluster', {'--grad-only': None})
        ok &= grad_wanted('/x/blind/mempool_tile_wrap', {}) and grad_wanted('/x/visible/ariane', {})
        ok &= not grad_wanted('/x/visible/ariane', {'--no-grad': None}) and grad_wanted(None, {})
        GRAD = 0.05  # the real grad_file on a folder with no design: a warning and None, never an exception
        ok &= real_grad_file(os.path.join(t, 'nodesign'), t, 10) is None
    finally:
        route, sta, elmore_cmd, grad_file, ELMORE_GIVEN, TREE, GRAD, LEAN = was
        GRAD_ONLY, GRAD_REF_MIN = False, was_ref
    print('timing_loop grad beside:', 'pass' if ok else f'FAIL {routed} {cmds}')
    return ok


def selftest_reuse_tags(t):
    """Part 251: --reuse with the Elmore stage re-run from the same parent (Part 250) made a new candidate under a reused
    row's tag: both shared one route path (the new route overwrote where the reused one is restored) and one scores
    entry (the reused row took the new one's by_session, and its "fresh" re-score measured the new route). Here the
    reused row A is the better one: it must stay the answer, with its own route, and the new candidates must get tags
    no reused row has -- in the Elmore stage and in refinement's rounds (a patience run leaves rounds after its best)."""
    global route, sta, elmore_cmd, CKPT, SESSION_BIN, ELMORE_GIVEN, TREE, GRAD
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
    score = {'A\n': -50.0, 'B\n': -55.0}  # what OpenROAD would measure on each route's content (B is worse)
    routed = []

    def fake_route(d_, nm, wk_, tag, k3, kp, *a, **k):
        p = os.path.join(wk_, tag + '.route')
        open(p, 'w').write('B\n')
        routed.append(tag)
        return {'tag': tag, 'k3': k3, 'kp': kp, 'route': p, 'of': 10.0, 'opens': 0}

    def fake_sta(d_, nm, cands):
        for c in cands:
            unpack(c)
            c.update(wns=-1.0, tns=score[open(c['route']).read()], power=2.0, by_session=bool(SESSION_BIN))
            save(c)
        return 100
    was = (route, sta, elmore_cmd, CKPT, SESSION_BIN, ELMORE_GIVEN, TREE, GRAD)
    route, sta, CKPT, SESSION_BIN, ELMORE_GIVEN, TREE, GRAD = fake_route, fake_sta, os.path.join(wk, 'scores.jsonl'), \
        '/x/openroad_inc', True, False, None
    elmore_cmd = lambda d_, sf, sm, rows, K, kp, tree=None, grad=None: [sys.executable, '-c', 'open(%r, "w")' % rows]
    try:
        top = reuse(dd, 'des2', wk, src, 0, time.time(), [560.0])
    finally:
        route, sta, elmore_cmd, CKPT, SESSION_BIN, ELMORE_GIVEN, TREE, GRAD = was
        DONE.clear()
        RESERVED.clear()
    reused = {'base', 'k540rp1m10', 'k540rp1m11', 'k540rp1m10e560'}
    ok = len(routed) == 1 and routed[0] not in reused and is_elmore({'tag': routed[0]})
    unpack(top)  # as main() does before copying the answer to --out
    ok &= top['tag'] == 'k540rp1m10e560' and top['tns'] == -50.0 and open(top['route']).read() == 'A\n'
    rows = [l.split('\t')[0] for l in open(os.path.join(wk, 'refine.tsv')) if not l.startswith(('#', 'tag\t'))]
    ok &= len(rows) == len(set(rows)) == 5
    # refinement from a reused best numbers its rounds past every reused round of the same strength and power term
    ok &= refine_start({'tag': 'k540rp1m10', 'k3': 540, 'src': 'r', 'kp': 1}, reused) == 12
    ok &= refine_start({'tag': 'k540rp1m10e560', 'k3': 540, 'src': 'r', 'kp': 1}, reused) == 12
    ok &= refine_start({'tag': 'k540rp1m10', 'k3': 540, 'src': 'r', 'kp': 1}, {'k540rp1m10'}) == 11
    ok &= refine_start({'tag': 'k20i', 'k3': 20, 'src': 'i', 'kp': 0}, {'k20i', 'k540rp1m3'}) == 1
    print('timing_loop reuse tags:', 'pass' if ok else f'FAIL (routed {routed}, top {top["tag"]} {top["tns"]}, rows {rows})')
    return ok


def selftest_session_script():
    """Part 227: timing_server.tcl loads the design exactly as timing_slack.tcl does (its lines from DESIGN_NAME to
    setRC.tcl are the slack script's, line for line), and walks the failing paths with the same steps."""
    def block(path):
        lines = open(path).read().split('\n')
        i = next(k for k, l in enumerate(lines) if l.startswith('set DESIGN_NAME'))
        j = next((k for k, l in enumerate(lines) if l.startswith('source') and 'NanGate45/setRC' in l), len(lines))
        return lines[i:j + 1]
    srv, slk = open(SERVER_TCL).read(), open(SLACK_TCL).read()
    ok = block(SERVER_TCL) == block(SLACK_TCL)
    for key in ('find_timing_paths -path_delay max -group_count 100000000 -endpoint_count 1 -slack_max 0.0',
                '-slack_min [lindex $edges $i] -slack_max [lindex $edges [expr {$i + 1}]]]',
                'set key "[get_full_name [get_property $p endpoint]] [get_property $p endpoint_clock]"',
                'if {![dict exists $worst $nm] || $s < [dict get $worst $nm]} { dict set worst $nm $s }',
                'lappend edges [expr {$wns_ui / pow(2.0, $k)}]'):
        ok &= key in srv and key in slk
    # Part 243: with_output_to_variable around report_power frees a temporary-string slot OpenSTA hands out again
    # (heap-use-after-free; the cloud session crashed on it), so the session writes its reports through the file redirect
    code = '\n'.join(l.split('#')[0] for l in srv.split('\n'))
    ok &= 'with_output_to_variable' not in code and 'sta::redirect_file_begin' in code
    # Part 243: `get_property ... points` leaks one unowned PathRef per point, every walk (~30 GB per walk on
    # mempool_cluster): the session walks `[$p path] pins` up to `startpoint` instead
    ok &= re.search(r'get_property\s+\S+\s+points', code) is None and '[$p path] pins' in code
    print('timing_loop session script:', 'pass' if ok else 'FAIL')
    return ok


def selftest_manifest_compare():
    """Part 257: the resume check (compare_manifest) on made-up manifests: each field that must match, the allowed changes, a reseeded legacy folder."""
    ok = True
    base = {'design': {'name': 'x'}, 'router': 'r1', 'router_settings': {'A': '1'}, 'openroad': 'o', 'evaluator': 'e',
            'scripts': {'s.py': 'h1'}, 'endpoints': None, 'power': 'uniform', 'rows_activity': False,
            'grad': {'gamma': 0.05, 'ref_min': 0.1}, 'refine': 48, 'patience': 3, 'lean': False, 'session': None,
            'two_sessions': False, 'k3': [20, 180, 540], 'classes': 'both', 'elmore': [35.0], 'tree': True,
            'grad_on': True, 'grad_only': False}
    kp0 = {'base': 0, 'k20i': 0}
    kp1 = dict(kp0, k20ip1=1)

    def cmp(old_upd, new_upd, tags, allow=(), accept=False):
        return compare_manifest({**base, **old_upd}, {**base, **new_upd}, tags, set(allow), accept)
    pr, no = cmp({}, {}, kp1)
    ok &= pr == [] and no == []
    pr, no = cmp({}, {'router': 'r2'}, kp0)  # another router build: refused, or allowed and noted
    ok &= len(pr) == 1 and pr[0].startswith('router differs')
    pr, no = cmp({}, {'router': 'r2'}, kp0, allow=['router'])
    ok &= pr == [] and any('allowed by --allow-changed router' in x for x in no)
    pr, no = cmp({}, {'router_settings': {'A': '2', 'B': '3'}}, kp0)  # a leaked or changed router setting
    ok &= len(pr) == 1 and 'A 1 -> 2' in pr[0] and 'B unset -> 3' in pr[0]
    pr, no = cmp({}, {'power': 'activity'}, kp1)  # Part 256's clash, other way round: refused when kp > 0 is cached
    ok &= len(pr) == 1 and pr[0].startswith('power differs')
    pr, no = cmp({'power': 'activity'}, {'power': 'uniform'}, kp1)  # --no-activity on an activity run (item 2)
    ok &= len(pr) == 1
    pr, no = cmp({}, {'power': 'activity'}, kp0)  # nothing cached that it applies to: allowed, noted
    ok &= pr == [] and any(x.startswith('power:') for x in no)
    pr, no = cmp({'power': {'file': '/a', 'sha256': 'h'}}, {'power': {'file': '/b', 'sha256': 'h2'}}, kp1)  # item 2
    ok &= len(pr) == 1
    pr, no = cmp({'power': {'file': '/a', 'sha256': 'h'}}, {'power': {'file': '/b', 'sha256': 'h'}}, kp1)  # same file
    ok &= pr == []
    pr, no = cmp({}, {'rows_activity': True}, kp1)  # item 2: --rows-activity toggled
    ok &= len(pr) == 1
    pr, no = cmp({}, {'rows_activity': True}, kp0)
    ok &= pr == []
    pr, no = cmp({}, {'grad': {'gamma': 0.1, 'ref_min': 0.1}}, dict(kp0, k20im1e35td=0))  # item 1
    ok &= len(pr) == 1 and pr[0].startswith('grad differs')
    pr, no = cmp({}, {'grad': {'gamma': 0.1, 'ref_min': 0.1}}, kp0)
    ok &= pr == []
    pr, no = cmp({'scripts': {'s.py': 'h0'}}, {}, kp0)
    ok &= len(pr) == 1 and 's.py changed' in pr[0]
    reseeded = {f: 'unrecorded' for f in MUST if f not in ('power', 'rows_activity', 'grad')}
    reseeded.update(power=None, rows_activity=None, grad=None)
    pr, no = compare_manifest(reseeded, {**base, 'power': 'activity'}, kp0, set())  # a reseeded legacy folder
    ok &= len(pr) == len(MUST) - 3 and all('cannot be verified' in x for x in pr)
    pr, no = compare_manifest(reseeded, {**base, 'power': 'activity'}, kp0, set(), True)
    ok &= pr == [] and sum('NOT VERIFIED' in x for x in no) == len(MUST) - 3
    pr, no = cmp({}, {'refine': 4, 'k3': [20]}, kp1)  # loop control: allowed, each change noted
    ok &= pr == [] and sum('changed from' in x for x in no) == 2
    return ok


def selftest_manifest_ignored(t):
    """Part 257: the ignored options and the router-settings listing (from a stand-in router)."""
    ok = True
    # ignored options (logged)
    ig = dict(ignored_options({'--tree': None, '--refine': '0', '--patience': '2', '--two-sessions': None,
                               '--rows': None, '--grad-gamma': '0.1'}, [], False))
    ok &= set(ig) == {'--tree', '--patience', '--two-sessions', '--rows', '--grad-gamma'}
    ig = dict(ignored_options({'--grad-ref-min': '0.2'}, [35.0], False))  # a GRAD_SKIP design without --grad
    ok &= 'GRAD_SKIP' in ig.get('--grad-ref-min', '')
    ok &= ignored_options({'--grad-ref-min': '0.2', '--refine': '4', '--patience': '1'}, [35.0], True) == []
    # the router's settings listing, from a stand-in router
    fake = os.path.join(t, 'fake_router.sh')
    with open(fake, 'w') as f:
        f.write('#!/bin/sh\necho "PD39ROUTE_A   int   a thing  [default: 1]  [set: 7]"\n'
                'echo "PD39ROUTE_B   int   b thing  [default: 2]"\n')
    os.chmod(fake, 0o755)
    ok &= router_settings(fake, dict(os.environ)) == {'PD39ROUTE_A': '7'}
    return ok


def selftest_manifest_check_run(t):
    """Part 257 / 258: check_run's refusals of options that would be ignored or would clash."""
    import contextlib
    import io
    ok = True
    # check_run's refusals (the rest of its problems -- tools missing on CI -- are ignored here)
    src = os.path.join(t, 'oldloop')
    os.makedirs(src, exist_ok=True)
    open(os.path.join(src, 'loop.tsv'), 'w').write('tag\\n')
    design = os.path.join(t, 'des')
    os.makedirs(design, exist_ok=True)

    def problems(argv):
        e = io.StringIO()
        with contextlib.redirect_stderr(e), contextlib.redirect_stdout(io.StringIO()):
            try:
                check_run(argv)
            except SystemExit:
                pass
        return e.getvalue()
    w = os.path.join(t, 'w')
    txt = problems([design, w, '--reuse', src, '--k3', '20', '--classes', 'input'])
    ok &= '--k3 has no effect with --reuse' in txt and '--classes has no effect with --reuse' in txt
    ok &= 'has no activity.mult' in txt  # item 6
    ok &= 'has no activity.mult' not in problems([design, w, '--reuse', src, '--no-activity'])
    txt = problems([design, w, '--rows-activity', '--no-activity', '--allow-changed', 'router,bogus',
                    '--accept-unrecorded'])
    ok &= '--rows-activity and --no-activity contradict' in txt and 'got bogus' in txt
    ok &= '--allow-changed applies only to --resume or --reuse' in txt
    ok &= '--accept-unrecorded applies only to --resume or --reuse' in txt
    # Part 258: an exported SLACK_BANDS is refused (it would no longer reach the scripts); --slack-bands is checked
    os.environ['SLACK_BANDS'] = '16'
    try:
        txt = problems([design, w, '--slack-bands', '0'])
    finally:
        del os.environ['SLACK_BANDS']
    ok &= 'give --slack-bands 16 instead' in txt and "--slack-bands takes a band count >= 1 (got '0')" in txt
    ok &= 'SLACK_BANDS' not in problems([design, w, '--slack-bands', '16'])
    return ok


def selftest_manifest_environments():
    """Part 258: every candidate's environment is built from nothing and sealed; a script's is built from nothing."""
    ok = True
    # Part 258: every candidate's environment is built from nothing and sealed; a script's is built from nothing
    os.environ['PD39ROUTE_SLOW_PLATEAU'] = '3,1,0'
    try:
        env = settings_env.clean_env(route_env(180, 1, extra={'PD39ROUTE_TIMING_ROWS': 'x.rows'}))
        tenv = tool_env({'DESIGN': 'ariane', 'SLACK_BANDS': '16'})
        notes = settings_notes()
    finally:
        del os.environ['PD39ROUTE_SLOW_PLATEAU']
    seal = set(env[settings_env.SEAL].split(','))
    ok &= 'PD39ROUTE_SLOW_PLATEAU' not in env and seal == {k for k in env if settings_env.SETTING_SHAPE.match(k)} - \
        {settings_env.SEAL} and {'PD39ROUTE_TIMING_ROWS', 'PD39ROUTE_TIMING_LAYERS', 'PD37ROUTE_THREADS'} <= seal
    ok &= tenv.get('DESIGN') == 'ariane' and tenv.get('SLACK_BANDS') == '16' and settings_env.SEAL not in tenv and \
        not any(settings_env.SETTING_SHAPE.match(k) for k in tenv)
    rec = candidate_record(route_env(180, 1, extra={'PD39ROUTE_TIMING_ROWS': 'x.rows'}))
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


def selftest_power_mult():
    """Part 245 / 253: --power-mult and --grad reach the candidates that use them and no others; --resume refuses uniform-power scores under the activity term."""
    import tempfile
    global POWER_MULT, ROWS_ACTIVITY
    # Part 245: --power-mult reaches every candidate with the power term on, and no other
    keep, POWER_MULT = POWER_MULT, '/x/vmg.mult'
    ok_pm = (route_env(180, 4).get('PD39ROUTE_POWER_MULT') == '/x/vmg.mult' and 'PD39ROUTE_POWER_MULT' not in route_env(180, 0)
             and route_env(180, 4)['PD39ROUTE_POWER_LAYERS'] == '4')
    ok_pm &= '--power-mult' not in elmore_cmd('/x/d', None, 'replace', '/x/r', 70, 1, '/x/t')  # off by default
    ROWS_ACTIVITY = True
    cmd = elmore_cmd('/x/d', None, 'replace', '/x/r', 70, 1, '/x/t')
    ok_pm &= cmd[-2:] == ['--power-mult', '/x/vmg.mult'] and '--power-mult' not in elmore_cmd('/x/d', None, 'replace',
                                                                                              '/x/r', 70, 0)
    POWER_MULT = None
    ok_pm &= 'PD39ROUTE_POWER_MULT' not in route_env(180, 4) and '--power-mult' not in elmore_cmd('/x/d', None, 'x', '/x/r', 70, 1)
    POWER_MULT, ROWS_ACTIVITY = keep, False
    # Part 253: --grad passes the gradient file to elmore_rows.py, and its tags (...eKtd) are Elmore tags that keep
    # their parent's round (the class source of a reused one)
    ok_pm &= elmore_cmd('/x/d', None, 'replace', '/x/r', 70, 1, '/x/t', '/x/g')[-4:] == ['--grad', '/x/g', '--grad-ref-min', '0.1']  # Part 254: floor 0.1 by default
    ok_pm &= '--grad' not in elmore_cmd('/x/d', None, 'replace', '/x/r', 70, 1, '/x/t')
    ok_pm &= is_elmore({'tag': 'k540rp1m10e70td'}) and is_elmore({'tag': 'k540rp1m10e70tdg2'})
    ok_pm &= reused_classes({'tag': 'k540rp1m10e70td', 'src': 'r'}, '/s') == ('/s/merged10.slack', 'replace')
    if not ok_pm:
        print('timing_loop selftest: --power-mult / --grad FAIL')
    with tempfile.TemporaryDirectory() as td:  # Part 245: --resume refuses uniform-power scores under the activity term
        keep_done = dict(DONE)
        DONE.clear()
        DONE.update({'k180r': {'kp': 0}, 'k180rp1': {'kp': 1}})
        ok_pm &= activity_resume_check(td) is not None and 'k180rp1' in activity_resume_check(td)
        open(os.path.join(td, 'activity.mult'), 'w').close()
        ok_pm &= activity_resume_check(td) is None
        DONE.clear()
        DONE.update({'k180r': {'kp': 0}})
        os.remove(os.path.join(td, 'activity.mult'))
        ok_pm &= activity_resume_check(td) is None
        DONE.clear()
        DONE.update(keep_done)
    return ok_pm


def selftest_merge_slack(t):
    """The merge keeps every net and its worst slack and ignores comments; returns the merged slacks."""
    a, b = os.path.join(t, 'a.slack'), os.path.join(t, 'b.slack')
    open(a, 'w').write('# a\n3 -1.0e-10\n7 -5.0e-10\n')
    open(b, 'w').write('# b\n7 -2.0e-10\n9 -3.0e-10\n\n')
    got = {int(l.split()[0]): float(l.split()[1]) for l in open(merge_slack([a, b], os.path.join(t, 'm')))
           if not l.startswith('#')}
    return got


def selftest_settle_fresh():
    """Part 247: settle_fresh re-scores the leader; when its fresh numbers drop it behind a rival, the rival is re-scored."""
    # Part 247: settle_fresh re-scores the leader; when its fresh numbers drop it behind a rival, the rival is re-scored
    global confirm_fresh
    real_cf, calls = confirm_fresh, []

    def fake_cf(d, name, c):
        calls.append(c['tag'])
        c['by_session'] = False
        c['tns'] += {'a': 50.0, 'r': 1.0}[c['tag']]  # a's fresh TNS is worse (higher delta); r's barely moves

    confirm_fresh = fake_cf
    try:
        b0 = {'tag': 'base', 'wns': 0.0, 'tns': 0.0, 'power': 1.0, 'of': 0.0, 'delta': 0.0}
        a = {'tag': 'a', 'wns': 0.0, 'tns': -100.0, 'power': 1.0, 'of': 0.0, 'by_session': True}
        r = {'tag': 'r', 'wns': 0.0, 'tns': -90.0, 'power': 1.0, 'of': 0.0, 'by_session': True}
        w0 = [0.0, 1.0, 0.0, 0.0]  # delta = TNS change: a -100 leads r -90 until a's fresh TNS is -50
        for c in (a, r):
            c['delta'] = delta(c, b0, w0, 1)
        top = settle_fresh('/x', 'x', [b0, a, r], b0, w0, 1)
        ok_sf = top is r and calls == ['a', 'r'] and abs(r['delta'] + 89.0) < 1e-9
    finally:
        confirm_fresh = real_cf
    print('timing_loop settle_fresh:', 'pass' if ok_sf else f'FAIL ({calls}, {top["tag"]})')
    return ok_sf


def selftest_files_and_counts(t):
    """Tags, the lean pack / unpack of routes, the scores file, the slack counts, the endpoint count and the reused classes."""
    ok = True
    ok &= tag_of({'k3': 540, 'src': 'r', 'kp': 0}, 1) == 'k540rm1'
    ok &= tag_of({'k3': 180, 'src': 'i', 'kp': 4}, 2) == 'k180ip4m2'
    global LEAN  # --lean: a pruned route is compressed, the kept one is not, and unpack restores it exactly
    r1, r2 = os.path.join(t, 'x.route'), os.path.join(t, 'y.route')
    open(r1, 'w').write('net0\n(\n0 0 1 0 5 1\n)\n'); shutil.copyfile(r1, r2)
    LEAN, c1, c2 = True, {'route': r1}, {'route': r2}
    prune([c1, c2], c2)
    ok &= not os.path.exists(r1) and os.path.exists(r1 + '.xz') and os.path.exists(r2)
    unpack(c1)
    ok &= filecmp.cmp(r1, r2, shallow=False)
    LEAN = False
    global CKPT, N_SAVED  # scores.jsonl: every field round-trips exactly, the latest value wins, endpoints kept
    CKPT, N_SAVED = os.path.join(t, 'scores.jsonl'), None
    save({'tag': 'k20r', 'k3': 20, 'kp': 0, 'route': r1, 'of': 178597927.0813, 'opens': 0})
    save({'tag': 'k20r', 'wns': -0.28017923, 'tns': -63180.6796875, 'power': 23.466699 + 1e-12})
    save(n=1443997)
    keep_done = dict(DONE)
    DONE.clear(); N_SAVED = None
    load(CKPT)
    ok &= DONE == keep_done and N_SAVED == 1443997 and 'route' not in DONE['k20r']
    ok &= DONE['k20r']['power'] == 23.466699 + 1e-12 and DONE['k20r']['of'] == 178597927.0813
    DONE.clear(); CKPT, N_SAVED = None, None
    # Part 215: the slack session's skip counts, from the fixed script's line and from the older one's
    ok &= slack_counts('x\nSKIPPEDPATHS 0 BADPOINTS 6278\nSLACKNETS 9263\n') == (0, 6278)
    ok &= slack_counts('SKIPPEDPATHS 6278\n') == (6278, None)
    global N_ENDPOINTS  # Part 215: --endpoints replaces the measured count in the score change
    b0 = {'wns': -1.0, 'tns': -100.0, 'power': 1.0, 'of': 0.0}
    c0 = {'wns': -1.0, 'tns': -50.0, 'power': 1.0, 'of': 0.0}
    ok &= abs(delta(c0, b0, [0, -1, 0, 0], 10) - -5.0) < 1e-12
    N_ENDPOINTS = 25
    ok &= abs(delta(c0, b0, [0, -1, 0, 0], 10) - -2.0) < 1e-12
    N_ENDPOINTS = None
    # the contest's counts: a blind design's folder, by path or through a symlink; a visible one gets none
    ok &= contest_endpoints('/x/blind/mempool_tile_wrap') == 13350 and contest_endpoints('/x/blind/mempool_group/') == 347869
    ok &= contest_endpoints('/x/visible/mempool_tile_wrap') is None and contest_endpoints('/x/blind/unknown') is None
    os.makedirs(os.path.join(t, 'blind', 'ariane'))
    os.symlink(os.path.join(t, 'blind', 'ariane'), os.path.join(t, 'ariane_link'))
    ok &= contest_endpoints(os.path.join(t, 'ariane_link')) == 20218
    # Part 215, --reuse: the class source of an earlier loop's candidate, and a route restored from the loop's copy
    ok &= reused_classes({'tag': 'k20ip1m1', 'src': 'i'}, '/s') == ('/s/merged1.slack', 'min')
    ok &= reused_classes({'tag': 'k540rm3', 'src': 'r'}, '/s') == ('/s/merged3.slack', 'replace')
    ok &= reused_classes({'tag': 'k180r', 'src': 'r'}, '/s') == ('/s/base.slack', 'replace')
    ok &= reused_classes({'tag': 'k20ip1', 'src': 'i'}, '/s') == (None, 'replace')
    os.makedirs(os.path.join(t, 'src'))
    subprocess.run(['xz', '-k', '-c', r2], stdout=open(os.path.join(t, 'src', 'z.route.xz'), 'wb'), check=True)
    c3 = {'route': os.path.join(t, 'z.route'), 'packed': os.path.join(t, 'src', 'z.route.xz')}
    unpack(c3)
    ok &= filecmp.cmp(c3['route'], r2, shallow=False) and not os.path.exists(c3['route'] + '.tmp')
    # Part 227: an earlier loop run without --lean left its route uncompressed; a route found nowhere stops the loop
    shutil.copyfile(r2, os.path.join(t, 'src', 'v.route'))
    c4 = {'tag': 'v', 'route': os.path.join(t, 'v.route'), 'packed': os.path.join(t, 'src', 'v.route.xz'),
          'orig': os.path.join(t, 'src', 'v.route')}
    ok &= not os.path.exists(c4['route'])
    unpack(c4)
    ok &= filecmp.cmp(c4['route'], r2, shallow=False)
    try:
        unpack({'tag': 'w', 'route': os.path.join(t, 'w.route'), 'packed': os.path.join(t, 'src', 'w.route.xz')})
        ok = False
    except SystemExit:
        pass
    return ok


def selftest_reuse_stage(t):
    """Part 215 / 227: --reuse --refine 0 hands the Elmore stage the strengths it was given and the best's classes; returns whether it held and what the stage saw."""
    ok = True
    # --reuse --refine 0 hands the Elmore stage the strengths it was given and the best's classes (2026-11-21: a
    # local list of merged-file numbers once shadowed the strengths, and blind mempool_cluster was routed at K 1)
    global elmore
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
    seen, real = {}, elmore
    elmore = lambda d_, nm, wk_, b_, best_, w_, n_, ks_: seen.update(ks=list(ks_), sf=best_['sf'], tag=best_['tag']) or []
    reuse(dd, 'des', wk, src, 0, time.time(), [35.0, 70.0])
    elmore = real
    RESERVED.clear()
    ok &= seen == {'ks': [35.0, 70.0], 'sf': os.path.join(src, 'merged1.slack'), 'tag': 'k20ip1m1'}
    ok &= not os.path.exists(os.path.join(wk, 'k20ip1m1.route'))  # the best's route is not unpacked for the stage
    return ok, seen


def selftest_elmore_ladder():
    """Part 229: which strengths the Elmore stage tries, and where the tree or the rows are used."""
    ok = True
    # 2026-11-22: the higher strengths are tried at timing strength 540 only, never when --elmore was given
    global ELMORE_GIVEN
    was, ELMORE_GIVEN = ELMORE_GIVEN, False
    ok &= elmore_ks({'k3': 540}, ELMORE_LADDER) == [35, 70, 140, 280, 560]
    ok &= elmore_ks({'k3': 180}, ELMORE_LADDER) == [35, 70, 140] and elmore_ks({'k3': 540}, []) == []
    ok &= elmore_ks({'k3': 540}, [280, 1000]) == [280, 1000, 560]
    ELMORE_GIVEN = True
    ok &= elmore_ks({'k3': 540}, [35.0]) == [35.0]
    # Part 229: the tree below, the rows at the added 280 / 560; a strength given by --elmore keeps the tree
    global TREE
    tr_was, TREE = TREE, True
    ok &= elmore_plan({'k3': 540}, [280.0, 560.0]) == [(280.0, True), (560.0, True)]
    ELMORE_GIVEN = False
    ok &= elmore_plan({'k3': 540}, ELMORE_LADDER_TREE) == [(35, True), (50, True), (70, True), (100, True),
                                                            (140, True), (280, False), (560, False)]
    ok &= elmore_plan({'k3': 180}, ELMORE_LADDER_TREE) == [(k, True) for k in ELMORE_LADDER_TREE]
    TREE = False
    ok &= elmore_plan({'k3': 540}, ELMORE_LADDER) == [(k, False) for k in [35, 70, 140, 280, 560]]
    TREE = tr_was
    ELMORE_GIVEN = was
    return ok


def selftest():
    """The Part 188 helpers on hand-made files: the merge keeps every net and its worst slack, ignores
    comments, and the refined candidate's tag names its strength, source, power term and round."""
    import tempfile
    t = tempfile.mkdtemp()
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
    print('timing_loop selftest:', 'pass' if ok else f'FAIL {got} {seen}')
    shutil.rmtree(t)
    return ok


# Part 257 (the user, 2026-12-12: "any attempt to resume must verify that the selected options are compatible with the
# ones from the run being resumed"; "any terms that are ignored are flagged in the logs as being ignored"). A run writes
# WORK/run.json -- what its cached files and scores depend on -- and --resume / --reuse compare the current options with
# it before any work. MUST fields must match (or be named in --allow-changed, which is logged); the loop-control options
# may change and each change is logged. A folder from before Part 257 has no run.json: --accept-unrecorded resumes it
# anyway, and the log lists every field it could not verify.
MANIFEST = 'run.json'
MANIFEST_NOW = {}  # this run's manifest, kept up to date in WORK/run.json
MUST = ('design', 'router', 'router_settings', 'openroad', 'evaluator', 'scripts', 'endpoints', 'power',
        'rows_activity', 'grad')
CONTROL = ('refine', 'patience', 'lean', 'session', 'two_sessions', 'k3', 'classes', 'elmore', 'tree', 'grad_on',
           'grad_only', 'slack_bands')
MANIFEST_SCRIPTS = ('elmore_rows.py', 'grad_arcs.py', 'power_mult.py', 'activity_dump.tcl', 'timing_slack.tcl',
                    'timing_loop.tcl', 'timing_server.tcl', 'route_diff.py')
GRAD_TAG = re.compile(r'e[\d.]+t?d$')  # an Elmore candidate routed with the arc gradient's weights (Part 253)


def sha256_file(path):
    import hashlib
    h = hashlib.sha256()
    try:
        with open(path, 'rb') as f:
            for b in iter(lambda: f.read(1 << 20), b''):
                h.update(b)
    except OSError:
        return None
    return h.hexdigest()


def design_fingerprint(d):
    """The design's files: size each, and SHA-256 of those under 64 MB (a mempool_cluster .net is not hashed)."""
    name = os.path.basename(d.rstrip('/'))
    out = {'name': name}
    for ext in ('.cap', '.net', '.def', '.sdc'):
        f = os.path.join(d, name + ext)
        if os.path.exists(f):
            size = os.path.getsize(f)
            out[ext] = {'size': size, **({'sha256': sha256_file(f)} if size < (64 << 20) else {})}
    return out


def router_settings(router, env):
    """Every router setting a candidate gets (the settings files and the caller's environment), as the router itself
    reports them (`--settings`: [set: value]); the per-candidate timing and power settings are not in it."""
    r = subprocess.run([router, '--settings'], env=env, capture_output=True, text=True)
    out = {}
    for line in r.stdout.splitlines():
        m = re.match(r'(\S+)\s.*\[set: (.*)\]\s*$', line)
        if m:
            out[m.group(1)] = m.group(2)
    return out


def manifest_now(d, opts, ks, power, grad_on):
    """This run's manifest (Part 257): the MUST fields, the loop-control options, and the options it ignores."""
    base = route_env(0, 0)
    return {
        'design': design_fingerprint(d), 'router': sha256_file(ROUTER),
        'router_settings': router_settings(ROUTER, settings_env.clean_env(base)),
        'openroad': sha256_file(OPENROAD.removesuffix('.pinned')),  # the binary, not its launcher
        'evaluator': sha256_file(EVALUATOR),
        'scripts': {f: sha256_file(os.path.join(GR, f)) for f in MANIFEST_SCRIPTS},
        'endpoints': N_ENDPOINTS, 'power': power, 'rows_activity': ROWS_ACTIVITY,
        'grad': {'gamma': GRAD, 'ref_min': GRAD_REF_MIN} if grad_on else None,
        'refine': int(opts['--refine']) if '--refine' in opts else REFINE_ROUNDS,
        'patience': PATIENCE, 'lean': LEAN, 'session': SESSION_BIN, 'two_sessions': not ONE_SESSION,
        'k3': K3_LADDER, 'classes': opts.get('--classes', 'both'), 'elmore': ks, 'tree': TREE,
        'grad_on': grad_on, 'grad_only': GRAD_ONLY, 'slack_bands': SLACK_HELPERS.get('SLACK_BANDS'),
        'ignored': [f'{o}: {why}' for o, why in ignored_options(opts, ks, grad_on)],
        'argv': sys.argv[1:], 'started': time.strftime('%Y-%m-%d %H:%M:%S %Z'),
    }


def power_now():
    """The power term's per-net multipliers as the manifest records them: 'uniform', 'activity' (made in this folder;
    its file's SHA-256 once made), or {'file': ..., 'sha256': ...} for --power-mult."""
    if POWER_MULT:
        return {'file': POWER_MULT, 'sha256': sha256_file(POWER_MULT)}
    return 'activity' if ACTIVITY else 'uniform'


def same_power(a, b):
    """Whether two manifests' power fields give the same multipliers ('activity' and a made file's hash agree)."""
    def norm(x):
        return x['sha256'] if isinstance(x, dict) else x
    return norm(a) == norm(b) or {norm(a), norm(b)} == {'activity'}


def compare_manifest(old, new, done_tags, allow, accept_unrecorded=False, what='the earlier run'):
    """Part 257: (problems, notes) for resuming `old` with `new`'s options. done_tags: the candidates the earlier run
    has scores for. A MUST field that differs is a problem unless named in allow (then a note). power / rows_activity
    matter only if a power candidate (kp > 0) is cached, grad only if a gradient candidate is; 'unrecorded' (a folder
    seeded from a loop older than Part 257, gr/activity_reseed.py) and None (no candidate it applies to) never clash
    but are noted."""
    problems, notes = [], []
    kp_cached = any(kp > 0 for kp in done_tags.values())
    grad_cached = any(GRAD_TAG.search(t) for t in done_tags)
    for f in MUST:
        a, b = old.get(f, 'unrecorded'), new.get(f)
        if f == 'power':
            if a is None or not kp_cached:
                if a not in (None, b) and not same_power(a, b):
                    notes.append(f'power: {what} used {a!r}; no power candidate is cached, so {b!r} applies cleanly')
                continue
            if same_power(a, b):
                continue
        elif f == 'rows_activity' and (a is None or not kp_cached):
            continue
        elif f == 'grad':
            if a is None or b is None or not grad_cached:
                continue
        elif a == b:
            continue
        if a == 'unrecorded':
            if accept_unrecorded:
                notes.append(f'{f}: not recorded by {what}; NOT VERIFIED (--accept-unrecorded)')
            else:
                problems.append(f'{f}: not recorded by {what}, so it cannot be verified (--accept-unrecorded resumes '
                                f'anyway and logs it as not verified)')
            continue
        if f == 'router_settings':
            diff = sorted(k for k in set(a) | set(b) if a.get(k) != b.get(k))
            detail = ', '.join(f'{k} {a.get(k, "unset")} -> {b.get(k, "unset")}' for k in diff)
        elif f == 'scripts':
            detail = ', '.join(sorted(k for k in set(a) | set(b) if a.get(k) != b.get(k))) + ' changed'
        else:
            detail = f'{a!r} -> {b!r}'
        if f in allow:
            notes.append(f'{f} differs from {what} ({detail}); allowed by --allow-changed {f}')
        else:
            problems.append(f'{f} differs from {what}: {detail} (--allow-changed {f} resumes anyway)')
    for f in CONTROL:
        a, b = old.get(f, 'unrecorded'), new.get(f)
        if a != b and a != 'unrecorded':
            notes.append(f'{f} changed from {a!r} to {b!r} (allowed: it controls what runs next, not what is cached)')
    return problems, notes


def ignored_options(opts, ks, grad_on):
    """Part 257: the options given that this run will not act on, each with the reason (logged, and kept in run.json)."""
    out = []
    if '--tree' in opts:
        out.append(('--tree', 'the path-aware tree is already the standard (Part 227)'))
    rounds = int(opts['--refine']) if '--refine' in opts else REFINE_ROUNDS
    for o in ('--patience', '--two-sessions'):
        if o in opts and rounds == 0:
            out.append((o, 'refinement is off (--refine 0)'))
    if '--rows' in opts and not ks:
        out.append(('--rows', 'the Elmore stage is off (--elmore 0)'))
    for o in ('--grad-gamma', '--grad-ref-min', '--grad-only'):
        if o in opts and (not ks or not grad_on):
            out.append((o, 'the Elmore stage is off (--elmore 0)' if not ks else
                        'no gradient ladder on this design (Part 254, GRAD_SKIP; --grad runs it)'))
    if '--rows-activity' in opts and not ks:
        out.append(('--rows-activity', 'the Elmore stage is off (--elmore 0)'))
    return out


ROUTE_FILES = ['@standard.env', '@standard24.env', '@fast24.env']


def candidate_record(settings):
    """The record line for one router run (the user, 2026-12-13: each documented record names the router generation
    and the configuration): the settings files, then every value this candidate sets beyond them."""
    files, _, _ = settings_env.resolve(ROUTE_FILES)
    extra = [f'{k}={v}' for k, v in sorted(settings.items()) if files.get(k) != v]
    return settings_env.record_line(settings_env.provenance(ROUTER, ROUTE_FILES + extra, settings))


def settings_notes():
    """Part 258: what the log says about where the settings come from -- every value one settings file replaces in an
    earlier one (an `override` line), and every setting-shaped variable in the launching shell, which never reaches a
    router or a script (each router gets a clean environment sealed by gr/settings_env.py)."""
    _, _, replaced = settings_env.resolve(['@standard.env', '@standard24.env', '@fast24.env'])
    return settings_env.notes(replaced)


def write_manifest(work, m):
    tmp = os.path.join(work, MANIFEST + '.tmp')
    with open(tmp, 'w') as f:
        json.dump(m, f, indent=1, sort_keys=True)
    os.replace(tmp, os.path.join(work, MANIFEST))


def read_manifest(folder):
    path = os.path.join(folder, MANIFEST)
    return json.load(open(path)) if os.path.exists(path) else None


# Part 216 (the user, 2026-11-24: every option and input checked before any work, every problem reported): the options
# this script takes (None: a switch); check_run() checks them, their values, the design's files, the tools and the
# router's own settings check under the flow's settings files, and stops with every problem before anything runs.
OPTIONS = {'--out': 'value', '--classes': 'value', '--refine': 'value', '--reuse': 'value', '--router': 'value',
           '--lean': None, '--resume': None, '--k3': 'value', '--elmore': 'value', '--endpoints': 'value',
           '--power-mult': 'value', '--no-activity': None, '--rows-activity': None,
           '--patience': 'value', '--two-sessions': None, '--tree': None, '--rows': None, '--session': 'value',
           '--no-session': None, '--grad': None, '--no-grad': None, '--grad-gamma': 'value',
           '--grad-ref-min': 'value', '--grad-only': None, '--accept-unrecorded': None, '--allow-changed': 'value',
           '--slack-bands': 'value'}


def check_option_values(opts, p):
    """Part 216: the values of the options that take one, and an exported SLACK_BANDS."""
    def val(opt, conv, ok, what):
        if opt not in opts:
            return None
        try:
            v = conv(opts[opt])
            if ok(v):
                return v
        except ValueError:
            pass
        p.add(f"{opt} takes {what} (got '{opts[opt]}')")
        return None
    val('--classes', str, lambda v: v in ('both', 'routed', 'input'), 'both, routed or input')
    val('--refine', int, lambda v: v >= 0, 'a round count >= 0')
    val('--patience', int, lambda v: v >= 0, 'a round count >= 0')
    val('--k3', lambda v: [int(x) for x in v.split(',')], lambda v: v and min(v) > 0, 'positive integers, e.g. 20,180,540')
    val('--elmore', lambda v: [float(x) for x in v.split(',')], lambda v: v == [0.0] or (v and min(v) > 0),
        'positive strengths, e.g. 35,70,140, or 0 (off)')
    val('--endpoints', lambda v: v if v == 'measured' else int(v), lambda v: v == 'measured' or v > 0,
        'a positive count or measured')
    val('--slack-bands', int, lambda v: v >= 1, 'a band count >= 1')
    if 'SLACK_BANDS' in os.environ:  # Part 258: the scripts get a clean environment; this would be dropped unseen
        p.add(f"SLACK_BANDS={os.environ['SLACK_BANDS']} is set in the environment, which no longer reaches the slack "
              f"scripts (Part 258): give --slack-bands {os.environ['SLACK_BANDS']} instead, and unset it")


def check_design_paths(opts, args, p):
    """Part 216: the design folder and its files, the work folder, and --resume's scores; returns (design dir, work dir)."""
    d = work = None
    if len(args) == 2:
        d, work = os.path.abspath(args[0]), os.path.abspath(args[1])
        name = os.path.basename(d.rstrip('/'))
        if p.need_dir(d, 'DESIGN_DIR'):
            for ext in ('.cap', '.net', '.def', '.sdc'):
                p.need_file(os.path.join(d, name + ext), f'the design\'s {ext} file')
        p.need_workdir(work, 'WORK_DIR')
        if ' ' in work:
            p.add(f'WORK_DIR {work} contains a space (OpenROAD sources its scripts unquoted)')
        if '--resume' in opts:
            p.need_file(os.path.join(work, 'scores.jsonl'), '--resume: the earlier run\'s scores')
    return d, work


def check_input_files(opts, p):
    """Part 216: the files --out, --power-mult and --reuse name, and the options --reuse makes pointless."""
    if '--out' in opts:
        p.need_output(opts['--out'], '--out')
    if '--power-mult' in opts:
        p.need_file(opts['--power-mult'], '--power-mult: the per-net power multipliers (gr/power_mult.py)')
    if '--reuse' in opts and p.need_dir(opts['--reuse'], '--reuse'):
        if not any(os.path.exists(os.path.join(opts['--reuse'], f)) for f in ('loop.tsv', 'refine.tsv')):
            p.add(f"--reuse {opts['--reuse']} holds no loop.tsv or refine.tsv")
        # Part 257: --reuse skips stages 0-2 (it takes their results from the earlier loop), so these would be ignored
        for o in ('--k3', '--classes'):
            if o in opts:
                p.add(f'{o} has no effect with --reuse (the timing-strength ladder is the earlier loop\'s); '
                      f'drop it, or run without --reuse')
        # Part 256: --reuse takes the earlier loop's activity multipliers; a loop from before Part 247 has none, and
        # its power candidates would run with the uniform term
        if ('--no-activity' not in opts and '--power-mult' not in opts
                and not os.path.exists(os.path.join(opts['--reuse'], 'activity.mult'))):
            p.add(f"--reuse {opts['--reuse']} has no activity.mult (a loop from before Part 247): its power candidates "
                  f"would run with the uniform term. Seed a new folder with gr/activity_reseed.py and --resume it, or "
                  f"give --no-activity to reuse it uniform on purpose")
    if '--rows-activity' in opts and '--no-activity' in opts and '--power-mult' not in opts:
        p.add('--rows-activity and --no-activity contradict each other (there are no multipliers to put in the rows)')
    if '--allow-changed' in opts:
        bad = [f for f in opts['--allow-changed'].split(',') if f not in MUST]
        if bad:
            p.add(f"--allow-changed takes fields of run.json: {','.join(MUST)} (got {','.join(bad)})")
    for o in ('--allow-changed', '--accept-unrecorded'):
        if o in opts and '--resume' not in opts and '--reuse' not in opts:
            p.add(f'{o} applies only to --resume or --reuse')


def check_contradictions(opts, p):
    """Part 216: options that contradict each other, and gradient options with bad numbers."""
    if '--tree' in opts and '--rows' in opts:
        p.add('--tree and --rows contradict each other (the tree is the standard; --rows turns it off)')
    if '--grad' in opts and '--no-grad' in opts:
        p.add('--grad and --no-grad contradict each other (the gradient ladder is the standard; --no-grad turns it off)')
    for o in ('--grad-gamma', '--grad-ref-min', '--grad-only'):
        if o in opts and '--no-grad' in opts:
            p.add(f'{o} and --no-grad contradict each other')
    if '--grad-ref-min' in opts:
        try:
            x = float(opts['--grad-ref-min'])
            if not (x >= 0 and x != float('inf')):
                raise ValueError
        except ValueError:
            p.add(f"--grad-ref-min must be a number >= 0 (got '{opts['--grad-ref-min']}')")
    if '--grad-gamma' in opts:
        try:
            if not float(opts['--grad-gamma']) >= 0:
                raise ValueError
        except ValueError:
            p.add(f"--grad-gamma must be a number >= 0 (got '{opts['--grad-gamma']}')")
    if '--session' in opts and '--no-session' in opts:
        p.add('--session and --no-session contradict each other')
    if '--power-mult' in opts and '--no-activity' in opts:
        p.add('--power-mult and --no-activity contradict each other (--no-activity turns the activity weighting off)')


def check_tools(opts, p, d):
    """Part 216: the programs and scripts the loop runs, present on this machine."""
    if '--no-session' not in opts:
        p.need_exe(opts.get('--session', OPENROAD_INC), 'the patched OpenROAD for the long-lived session (Part 227; '
                   'openroad/README.md; --no-session runs without it)')
        p.need_file(SERVER_TCL, 'the session script')
        p.need_file(os.path.join(GR, 'route_diff.py'), 'the route diff')
    p.need_exe(OPENROAD, 'OpenROAD')
    p.need_exe(EVALUATOR, "the contest's evaluator")
    p.need_dir(EVAL_DIR, 'the evaluation folder (NanGate45 libraries, setRC.tcl)')
    for f, what in ((MULTI_TCL, 'the scoring script'), (SLACK_TCL, 'the slack script'),
                    (os.path.join(GR, 'elmore_rows.py'), 'the Elmore rows script')):
        p.need_file(f, what)
    if grad_wanted(d, opts):  # Part 253 (Part 254: not on a GRAD_SKIP design)
        p.need_file(os.path.join(GR, 'grad_arcs.py'), 'the arc gradient script')
        p.need_dir(GRAD_LIB_DIR, "the Liberty folder the arc gradient reads (grad_arcs.py's default --lib-dir)")


def check_router_settings(p, router):
    """Part 216: the router accepts the settings every candidate gets (its own --settings report)."""
    envs = [os.path.join(GR, f) for f in ('standard.env', 'standard24.env', 'fast24.env', 'standard25.env')]
    if all(p.need_file(f, 'the settings file') for f in envs) and p.need_exe(router, 'the router'):
        try:  # the settings every candidate gets (route()); the router lists what it would refuse
            base, _, _ = settings_env.resolve(['@' + f for f in envs[:3]])
            env_file(envs[3])
        except settings_env.Clash as e:
            p.add(f'the settings files: {e}')
            base = {}
        base['PD37ROUTE_THREADS'] = '8'
        r = subprocess.run([router, '--settings'], env=settings_env.clean_env(base), capture_output=True, text=True)
        for line in r.stdout.splitlines():
            if line.startswith('problem: '):
                p.add('the router refuses its settings: ' + line[len('problem: '):])
        if r.returncode != 0:
            p.add(f'{router} --settings exited {r.returncode}: ' + (r.stderr.strip().splitlines() or [''])[-1])


def check_time_command(p):
    """Part 216: the time command the routers run under."""
    if p.need_exe(TIME_CMD[0], 'the time command (the routers run under it)'):
        r = subprocess.run(TIME_CMD + ['true'], capture_output=True, text=True)
        if r.returncode != 0:
            p.add(f"{' '.join(TIME_CMD)} does not run here (exit {r.returncode}: "
                  + (r.stderr.strip().splitlines() or [''])[-1] + ')')


def check_run(argv):
    """Part 216: the command line and everything it names, before any work. Returns (design dir, work dir, options) or
    exits with every problem listed."""
    opts, args, p = flowcheck.parse_options(argv, OPTIONS, 2, 'timing_loop.py')
    check_option_values(opts, p)
    d, work = check_design_paths(opts, args, p)
    check_input_files(opts, p)
    router = os.path.abspath(opts['--router']) if '--router' in opts else ROUTER
    check_contradictions(opts, p)
    check_tools(opts, p, d)
    check_router_settings(p, router)
    check_time_command(p)
    p.stop_if_any('usage:\n' + next(b for b in __doc__.split('\n\n') if 'python3 gr/timing_loop.py DESIGN_DIR' in b))
    return d, work, opts


def read_flags(opts, work):
    """The run's flags from the command line: lean, slack bands, power multipliers, activity, resume, the scores file."""
    global LEAN, SLACK_HELPERS, POWER_MULT, ROWS_ACTIVITY, ACTIVITY, RESUME, CKPT
    LEAN = '--lean' in opts
    SLACK_HELPERS = {'SLACK_BANDS': opts['--slack-bands']} if '--slack-bands' in opts else {}
    POWER_MULT = os.path.abspath(opts['--power-mult']) if '--power-mult' in opts else None
    ROWS_ACTIVITY = '--rows-activity' in opts
    ACTIVITY = '--no-activity' not in opts and POWER_MULT is None  # --power-mult FILE replaces the made multipliers
    RESUME = '--resume' in opts
    CKPT = os.path.join(work, 'scores.jsonl')


def prepare_scores(name, work, opts):
    """Part 257: --resume loads the earlier scores; a fresh run sets its own record aside and makes the reused files again."""
    if RESUME:
        load(CKPT)
        print(f"{name}: resume: {len(DONE)} candidates in scores.jsonl", flush=True)
        if ACTIVITY and '--reuse' not in opts and read_manifest(work) is None:  # Part 257: else run.json decides
            bad = activity_resume_check(work)
            if bad:
                raise SystemExit('timing_loop.py: ' + bad)
    elif os.path.exists(CKPT):  # a fresh run starts its own record
        os.replace(CKPT, CKPT + '.prev')
    if not RESUME and '--reuse' not in opts:  # Part 257: a fresh run makes these again (they were reused by name)
        for f in ('activity.mult', 'grad.arcs', MANIFEST):
            if os.path.exists(os.path.join(work, f)):
                os.replace(os.path.join(work, f), os.path.join(work, f + '.prev'))
                print(f"{name}: fresh run: set aside an earlier {f} as {f}.prev (it is made again)", flush=True)


def set_router(opts):
    """--router: the router binary every candidate runs."""
    global ROUTER
    if '--router' in opts:
        ROUTER = os.path.abspath(opts['--router'])


def read_loop_options(opts, d, name):
    """Part 188 / 215 / 253 / 254: refinement, patience, the strength ladder, the Elmore stage, the gradient ladder and the
    session; prints the stage summary. Returns (refinement rounds, Elmore strengths)."""
    global PATIENCE, ONE_SESSION, K3_LADDER, ELMORE_GIVEN, TREE, SESSION_BIN, GRAD, GRAD_REF_MIN, GRAD_ONLY, N_ENDPOINTS
    # Part 188 (the user, 2026-11-06): sticky re-classification by default; --refine 0 turns it off. Part 215 (the
    # user, 2026-11-20): up to 12 rounds (was 2) -- it stops by itself once a round gains nothing or the classes stop
    # changing; blind mempool_tile_wrap gained in every round to 8 (0.9238 at 2 -> 0.4879, contest score); 2026-11-24: 24
    rounds = int(opts['--refine']) if '--refine' in opts else REFINE_ROUNDS
    ONE_SESSION = '--two-sessions' not in opts
    if '--patience' in opts:  # Part 215: rounds without a new best before refinement stops (default PATIENCE)
        PATIENCE = int(opts['--patience'])
    if '--k3' in opts:  # Part 215: the timing strengths to try, e.g. --k3 2,5,10,20 (default 20,180,540)
        K3_LADDER = [int(v) for v in opts['--k3'].split(',')]
    # Part 215: the Elmore stage -- after refinement, the best rerouted with Elmore-delay rows at each K (the user,
    # 2026-11-21: on by default at ELMORE_LADDER; --elmore 0 turns it off; blind mempool_tile_wrap 0.4879 -> 0.1768 at
    # K 70, blind ariane 1.4605 -> 1.4368 at K 35, blind mempool_group 1.2959 -> 1.0946 at K 140)
    GRAD = float(opts.get('--grad-gamma', 0.05)) if grad_wanted(d, opts) else None  # Part 253 (--grad: the default)
    if GRAD is None and '--no-grad' not in opts:
        print(f"{name}: no gradient ladder on {name} (Part 254: it lost on mempool_group; --grad runs it)", flush=True)
    GRAD_REF_MIN = float(opts.get('--grad-ref-min', GRAD_REF_MIN))  # Part 254
    GRAD_ONLY = '--grad-only' in opts
    SESSION_BIN = None if '--no-session' in opts else os.path.abspath(opts.get('--session', OPENROAD_INC))
    ELMORE_GIVEN = '--elmore' in opts
    TREE = '--rows' not in opts
    ks = [float(v) for v in opts['--elmore'].split(',')] if ELMORE_GIVEN else \
        list(ELMORE_LADDER_TREE if TREE else ELMORE_LADDER)
    if ks == [0.0]:
        ks = []
    # Part 215 (the user, 2026-11-21: standard): the contest's endpoint count for a blind design
    N_ENDPOINTS = contest_endpoints(d)
    if '--endpoints' in opts:
        v = opts['--endpoints']
        N_ENDPOINTS = None if v == 'measured' else int(v)
    print(f"{name}: endpoints for ranking: " + (f"{N_ENDPOINTS} (contest)" if N_ENDPOINTS else "OpenROAD's count")
          + f"; Elmore stage: {'K ' + ','.join(f'{k:g}' for k in ks) if ks else 'off'}"
          + (f" (+ {','.join(f'{k:g}' for k in ELMORE_HIGH)} at timing strength {ELMORE_HIGH_K3})"
             if ks and not ELMORE_GIVEN else '') + (', tree' if ks and TREE else ', rows only' if ks else '')
          + (f", {'only' if GRAD_ONLY else 'and again'} with the arc gradient's weights (gamma {GRAD:g}"
             + (f', scale at least {GRAD_REF_MIN:g}' if GRAD_REF_MIN > 0 else '') + ')' if ks and GRAD is not None else '')
          + f"; session: {SESSION_BIN or 'off (fresh sessions)'}", flush=True)
    return rounds, ks


def log_run_notes(name, opts, ks, grad_on):
    """Part 257: the options this run ignores and the router settings the environment adds, with the record line."""
    for o, why in ignored_options(opts, ks, grad_on):
        print(f"{name}: ignored: {o} ({why})", flush=True)
    for line in settings_notes():
        print(f"{name}: {line}", flush=True)
    print(f"{name}: {settings_env.record_line(settings_env.provenance(ROUTER, ROUTE_FILES, settings_env.resolve(ROUTE_FILES)[0]))}"
          " (each candidate's .err starts with its own)", flush=True)


def done_tags_of(src, work):
    """The candidates an earlier run has scores or files for, with their power term (0 or 1): from --reuse's loop table,
    or -- for --resume -- the scored or routed candidates and any candidate with a file here (an Elmore .rows is reused
    by name)."""
    if src:
        done_tags = {}
        for line in open(os.path.join(src, 'refine.tsv' if os.path.exists(os.path.join(src, 'refine.tsv'))
                                  else 'loop.tsv')):
            f = line.split('\t')
            if len(f) > 2 and not line.startswith(('#', 'tag\t')):
                done_tags[f[0]] = int(f[2])
    else:  # scored or routed candidates, and any candidate with a file here (an Elmore .rows is reused by name)
        done_tags = {t: int(c.get('kp', 0)) for t, c in DONE.items()}
        for f in os.listdir(work):
            t = f.split('.', 1)[0]
            if re.match(r'k\d+[ri]', t) and t not in done_tags:
                done_tags[t] = 1 if re.match(r'k\d+[ri]p[1-9]', t) else 0
    return done_tags


def resume_compare(name, opts, work, src, m):
    """Part 257: for --resume / --reuse, the check that this run's options are compatible with the earlier run's; stops with every
    problem listed. Returns the earlier manifest (None when there is none)."""
    allow = set(opts['--allow-changed'].split(',')) if '--allow-changed' in opts else set()
    accept = '--accept-unrecorded' in opts
    old, prob = None, flowcheck.Problems('timing_loop.py')
    if RESUME or src:
        what = 'the run being resumed' if RESUME else f'the --reuse loop {src}'
        folder = work if RESUME else src
        old = read_manifest(folder)
        done_tags = done_tags_of(src, work)
        if old is None:
            if accept:
                print(f"{name}: resume check: {folder} has no run.json (a run from before Part 257): NOT VERIFIED "
                      f"(--accept-unrecorded)", flush=True)
            else:
                prob.add(f"{folder} has no run.json (a run from before Part 257), so its options cannot be compared "
                         f"with these; --accept-unrecorded resumes it anyway and logs it as not verified")
        else:
            problems, notes = compare_manifest(old, m, done_tags, allow, accept, what)
            for x in problems:
                prob.add(x)
            for x in notes:
                print(f"{name}: resume check: {x}", flush=True)
    prob.stop_if_any('usage:\n' + next(b for b in __doc__.split('\n\n') if 'python3 gr/timing_loop.py DESIGN_DIR' in b))
    if old is not None or RESUME or src:
        print(f"{name}: resume check: {'compatible' if old is not None else 'not verified'}"
              f"{' with ' + (src or work) + '/run.json' if old is not None else ''}", flush=True)
    return old


def carry_history(name, work, old, m):
    """Part 257: --resume keeps the earlier manifests as history; a gradient file made with other parameters is set aside."""
    if RESUME and old is not None:
        m['history'] = old.get('history', []) + [{k: v for k, v in old.items() if k != 'history'}]
        if old.get('grad') is not None and m['grad'] is not None and old['grad'] != m['grad']:
            # Part 257: no gradient candidate is cached (else compare_manifest refused), but the gradient file is made
            # once per folder and reused by name: set it aside so it is made with this run's parameters
            for f in ['grad.arcs'] + [f for f in os.listdir(work) if re.search(r'e[\d.]+t?d\.(rows|tree)$', f)]:
                if os.path.exists(os.path.join(work, f)):
                    os.replace(os.path.join(work, f), os.path.join(work, f + '.prev'))
                    print(f"{name}: resume check: set aside {f} (made with {old['grad']}, now {m['grad']})", flush=True)


def check_manifest(name, opts, d, work, ks, grad_on):
    """Part 257: this run's manifest, compared with the earlier run's for --resume / --reuse, then written. Returns the
    --reuse folder, if any."""
    global POWER_MULT
    src = os.path.abspath(opts['--reuse']) if '--reuse' in opts else None
    if src and ACTIVITY:  # Part 245: --reuse takes the earlier loop's multipliers (check_run refuses a loop without)
        POWER_MULT = os.path.join(src, 'activity.mult')
    power = power_now()
    mult_here = os.path.join(work, 'activity.mult')
    if RESUME and ACTIVITY and os.path.exists(mult_here):  # made by the run being resumed
        power = {'file': mult_here, 'sha256': sha256_file(mult_here)}
    m = manifest_now(d, opts, ks, power, grad_on)
    old = resume_compare(name, opts, work, src, m)
    if RESUME and old is not None:
        carry_history(name, work, old, m)
    write_manifest(work, m)
    MANIFEST_NOW.update(m)
    return src


def run_reuse(d, name, work, opts, rounds, t0, ks, out):
    """--reuse: refine an earlier loop's result instead of running stages 0-2."""
    if ACTIVITY:  # Part 245: the earlier loop's multipliers (Part 257: check_run refuses a loop without them)
        print(f"{name}: activity multipliers: {POWER_MULT} (the earlier loop's)", flush=True)
    # Part 215: --refine 0 with --reuse skips refinement (it ran one round before), so only the Elmore stage runs
    top = reuse(d, name, work, os.path.abspath(opts['--reuse']), rounds, t0, ks)
    if out:
        unpack(top)
        shutil.copyfile(top['route'], out)


def stage_unbiased(d, name, work, mode):
    """Stage 0: the unbiased route, the power multipliers made from it, and the class sources (routed slack and input slack).
    Returns (the unbiased candidate, the class sources)."""
    global POWER_MULT
    b = route(d, name, work, 'base', 0, 0)
    if ACTIVITY:  # Part 245: before any candidate with the power term
        POWER_MULT = activity_mult(d, name, work, b)
        MANIFEST_NOW['power'] = {'file': POWER_MULT, 'sha256': sha256_file(POWER_MULT)}  # Part 257: what was made
        write_manifest(work, MANIFEST_NOW)
    srcs = {}
    if mode in ('both', 'routed'):  # stage 0: the unbiased route scored, its failing-path nets' slack measured
        srcs['r'] = sta_slack(d, name, b, work, net_index(os.path.join(d, name + '.net')))
    if mode in ('both', 'input'):
        srcs['i'] = None  # the input pin slack
    if 'r' in srcs:
        pack(b)  # --lean: the unbiased route is not read again
    b['delta'], b['src'] = 0.0, ''
    return b, srcs


def stage_classes(d, name, work, b, srcs, w):
    """Stage 1: the timing-strength ladder for each class source. Returns (candidates, endpoint count, best so far)."""
    if LEAN:  # one class source per session; the best so far stays unpacked
        s1, n, best = [], None, b
        for t, sf in srcs.items():
            g = [dict(route(d, name, work, f'k{k}{t}', k, 0, sf), src=t) for k in K3_LADDER]
            m = sta(d, name, ([b] if 'wns' not in b else []) + g)  # b: scored with the first group if not by stage 0
            if n is not None and m != n:
                raise SystemExit(f'timing_loop.py: endpoint count {m} != {n}')
            n = m
            for c in g:
                c['delta'] = delta(c, b, w, n)
            s1 += g
            best = min([b] + s1, key=lambda c: c['delta'])
            prune([b] + s1, best)
    else:
        s1 = [dict(route(d, name, work, f'k{k}{t}', k, 0, sf), src=t) for t, sf in srcs.items() for k in K3_LADDER]
        n = sta(d, name, ([b] if 'wns' not in b else []) + s1)
        for c in s1:
            c['delta'] = delta(c, b, w, n)
        best = min([b] + s1, key=lambda c: c['delta'])
    return s1, n, best


def stage_power(d, name, work, b, s1, best, srcs, w, n):
    """Stage 2: the power-term ladder at the best class source. Returns (all candidates so far, best)."""
    sf = srcs.get(best['src']) if best['src'] else srcs.get('r')
    s2 = [dict(route(d, name, work, f'k{best["k3"]}{best["src"]}p{kp}', best['k3'], kp, sf), src=best['src'])
          for kp in KP_LADDER]
    sta(d, name, s2)
    for c in s2:
        c['delta'] = delta(c, b, w, n)
    allc = [b] + s1 + s2
    best = min(allc, key=lambda c: c['delta'])
    prune(allc, best)
    return allc, best


def main():
    """Runs the loop: stage 0 to 2, refinement, the Elmore stage, the fresh re-score of the leaders; writes loop.tsv."""
    if '--selftest' in sys.argv:
        sys.exit(0 if selftest() else 1)
    d, work, opts = check_run(sys.argv[1:])
    out = opts.get('--out')
    name = os.path.basename(d.rstrip('/'))
    os.makedirs(work, exist_ok=True)
    w = weights(os.path.join(d, name + '.cap'))
    t0 = time.time()
    mode = opts.get('--classes', 'both')
    read_flags(opts, work)
    prepare_scores(name, work, opts)
    set_router(opts)
    rounds, ks = read_loop_options(opts, d, name)
    # Part 257: the options this run ignores, router settings the environment adds, and -- for --resume / --reuse -- the
    # check that this run's options are compatible with the earlier run's, all before any work
    grad_on = bool(ks) and GRAD is not None
    log_run_notes(name, opts, ks, grad_on)
    check_manifest(name, opts, d, work, ks, grad_on)
    if '--reuse' in opts:
        run_reuse(d, name, work, opts, rounds, t0, ks, out)
        return
    b, srcs = stage_unbiased(d, name, work, mode)
    s1, n, best = stage_classes(d, name, work, b, srcs, w)
    allc, best = stage_power(d, name, work, b, s1, best, srcs, w, n)
    if rounds > 0:  # Part 188: sticky re-classification from the best route's own slack
        allc += refine(d, name, work, b, best, [srcs['r']] if srcs.get('r') else [], w, n, rounds)
        best = min(allc, key=lambda c: c['delta'])
    if ks:  # Part 215: the Elmore stage (--elmore K1,K2,...), at the best so far
        allc += elmore(d, name, work, b, best, w, n, ks)
        best = min(allc, key=lambda c: c['delta'])
        prune(allc, best)
    best = settle_fresh(d, name, allc, b, w, n)
    write_tsv(os.path.join(work, 'loop.tsv'), allc, best, w, n, t0)
    if out:
        unpack(best)
        shutil.copyfile(best['route'], out)
    print(f"{name}: best {best['tag']} (k3 {best['k3']}, kp {best['kp']}) delta {best['delta']:+.4f}, "
          f"{len(allc)} candidates, {time.time() - t0:.0f} s")


if __name__ == '__main__':
    main()
