"""timing_loop_checks.py -- the command-line checks (every problem reported before any work starts), split out of timing_loop.py in Part 286 (batch c8, 2026-12-21).

Not a program of its own: timing_loop.py imports it and sets `tl` to itself, and every name this part takes from the
main module, or that a test replaces at run time, is read as `tl.NAME` so a replacement reaches it.
"""

import os
import subprocess

import flowcheck
import settings_env
import timing_loop_manifest as manifest
import timing_loop_swap

tl = None  # the main module, set by timing_loop.py when it imports this part


# Part 216 (the user, 2026-11-24: every option and input checked before any work, every problem reported): the options
# this script takes (None: a switch); check_run() checks them, their values, the design's files, the tools and the
# router's own settings check under the flow's settings files, and stops with every problem before anything runs.
OPTIONS = {'--out': 'value', '--classes': 'value', '--refine': 'value', '--reuse': 'value', '--router': 'value',
           '--lean': None, '--resume': None, '--k3': 'value', '--elmore': 'value', '--endpoints': 'value',
           '--power-mult': 'value', '--no-activity': None, '--rows-activity': None,
           '--patience': 'value', '--two-sessions': None, '--tree': None, '--rows': None, '--session': 'value',
           '--no-session': None, '--grad': None, '--no-grad': None, '--grad-gamma': 'value',
           '--grad-ref-min': 'value', '--grad-only': None, '--accept-unrecorded': None, '--allow-changed': 'value',
           '--slack-bands': 'value', '--swaps': None, '--no-swaps': None}


def check_option_values(opts, p):
    """Part 216: the values of the options that take one, and an exported SLACK_BANDS."""
    def val(opt, conv, ok, what):
        """The option's value converted, None if not given; adds a problem if it is not ok."""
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
        bad = [f for f in opts['--allow-changed'].split(',') if f not in manifest.MUST]
        if bad:
            p.add(f"--allow-changed takes fields of run.json: {','.join(manifest.MUST)} (got {','.join(bad)})")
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
        p.need_exe(opts.get('--session', tl.OPENROAD_INC), 'the patched OpenROAD for the long-lived session (Part 227; '
                   'openroad/README.md; --no-session runs without it)')
        p.need_file(tl.SERVER_TCL, 'the session script')
        p.need_file(os.path.join(tl.GR, 'route_diff.py'), 'the route diff')
    p.need_exe(tl.OPENROAD, 'OpenROAD')
    p.need_exe(tl.EVALUATOR, "the contest's evaluator")
    p.need_dir(tl.EVAL_DIR, 'the evaluation folder (NanGate45 libraries, setRC.tcl)')
    for f, what in ((tl.MULTI_TCL, 'the scoring script'), (tl.SLACK_TCL, 'the slack script'),
                    (os.path.join(tl.GR, 'elmore_rows.py'), 'the Elmore rows script')):
        p.need_file(f, what)
    if tl.grad_wanted(d, opts):  # Part 253 (Part 254: not on a GRAD_SKIP design)
        p.need_file(os.path.join(tl.GR, 'grad_arcs.py'), 'the arc gradient script')
        p.need_dir(tl.GRAD_LIB_DIR, "the Liberty folder the arc gradient reads (grad_arcs.py's default --lib-dir)")


def check_router_settings(p, router):
    """Part 216: the router accepts the settings every candidate gets (its own --settings report)."""
    envs = [os.path.join(tl.GR, f) for f in ('standard.env', 'standard24.env', 'fast24.env', 'standard25.env')]
    if all(p.need_file(f, 'the settings file') for f in envs) and p.need_exe(router, 'the router'):
        try:  # the settings every candidate gets (route()); the router lists what it would refuse
            base, _, _ = settings_env.resolve(['@' + f for f in envs[:3]])
            tl.env_file(envs[3])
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
    if p.need_exe(tl.TIME_CMD[0], 'the time command (the routers run under it)'):
        r = subprocess.run(tl.TIME_CMD + ['true'], capture_output=True, text=True)
        if r.returncode != 0:
            p.add(f"{' '.join(tl.TIME_CMD)} does not run here (exit {r.returncode}: "
                  + (r.stderr.strip().splitlines() or [''])[-1] + ')')


def check_run(argv):
    """Part 216: the command line and everything it names, before any work. Returns (design dir, work dir, options) or
    exits with every problem listed."""
    opts, args, p = flowcheck.parse_options(argv, OPTIONS, 2, 'timing_loop.py')
    check_option_values(opts, p)
    d, work = check_design_paths(opts, args, p)
    check_input_files(opts, p)
    router = os.path.abspath(opts['--router']) if '--router' in opts else tl.ROUTER
    check_contradictions(opts, p)
    check_tools(opts, p, d)
    timing_loop_swap.check(opts, p, d)
    check_router_settings(p, router)
    check_time_command(p)
    p.stop_if_any('usage:\n' + next(b for b in tl.__doc__.split('\n\n') if 'python3 gr/timing_loop.py DESIGN_DIR' in b))
    return d, work, opts
