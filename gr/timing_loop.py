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
      [--session OPENROAD | --no-session] [--swaps | --no-swaps] | --selftest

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
The long-lived session (Part 227, item 2; the user, 2026-12-01: standard; `--session OPENROAD` names another binary,
`--no-session` gives the old fresh sessions back): one session of OPENROAD_INC -- the contest
fork patched with `openroad/grt_replace_segments.bsd3.patch` (replace_global_route_segments) -- measures every slack
(and scores every candidate scored alone) through `gr/timing_server.tcl`: the design is loaded once, and each new route
replaces only the nets that differ from the route loaded before (`gr/route_diff.py`). The session runs with
GR_POWER_CACHE=1 and GR_TNS_RESUM=1 (a local OpenSTA patch; without it the numbers are the same, only slower). Visible
ariane: slack files byte-identical to a fresh session's, power exact, TNS / WNS within 3e-7 relative. The loop's answer
is re-scored by a fresh session (OPENROAD) and those numbers are the recorded ones.
Stage 5, layer swaps (Part 310; the user, 2026-12-25: standard; gr/timing_loop_swap.py): the answer's wires trade layers with
their neighbours (gr/layer_swap.cpp), by the .net's slacks and by the route's own; both are scored fresh and one is taken only
if it beats the answer. `--no-swaps` leaves it out; mempool_cluster needs `--swaps` (about 30 GB of memory).
Endpoint count (Part 215; default since 2026-11-21): candidates are ranked with the contest's published N_endpoint
for the blind designs (CONTEST_ENDPOINTS, a DESIGN_DIR inside a folder named `blind`) and with the count OpenROAD
reports (registers + outputs) otherwise; they differ on the mempool designs (tile 13350 vs 19000), and twice that
changed the pick. `--endpoints N` gives the count; `--endpoints measured` uses OpenROAD's everywhere.
Router runs wait for a free slot (at most 3 tracked runs machine-wide, CLAUDE.md) and run under
/usr/bin/time -l. Standard library only.
"""
import atexit
import json
import os
import re
import shutil
import subprocess
import sys
import time

import route_diff  # Part 227: --session's changed nets
import settings_env  # Part 258: settings files, clean and sealed environments
import timing_loop_checks  # Part 286 (batch c8): the parts of this file; each reads this module's settings and replaceable functions as `tl.NAME`
import timing_loop_manifest
import timing_loop_selftest
import timing_loop_stages
import timing_loop_swap
from timing_loop_checks import check_run
from timing_loop_manifest import (  # noqa: F401 -- MUST and compare_manifest are read by activity_reseed.py
    MANIFEST,
    MUST,
    ROUTE_FILES,
    candidate_record,
    check_manifest,
    compare_manifest,
    ignored_options,
    read_manifest,
    router_settings,
    settings_notes,
)
from timing_loop_selftest import selftest
from timing_loop_stages import (  # noqa: F401 -- a few are only replaced by the self-test and the stand-in checks
    elmore,
    elmore_cmd,
    grad_file,
    refine,
    reuse,
    run_reuse,
    stage_classes,
    stage_power,
    stage_unbiased,
    write_tsv,
)

# Names the self-test and the stand-in checks replace at run time; listed so they count as used.
_REPLACEABLE = MUST, router_settings, compare_manifest, elmore_cmd, grad_file, reuse

for _part in (timing_loop_checks, timing_loop_manifest, timing_loop_selftest, timing_loop_stages, timing_loop_swap):
    _part.tl = sys.modules[__name__]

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
GRAD_SKIP = 'mempool_group', 'mempool_cluster'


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
SCORED = 'wns', 'tns', 'power'
SWAPS_OFF = None  # Part 310: why the layer-swap stage does not run (None: it runs)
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
    """The weights in a .cap file: the last four numbers of its second line."""
    with open(cap) as f:
        f.readline()
        return [float(x) for x in f.readline().split()[-4:]]


# the routers run under /usr/bin/time: -l (resource use) on macOS, -v (verbose) on Linux's GNU time -- `-l` stopped
# the first cloud loop (2026-12-07, Ubuntu 22.04: GNU time has no -l); main() checks the flag works before any work
HERE = os.path.dirname(os.path.abspath(__file__))
TIME_CMD = ['/usr/bin/time', '-l' if sys.platform == 'darwin' else '-v']


def wait_slot():
    """Waits until fewer than three timed routers are running."""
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


def evaluate(d, name, sol):
    """The contest evaluator's overflow cost and open nets of a route: {'of', 'opens'}."""
    ev = subprocess.run([EVALUATOR, os.path.join(d, name + '.cap'), os.path.join(d, name + '.net'), sol],
                        capture_output=True, text=True).stdout
    m = re.search(r'^overflow cost ([\d.eE+-]+)', ev, re.MULTILINE)
    opens = re.search(r'open nets : (\d+)', ev)
    return {'of': float(m.group(1)) if m else float('nan'), 'opens': int(opens.group(1)) if opens else -1}


def route_with(d, name, work, tag, k3, kp, slack_file, slack_mode, base):
    """Routes one candidate with these settings and evaluates it, or takes it from a resumed run."""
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
    c = {'tag': tag, 'k3': k3, 'kp': kp, 'route': sol, **evaluate(d, name, sol), **cls_src}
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


def restore(c, make):
    """Puts candidate c's route back: make(path) writes it beside its place, then it is moved there whole."""
    make(c['route'] + '.tmp')
    os.replace(c['route'] + '.tmp', c['route'])


def unxz(xz, path):
    """Writes the uncompressed text of a .xz file to path."""
    with open(path, 'wb') as g:
        subprocess.run(['xz', '-dc', xz], stdout=g, check=True)


def unpack(c):
    """Restore a packed route: from its own .xz, else (--reuse, Part 215) from the earlier loop's copy -- packed, or
    (Part 227: an earlier loop run without --lean) as it is. A route found nowhere stops the loop."""
    if os.path.exists(c['route']):
        return
    xz = next((x for x in (c['route'] + '.xz', c.get('packed')) if x and os.path.exists(x)), None)
    if xz:
        restore(c, lambda path: unxz(xz, path))
    elif c.get('orig') and os.path.exists(c['orig']):
        restore(c, lambda path: shutil.copyfile(c['orig'], path))
    else:
        raise SystemExit(f"timing_loop.py: no route for {c['tag']}: {c['route']}, its .xz"
                         + ''.join(f', {x}' for x in (c.get('packed'), c.get('orig')) if x))


def prune(cands, keep):
    """--lean: compress every scored candidate but `keep` (the best so far)."""
    for c in cands:
        if c is not keep:
            pack(c)


class Session:
    """--session (Part 227, item 2): one OpenROAD process running gr/timing_server.tcl for the whole loop. measure(c)
    brings candidate c's route into it -- the first by LOAD, every later one by REPLACE with the nets that differ from
    the route loaded before (gr/route_diff.py, against the session's own copy, so --lean may pack the candidates) --
    then SCOREs it, and with slack_raw also runs the slack walk. Returns text in the one-shot scripts' format."""

    def __init__(self, d, name, work):
        """Starts the OpenROAD session in the work folder."""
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
        """Waits for the session's line starting with `what`, and returns it."""
        for line in self.p.stdout:
            if line.startswith(what):
                return line.strip()
        raise SystemExit(f'timing_loop.py: the OpenROAD session ended while waiting for {what} '
                         f'(see {self.err.name})')

    def cmd(self, *words):
        """Sends a command and waits until it is done."""
        self.p.stdin.write(' '.join(words) + '\n')
        self.p.stdin.flush()
        r = self.wait('DONE ')
        if not r.startswith(f'DONE {words[0]} ok'):
            raise SystemExit(f'timing_loop.py: OpenROAD session: {" ".join(words)}: {r}')

    def measure(self, c, slack_raw=None):
        """Measures candidate c in the session; slack_raw also writes its slack."""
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
        """Ends the session."""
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


def read_scores(c, txt):
    """Takes candidate c's timing and power from what OpenROAD printed for it."""
    c['tns'] = float(re.search(r'^tns (\S+)', txt, re.MULTILINE).group(1))
    c['wns'] = float(re.search(r'^wns (\S+)', txt, re.MULTILINE).group(1))
    c['power'] = float(re.search(r'^Total\s+\S+\s+\S+\s+\S+\s+(\S+)', txt, re.MULTILINE).group(1))


def still_to_score(name, cands):
    """The candidates without saved scores; with --resume, the ones scored before take their saved numbers."""
    todo = [c for c in cands if not (RESUME and all(k in DONE.get(c['tag'], {}) for k in SCORED))]
    for c in cands:
        if all(c is not t for t in todo):
            c.update({k: DONE[c['tag']][k] for k in SCORED})
            print(f"{name}: resume: {c['tag']} scored before", flush=True)
    return todo


def score_routes(d, name, cands):
    """What one fresh OpenROAD session prints on the candidates' routes."""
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
    return out


def sta(d, name, cands):
    """One OpenROAD session: timing and power of every candidate route, and the endpoint count. With
    --resume, candidates scored before take their saved numbers and only the rest are scored."""
    cands = still_to_score(name, cands)
    if not cands:
        return N_SAVED
    if SESSION_BIN and len(cands) == 1 and N_SAVED is not None:  # --session: a candidate scored alone
        c = cands[0]
        read_scores(c, session(d, os.path.basename(d.rstrip('/')), os.path.dirname(c['route'])).measure(c))
        save(c)
        return N_SAVED
    out = score_routes(d, name, cands)
    for c, b in zip(cands, out.split('\nROUTE ')[1:]):
        read_scores(c, b)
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


def slack_measured_before(name, c, raw, out):
    """--resume: candidate c's slack counts from its files, and its saved scores if it has them all."""
    c['slack_nets'] = sum(1 for _ in open(out)) - 1
    c['slack_unmatched'] = sum(1 for _ in open(raw)) - c['slack_nets']
    got = DONE.get(c['tag'], {})
    if all(k in got for k in SCORED):  # otherwise the next scoring session scores c
        c.update({k: got[k] for k in SCORED})
    print(f"{name}: resume: {c['tag']} slack measured before", flush=True)
    save(c)


def walk_slack(d, name, c, work, raw):
    """What OpenROAD prints while it scores candidate c and writes its failing nets' slack to raw."""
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
    return txt


def write_slack(c, raw, out, idx):
    """Turns raw (net name, nanoseconds) into the router's file out (net index, seconds); returns how many nets the
    design does not have."""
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
    return missing


def sta_slack(d, name, c, work, idx):
    """One OpenROAD session: candidate c's timing and power, and its failing-path nets' slack, written
    as the router's routed-slack file (net index, seconds). Returns that file."""
    raw, out = os.path.join(work, c['tag'] + '.slack_names'), os.path.join(work, c['tag'] + '.slack')
    if RESUME and os.path.exists(out) and os.path.exists(raw):  # measured before (written after the session)
        slack_measured_before(name, c, raw, out)
        return out
    unpack(c)  # --resume: the best of a stopped run may have been packed
    txt = walk_slack(d, name, c, work, raw)
    c['slack_skipped'], c['slack_badpoints'] = slack_counts(txt)
    print(f"{name}: slack of {c['tag']}: {c['slack_skipped']} failing paths skipped, {c['slack_badpoints']} "
          f"unnamed points skipped", flush=True)
    read_scores(c, txt)
    missing = write_slack(c, raw, out, idx)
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
    """The tag of refinement round `it`, from the best candidate's."""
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


                                      # Part 253: d with --grad)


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


def elmore_strengths(opts):
    """The Elmore stage's strengths: --elmore's, else the standard ladder; none for --elmore 0."""
    if ELMORE_GIVEN:
        ks = [float(v) for v in opts['--elmore'].split(',')]
        return [] if ks == [0.0] else ks
    return list(ELMORE_LADDER_TREE if TREE else ELMORE_LADDER)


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
    ks = elmore_strengths(opts)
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


def read_options(d, name, work, opts):
    """Reads every option and checks this run against an earlier one it resumes; returns (refinement rounds, Elmore
    strengths)."""
    global SWAPS_OFF
    read_flags(opts, work)
    prepare_scores(name, work, opts)
    SWAPS_OFF = timing_loop_swap.wanted(d, opts)
    set_router(opts)
    rounds, ks = read_loop_options(opts, d, name)
    # Part 257: the options this run ignores, router settings the environment adds, and -- for --resume / --reuse -- the
    # check that this run's options are compatible with the earlier run's, all before any work
    grad_on = bool(ks) and GRAD is not None
    log_run_notes(name, opts, ks, grad_on)
    check_manifest(name, opts, d, work, ks, grad_on)
    return rounds, ks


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
    rounds, ks = read_options(d, name, work, opts)
    if '--reuse' in opts:
        run_reuse(d, name, work, opts, rounds, t0, ks, out)
        return
    b, srcs = stage_unbiased(d, name, work, opts.get('--classes', 'both'))
    s1, n, best = stage_classes(d, name, work, b, srcs, w)
    allc, best = stage_power(d, name, work, b, s1, best, srcs, w, n)
    if rounds > 0:  # Part 188: sticky re-classification from the best route's own slack
        allc += refine(d, name, work, b, best, [srcs['r']] if srcs.get('r') else [], w, n, rounds)
        best = min(allc, key=lambda c: c['delta'])
    if ks:  # Part 215: the Elmore stage (--elmore K1,K2,...), at the best so far
        allc += elmore(d, name, work, b, best, w, n, ks)
        best = min(allc, key=lambda c: c['delta'])
        prune(allc, best)
    best = timing_loop_swap.finish(d, name, work, allc, b, w, n)  # Part 310: layer swaps, kept only when better
    write_tsv(os.path.join(work, 'loop.tsv'), allc, best, w, n, t0)
    if out:
        unpack(best)
        shutil.copyfile(best['route'], out)
    print(f"{name}: best {best['tag']} (k3 {best['k3']}, kp {best['kp']}) delta {best['delta']:+.4f}, "
          f"{len(allc)} candidates, {time.time() - t0:.0f} s")


if __name__ == '__main__':
    main()
