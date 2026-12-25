"""timing_loop_manifest.py -- the run manifest (WORK/run.json) and the comparison of a resumed run with it, split out of timing_loop.py in Part 286 (batch c8, 2026-12-21).

Not a program of its own: timing_loop.py imports it and sets `tl` to itself, and every name this part takes from the
main module, or that a test replaces at run time, is read as `tl.NAME` so a replacement reaches it.
"""

import json
import os
import re
import subprocess
import sys
import time

import flowcheck
import settings_env

tl = None  # the main module, set by timing_loop.py when it imports this part


# Part 257 (the user, 2026-12-12: "any attempt to resume must verify that the selected options are compatible with the
# ones from the run being resumed"; "any terms that are ignored are flagged in the logs as being ignored"). A run writes
# WORK/run.json -- what its cached files and scores depend on -- and --resume / --reuse compare the current options with
# it before any work. MUST fields must match (or be named in --allow-changed, which is logged); the loop-control options
# may change and each change is logged. A folder from before Part 257 has no run.json: --accept-unrecorded resumes it
# anyway, and the log lists every field it could not verify.
MANIFEST = 'run.json'


MANIFEST_NOW: dict[str, object] = {}  # this run's manifest, kept up to date in WORK/run.json


MUST = ('design', 'router', 'router_settings', 'openroad', 'evaluator', 'scripts', 'endpoints', 'power',
        'rows_activity', 'grad')


CONTROL = ('refine', 'patience', 'lean', 'session', 'two_sessions', 'k3', 'classes', 'elmore', 'tree', 'grad_on',
           'grad_only', 'slack_bands', 'swaps_off')


MANIFEST_SCRIPTS = ('elmore_rows.py', 'grad_arcs.py', 'power_mult.py', 'activity_dump.tcl', 'timing_slack.tcl',
                    'timing_loop.tcl', 'timing_server.tcl', 'route_diff.py')


GRAD_TAG = re.compile(r'e[\d.]+t?d$')  # an Elmore candidate routed with the arc gradient's weights (Part 253)


def sha256_file(path):
    """The SHA-256 of a file, or None if it cannot be read."""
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
    base = tl.route_env(0, 0)
    return {
        'design': design_fingerprint(d), 'router': sha256_file(tl.ROUTER),
        'router_settings': tl.router_settings(tl.ROUTER, settings_env.clean_env(base)),
        'openroad': sha256_file(tl.OPENROAD.removesuffix('.pinned')),  # the binary, not its launcher
        'evaluator': sha256_file(tl.EVALUATOR),
        'scripts': {f: sha256_file(os.path.join(tl.GR, f)) for f in MANIFEST_SCRIPTS},
        'endpoints': tl.N_ENDPOINTS, 'power': power, 'rows_activity': tl.ROWS_ACTIVITY,
        'grad': {'gamma': tl.GRAD, 'ref_min': tl.GRAD_REF_MIN} if grad_on else None,
        'refine': int(opts['--refine']) if '--refine' in opts else tl.REFINE_ROUNDS,
        'patience': tl.PATIENCE, 'lean': tl.LEAN, 'session': tl.SESSION_BIN, 'two_sessions': not tl.ONE_SESSION,
        'k3': tl.K3_LADDER, 'classes': opts.get('--classes', 'both'), 'elmore': ks, 'tree': tl.TREE,
        'grad_on': grad_on, 'grad_only': tl.GRAD_ONLY, 'slack_bands': tl.SLACK_HELPERS.get('SLACK_BANDS'),
        'swaps_off': tl.SWAPS_OFF,
        'ignored': [f'{o}: {why}' for o, why in ignored_options(opts, ks, grad_on)],
        'argv': sys.argv[1:], 'started': time.strftime('%Y-%m-%d %H:%M:%S %Z'),
    }


def power_now():
    """The power term's per-net multipliers as the manifest records them: 'uniform', 'activity' (made in this folder;
    its file's SHA-256 once made), or {'file': ..., 'sha256': ...} for --power-mult."""
    if tl.POWER_MULT:
        return {'file': tl.POWER_MULT, 'sha256': sha256_file(tl.POWER_MULT)}
    return 'activity' if tl.ACTIVITY else 'uniform'


def same_power(a, b):
    """Whether two manifests' power fields give the same multipliers ('activity' and a made file's hash agree)."""
    def norm(x):
        """The hash of a made file, or the value itself."""
        return x['sha256'] if isinstance(x, dict) else x
    return norm(a) == norm(b) or {norm(a), norm(b)} == {'activity'}


def matters(f, a, b, kp_cached, grad_cached):
    """Whether MUST field f's values a (earlier) and b (now) differ in a way that reaches a cached candidate."""
    if f == 'power':
        return a is not None and kp_cached and not same_power(a, b)
    if f == 'rows_activity' and (a is None or not kp_cached):
        return False
    if f == 'grad' and (a is None or b is None or not grad_cached):
        return False
    return a != b


def difference(f, a, b):
    """How field f changed from a to b, in words."""
    if f == 'router_settings':
        diff = sorted(k for k in set(a) | set(b) if a.get(k) != b.get(k))
        return ', '.join(f'{k} {a.get(k, "unset")} -> {b.get(k, "unset")}' for k in diff)
    if f == 'scripts':
        return ', '.join(sorted(k for k in set(a) | set(b) if a.get(k) != b.get(k))) + ' changed'
    return f'{a!r} -> {b!r}'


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
        if f == 'power' and not kp_cached and a not in (None, b) and not same_power(a, b):
            notes.append(f'power: {what} used {a!r}; no power candidate is cached, so {b!r} applies cleanly')
        if not matters(f, a, b, kp_cached, grad_cached):
            continue
        if a == 'unrecorded' and accept_unrecorded:
            notes.append(f'{f}: not recorded by {what}; NOT VERIFIED (--accept-unrecorded)')
        elif a == 'unrecorded':
            problems.append(f'{f}: not recorded by {what}, so it cannot be verified (--accept-unrecorded resumes '
                            f'anyway and logs it as not verified)')
        elif f in allow:
            notes.append(f'{f} differs from {what} ({difference(f, a, b)}); allowed by --allow-changed {f}')
        else:
            problems.append(f'{f} differs from {what}: {difference(f, a, b)} (--allow-changed {f} resumes anyway)')
    for f in CONTROL:
        a, b = old.get(f, 'unrecorded'), new.get(f)
        if a not in (b, 'unrecorded'):
            notes.append(f'{f} changed from {a!r} to {b!r} (allowed: it controls what runs next, not what is cached)')
    return problems, notes


def ignored_options(opts, ks, grad_on):
    """Part 257: the options given that this run will not act on, each with the reason (logged, and kept in run.json)."""
    out = []
    if '--tree' in opts:
        out.append(('--tree', 'the path-aware tree is already the standard (Part 227)'))
    rounds = int(opts['--refine']) if '--refine' in opts else tl.REFINE_ROUNDS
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
    return settings_env.record_line(settings_env.provenance(tl.ROUTER, ROUTE_FILES + extra, settings))


def settings_notes():
    """Part 258: what the log says about where the settings come from -- every value one settings file replaces in an
    earlier one (an `override` line), and every setting-shaped variable in the launching shell, which never reaches a
    router or a script (each router gets a clean environment sealed by gr/settings_env.py)."""
    _, _, replaced = settings_env.resolve(['@standard.env', '@standard24.env', '@fast24.env'])
    return settings_env.notes(replaced)


def write_manifest(work, m):
    """Writes the manifest into the work folder, whole or not at all."""
    tmp = os.path.join(work, MANIFEST + '.tmp')
    with open(tmp, 'w') as f:
        json.dump(m, f, indent=1, sort_keys=True)
    os.replace(tmp, os.path.join(work, MANIFEST))


def read_manifest(folder):
    """The folder's manifest, or None if it has none."""
    path = os.path.join(folder, MANIFEST)
    return json.load(open(path)) if os.path.exists(path) else None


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
        done_tags = {t: int(c.get('kp', 0)) for t, c in tl.DONE.items()}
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
    if tl.RESUME or src:
        what = 'the run being resumed' if tl.RESUME else f'the --reuse loop {src}'
        folder = work if tl.RESUME else src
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
    prob.stop_if_any('usage:\n' + next(b for b in tl.__doc__.split('\n\n') if 'python3 gr/timing_loop.py DESIGN_DIR' in b))
    if old is not None or tl.RESUME or src:
        print(f"{name}: resume check: {'compatible' if old is not None else 'not verified'}"
              f"{' with ' + (src or work) + '/run.json' if old is not None else ''}", flush=True)
    return old


def carry_history(name, work, old, m):
    """Part 257: --resume keeps the earlier manifests as history; a gradient file made with other parameters is set aside."""
    if not tl.RESUME or old is None:
        return
    m['history'] = old.get('history', []) + [{k: v for k, v in old.items() if k != 'history'}]
    if old.get('grad') is None or m['grad'] is None or old['grad'] == m['grad']:
        return
    # Part 257: no gradient candidate is cached (else compare_manifest refused), but the gradient file is made
    # once per folder and reused by name: set it aside so it is made with this run's parameters
    for f in ['grad.arcs'] + [f for f in os.listdir(work) if re.search(r'e[\d.]+t?d\.(rows|tree)$', f)]:
        if os.path.exists(os.path.join(work, f)):
            os.replace(os.path.join(work, f), os.path.join(work, f + '.prev'))
            print(f"{name}: resume check: set aside {f} (made with {old['grad']}, now {m['grad']})", flush=True)


def check_manifest(name, opts, d, work, ks, grad_on):
    """Part 257: this run's manifest, compared with the earlier run's for --resume / --reuse, then written. Returns the
    --reuse folder, if any."""
    src = os.path.abspath(opts['--reuse']) if '--reuse' in opts else None
    if src and tl.ACTIVITY:  # Part 245: --reuse takes the earlier loop's multipliers (check_run refuses a loop without)
        tl.POWER_MULT = os.path.join(src, 'activity.mult')
    power = power_now()
    mult_here = os.path.join(work, 'activity.mult')
    if tl.RESUME and tl.ACTIVITY and os.path.exists(mult_here):  # made by the run being resumed
        power = {'file': mult_here, 'sha256': sha256_file(mult_here)}
    m = manifest_now(d, opts, ks, power, grad_on)
    old = resume_compare(name, opts, work, src, m)
    if tl.RESUME and old is not None:
        carry_history(name, work, old, m)
    write_manifest(work, m)
    MANIFEST_NOW.update(m)
    return src
