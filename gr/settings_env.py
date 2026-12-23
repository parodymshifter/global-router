#!/usr/bin/env python3
"""settings_env.py -- one way to load settings files and build a router's environment (HISTORY_COST_SWEEP.md Part 258).
Standard library only.

The user, 2026-12-12: "Do all 3" (of three ways to make leaked settings impossible):
  1. A router, and every helper the flows start, gets an environment built from nothing: a short list of system
     variables (PATH, HOME, the locale, the loader's library paths ...), the settings files, and explicit overrides.
     Nothing else in the launching shell reaches it -- an exported PD39ROUTE_... left in a terminal used to reach
     every route. Such a variable is now named in the log as ignored.
  2. The environment is sealed: GR_SETTINGS_SEAL lists the names of the settings the launcher meant to give, and
     pd39route stops before any work if the settings it sees differ (gr/pd39_settings.h). A run without a seal still
     works and logs "settings: unsealed".
  3. No silent last-one-wins: a settings file may give a value for a setting an earlier file already set (to a
     different value) only on a line marked `override NAME=value`; otherwise loading stops, naming both lines.
     Explicit overrides (a job line's VAR=value, --set, a flow's own per-run settings) may always replace a file's
     value; every replacement is reported.

Settings files: one `NAME=value` or `override NAME=value` per line; blank lines and hash-sign comments skipped. A name
twice in one file stops loading. Never source a settings file in a shell (fast08.env's PD39ROUTE_PORTFOLIO holds ';').

The record line (the user, 2026-12-13: "make it a rule that each record documented must include the specific
generation of router used and the configuration used to run it"): every launch writes one line --
  record: router NAME (PATH) sha256 H16 built DATE; source COMMIT [uncommitted: FILES] sha256 S16 [binary older than
  its source]; config ITEM... -> N settings sha256 C16
naming the binary (its own hash: the exact build), the source it most likely came from (the repository's commit, any
uncommitted change to the router's source, and a digest of that source as launched), and the configuration (the items
as given, and a digest of the resolved settings). A documented record quotes this line.

Command line (for the shell launchers, bash 3.2):
  python3 gr/settings_env.py env [--log FILE] [--router PATH] ITEM...   the clean, sealed environment, one NAME=value
                                                                         per line (with --router: the record line too)
  python3 gr/settings_env.py settings ITEM...            the resolved settings only, one NAME=value per line
  python3 gr/settings_env.py run ITEM... -- COMMAND...    run COMMAND in the clean, sealed environment (by hand); the
                                                          record line names the first *route* program in COMMAND
  python3 gr/settings_env.py record --router PATH ITEM...   the record line alone
  python3 gr/settings_env.py --selftest
ITEM: @file (a settings file; relative paths tried as given, then next to this script) or VAR=value (explicit).
Replacements and ignored shell variables are written to FILE (--log) or stderr. Exit 2 on any clash or bad line.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SEAL = 'GR_SETTINGS_SEAL'
# What a clean environment keeps from the launching shell: the system's own variables (search path, home, user,
# locale, terminal, time zone, temporary folder) and the dynamic loader's library paths, which an OpenROAD or
# compiler install may need. Never a setting.
SYSTEM = 'PATH', 'HOME', 'USER', 'LOGNAME', 'SHELL', 'TMPDIR', 'TERM', 'TZ', 'LANG'
SYSTEM_PREFIXES = 'LC_', 'DYLD_', 'LD_'
# A shell variable with one of these shapes is a router setting (or meant as one) and never passes; it is reported.
SETTING_SHAPE = re.compile(r'^([A-Z][A-Z0-9]*ROUTE_|GR_)[A-Z0-9_]*$')
NAME = re.compile(r'^[A-Za-z_][A-Za-z0-9_]*$')
# The launchers' own variables (run_batch.sh's GR_NICE, remote_log.sh's GR_OUT ...): read by the wrapper itself, never
# given to a router, so not reported as ignored settings.
WRAPPER = 'GR_NICE', 'GR_OUT', 'GR_DESC', 'GR_CGROUP', 'GR_SAMPLE', 'GR_TIME'


# The router's source (pd39route, R3 of Part 216: one translation unit), digested for the record line.
# the router's source: pd39route.cpp and every part split out of it (Part 286: pd39_run*.h, pd39_core*.h, pd39_selftest*.h, pd39_settings*.h);
# a part added later is covered by the pattern, so a record's source digest never leaves one out
ROUTER_SOURCES = ('pd39route.cpp',) + tuple(sorted(f for f in os.listdir(os.path.dirname(os.path.abspath(__file__)))
                                                   if f.startswith('pd39_') and f.endswith('.h')))


class Clash(Exception):
    """A settings problem that stops loading: a bad line, a name twice in a file, an unmarked redefinition."""


def find_file(item):
    """The path of an @file item, looked up here and beside this script."""
    path = item.removeprefix('@')
    if not os.path.isfile(path) and os.path.isfile(os.path.join(HERE, path)):
        path = os.path.join(HERE, path)
    if not os.path.isfile(path):
        raise Clash(f'settings file {path} not found')
    return path


def parse_file(path):
    """[(name, value, is_override, 'file:line')] of one settings file."""
    out, seen = [], {}
    base = os.path.basename(path)
    with open(path) as f:
        for i, raw in enumerate(f, 1):
            line = raw.rstrip('\n').rstrip('\r')
            if not line.strip() or line.lstrip().startswith('#'):
                continue
            ovr = line.startswith('override ')
            body = line[len('override '):] if ovr else line
            if '=' not in body or not NAME.match(body.split('=', 1)[0]):
                raise Clash(f'{base}:{i}: not a NAME=value or override NAME=value line: {line!r}')
            k, v = body.split('=', 1)
            if k in seen:
                raise Clash(f'{base}:{i}: {k} is set twice in this file (line {seen[k]} too)')
            seen[k] = i
            out.append((k, v, ovr, f'{base}:{i}'))
    return out


def resolve(items, explicit=()):
    """Resolve settings in order. items: '@file' names (or (source, [(k, v)]) pairs, each explicit). explicit: more
    (source, [(k, v)]) pairs applied after every item. Returns (final {k: v}, sources {k: where},
    replaced [(k, old value, old source, new value, new source)]). Raises Clash on an unmarked redefinition in a file."""
    final, src, replaced = {}, {}, []
    layers = []
    for it in items:
        if isinstance(it, str) and it.startswith('@'):
            path = find_file(it)
            layers += [(k, v, ovr, where, False) for k, v, ovr, where in parse_file(path)]
        elif isinstance(it, str):
            if '=' not in it or not NAME.match(it.split('=', 1)[0]):
                raise Clash(f'not a VAR=value or @file item: {it!r}')
            k, v = it.split('=', 1)
            layers.append((k, v, True, 'the command line', True))
        else:
            source, pairs = it
            layers += [(k, v, True, source, True) for k, v in pairs]
    for source, pairs in explicit:
        layers += [(k, v, True, source, True) for k, v in pairs]
    for k, v, ovr, where, _is_explicit in layers:
        if k in final and final[k] != v:
            if not ovr:
                raise Clash(f'{where}: {k}={v} would replace {k}={final[k]} from {src[k]}; mark the line '
                            f'"override {k}={v}" if that is meant')
            replaced.append([k, final[k], src[k], v, where])
        final[k], src[k] = v, where
    for r in replaced:  # report against the value that finally applies
        r[3], r[4] = final[r[0]], src[r[0]]
    return final, src, [tuple(r) for r in replaced]


def shell_settings(environ=None):
    """{name: value} of the launching shell's variables shaped like settings (they never reach a clean environment)."""
    environ = os.environ if environ is None else environ
    return {k: v for k, v in environ.items() if SETTING_SHAPE.match(k) and k not in WRAPPER}


def seal_of(settings):
    """The seal of a router's settings: the names shaped like settings (*ROUTE_..., GR_...), sorted, comma separated.
    A job line's other variables (a wrapper's KEEP_ROUTE) pass as plain variables: the router reads no such name."""
    return ','.join(sorted(k for k in settings if k != SEAL and SETTING_SHAPE.match(k)))


def clean_env(settings=None, helpers=None, environ=None, seal=True):
    """An environment built from nothing: SYSTEM variables (and the loader's paths) from environ, then the router's
    settings (sealed when seal), then helper variables (a Tcl script's DESIGN, ROUTE, ...; not sealed -- the router
    does not read them)."""
    environ = os.environ if environ is None else environ
    env = {k: v for k, v in environ.items() if k in SYSTEM or k.startswith(SYSTEM_PREFIXES)}
    settings = dict(settings or {})
    for k in settings:
        if k in env:
            raise Clash(f'{k} is a system variable, not a setting')
    env.update(settings)
    if seal:
        env[SEAL] = seal_of(settings)
    for k, v in (helpers or {}).items():
        if k in settings or k == SEAL:
            raise Clash(f'helper variable {k} collides with a setting')
        env[k] = v
    return env


def notes(replaced, environ=None, dropped_label='the shell environment'):
    """Log lines: every replaced value, and every setting-shaped shell variable left out."""
    out = [f'settings: {k}={new} from {nsrc} replaces {k}={old} from {osrc}' for k, old, osrc, new, nsrc in replaced]
    out += [f'ignored: {k}={v} in {dropped_label} (settings come only from settings files and explicit options)'
            for k, v in sorted(shell_settings(environ).items())]
    return out


def _sha(path=None, data=None):
    """The SHA-256 of a file, or of the data given."""
    import hashlib
    h = hashlib.sha256()
    if data is not None:
        h.update(data)
    else:
        with open(path, 'rb') as f:
            for b in iter(lambda: f.read(1 << 20), b''):
                h.update(b)
    return h.hexdigest()


def provenance(router, items, final):
    """The record line's fields: which build ran (binary hash), from which source, with which configuration."""
    import datetime
    import subprocess
    router = os.path.abspath(router)
    p = {'router': os.path.basename(router), 'router_path': router, 'items': list(items),
         'settings_count': len(final),
         'settings_sha256': _sha(data=''.join(f'{k}={v}\n' for k, v in sorted(final.items())).encode())}
    if os.path.isfile(router):
        p['router_sha256'] = _sha(router)
        p['built'] = datetime.datetime.fromtimestamp(os.path.getmtime(router)).strftime('%Y-%m-%d %H:%M:%S')
    src = [os.path.join(HERE, f) for f in ROUTER_SOURCES if os.path.exists(os.path.join(HERE, f))]
    p['source_sha256'] = _sha(data=b''.join(open(f, 'rb').read() for f in src))
    if os.path.isfile(router) and src and max(os.path.getmtime(f) for f in src) > os.path.getmtime(router):
        p['binary_older_than_source'] = True

    def git(*a):
        """A git command's output, or an empty string if it fails."""
        r = subprocess.run(['git', '-C', HERE] + list(a), capture_output=True, text=True)
        return r.stdout.rstrip() if r.returncode == 0 else ''  # rstrip: porcelain lines start with a status column
    p['commit'] = git('rev-parse', '--short=12', 'HEAD') or 'unknown'
    dirty = git('status', '--porcelain', '--', *ROUTER_SOURCES, '*.env')
    p['uncommitted'] = sorted(line[3:] for line in dirty.splitlines() if line.strip())
    return p


def record_line(p):
    """The `record:` line of a run: router, source and configuration."""
    built = f" built {p['built']}" if 'built' in p else ' (binary not found)'
    rs = p.get('router_sha256', '')[:16]
    unc = f" uncommitted: {', '.join(p['uncommitted'])};" if p['uncommitted'] else ''
    old = ' binary older than its source;' if p.get('binary_older_than_source') else ''
    return (f"record: router {p['router']} ({p['router_path']}) sha256 {rs}{built}; source {p['commit']}{';' if not unc else ''}"
            f"{unc} sha256 {p['source_sha256'][:16]};{old} config {' '.join(p['items']) or '(none)'} -> "
            f"{p['settings_count']} settings sha256 {p['settings_sha256'][:16]}")


class Usage(Exception):
    """A command line that cannot be carried out; its text says why."""


def run_command(items, cmd):
    """Runs a command in an environment made of the settings only (this process becomes the command)."""
    import shutil
    final, _, replaced = resolve(items)
    env = clean_env(final)
    for line in notes(replaced):
        print(line, file=sys.stderr)
    router = next((c for c in cmd if 'route' in os.path.basename(c) and os.path.isfile(c)), None)
    if router:
        print(record_line(provenance(router, items, final)), file=sys.stderr)
    exe = cmd[0] if os.sep in cmd[0] else shutil.which(cmd[0], path=env.get('PATH'))
    if not exe:
        print(f'settings_env.py: {cmd[0]} not found', file=sys.stderr)
        return 127
    os.execve(exe, cmd, env)


def take_option(rest, name, needs):
    """The value of an option if it comes first in rest, else None; and the words after it."""
    if rest[:1] != [name]:
        return None, rest
    if len(rest) < 2:
        raise Usage(f'{name} needs {needs}')
    return rest[1], rest[2:]


def print_settings(mode, rest):
    """The modes env, settings and record: prints the resolved settings, or the record line alone."""
    log, rest = take_option(rest, '--log', 'a file')
    router, rest = take_option(rest, '--router', 'a path')
    if mode == 'record' and not router:
        raise Usage('record needs --router PATH')
    final, _, replaced = resolve(rest)
    lines = notes(replaced)
    if router:
        lines.append(record_line(provenance(router, rest, final)))
    if mode == 'record':
        print(lines[-1])
        return 0
    out = clean_env(final) if mode == 'env' else final
    if log:
        with open(log, 'a') as f:
            f.writelines(line + '\n' for line in lines)
    else:
        for line in lines:
            print(line, file=sys.stderr)
    for k, v in out.items():
        if '\n' in v:
            raise Usage(f'{k} holds a newline')
        print(f'{k}={v}')
    return 0


def main(argv):
    """The command line (see the top of the file)."""
    if argv[:1] == ['--selftest']:
        return selftest()
    try:
        if argv[:1] == ['run']:
            if '--' not in argv or argv.index('--') == len(argv) - 1:
                raise Usage('run ITEM... -- COMMAND...')
            cut = argv.index('--')
            return run_command(argv[1:cut], argv[cut + 1:])
        if argv and argv[0] in ('env', 'settings', 'record'):
            return print_settings(argv[0], argv[1:])
    except (Clash, Usage) as e:
        print(f'settings_env.py: {e}', file=sys.stderr)
        return 2
    print(__doc__.split('\n\n')[4] if len(__doc__.split('\n\n')) > 4 else __doc__, file=sys.stderr)
    return 2


class Checker:
    """Counts the self test's checks and prints each as ok or FAIL."""

    def __init__(self):
        """Starts with no failure."""
        self.ok = True

    def check(self, cond, what):
        """Prints one check's result and remembers a failure."""
        self.ok &= bool(cond)
        print(f"  {'ok  ' if cond else 'FAIL'} {what}")


class Fixture:
    """The self test's scratch folder and the settings files made in it."""

    def __init__(self):
        """Makes the scratch folder and its settings files."""
        import tempfile
        self.d = tempfile.mkdtemp(prefix='settings_env_')

    def w(self, name, text):
        """Writes a file in the folder; returns it as an @file item."""
        p = os.path.join(self.d, name)
        with open(p, 'w') as f:
            f.write(text)
        return '@' + p


def check_resolution(ck, fx):
    """Layers: a marked override replaces an earlier value and is reported; clashes stop loading; explicit layers apply."""
    w = fx.w
    fx.a = a = w('a.env', '# a\nXROUTE_A=1\nXROUTE_B=2\n\nXROUTE_P=x;y\n')
    fx.b = b = w('b.env', 'override XROUTE_A=5\nXROUTE_C=3\nXROUTE_B=2\n')
    fx.c = w('c.env', 'XROUTE_A=9\n')
    fx.dup = w('dup.env', 'XROUTE_A=1\nXROUTE_A=1\n')
    fx.bad = w('bad.env', 'export XROUTE_A=1\n')
    fin, src, rep = resolve([a, b])
    ck.check(fin == {'XROUTE_A': '5', 'XROUTE_B': '2', 'XROUTE_P': 'x;y', 'XROUTE_C': '3'} and
          rep == [('XROUTE_A', '1', 'a.env:2', '5', 'b.env:1')],
          'a marked override replaces an earlier file\'s value and is reported; the same value again is no clash')



def check_clashes(ck, fx):
    """What stops loading: an unmarked redefinition, a name twice, a bad line, a missing file; explicit values replace."""
    d, a, c, dup, bad = fx.d, fx.a, fx.c, fx.dup, fx.bad
    def clash(items, part):
        """Whether loading the items stops with a message holding `part`."""
        try:
            resolve(items)
        except Clash as e:
            return part in str(e)
        return False

    ck.check(clash([a, c], 'c.env:1: XROUTE_A=9 would replace XROUTE_A=1 from a.env:2'),
          'an unmarked redefinition with another value stops loading, naming both lines')
    ck.check(clash([dup], 'dup.env:2: XROUTE_A is set twice'), 'a name twice in one file stops loading')
    ck.check(clash([bad], 'bad.env:1: not a NAME=value'), 'a line that is not NAME=value stops loading')
    ck.check(clash(['@' + os.path.join(d, 'none.env')], 'not found'), 'a missing settings file stops loading')
    fin, _, rep = resolve([a, c.replace('c.env', 'a.env')[:0] or a, 'XROUTE_A=7'])
    ck.check(fin['XROUTE_A'] == '7' and rep == [('XROUTE_A', '1', 'a.env:2', '7', 'the command line')],
          'an explicit VAR=value replaces a file\'s value, reported (the same file twice is no clash)')
    fin, _, rep = resolve([a], explicit=[('--set', [('XROUTE_B', '4')]), ('this run', [('XROUTE_B', '6')])])
    ck.check(fin['XROUTE_B'] == '6' and rep == [('XROUTE_B', '2', 'a.env:3', '6', 'this run'),
                                              ('XROUTE_B', '4', '--set', '6', 'this run')],
          'explicit layers apply in order, each replacement reported against the final value')

def check_clean_environment(ck):
    """The clean, sealed environment a run gets, and the notes about leaked shell variables."""
    shell = {'PATH': '/bin', 'HOME': '/h', 'LC_ALL': 'C', 'DYLD_LIBRARY_PATH': '/l', 'PD39ROUTE_SLOW_PLATEAU': '3',
             'GR_SIGNPOSTS': '1', 'SLACK_BANDS': '16', 'EDITOR': 'vi', 'KEEP_ROUTE': '1', 'GR_NICE': '0'}
    env = clean_env({'XROUTE_A': '1', 'PD37ROUTE_THREADS': '8'}, {'DESIGN': 'ariane'}, environ=shell)
    ck.check(env == {'PATH': '/bin', 'HOME': '/h', 'LC_ALL': 'C', 'DYLD_LIBRARY_PATH': '/l', 'XROUTE_A': '1',
                  'PD37ROUTE_THREADS': '8', SEAL: 'PD37ROUTE_THREADS,XROUTE_A', 'DESIGN': 'ariane'},
          'a clean environment: system variables, the settings, their seal and the helpers -- nothing else from the '
          'shell (no stray setting, no SLACK_BANDS, no EDITOR)')
    ck.check(notes([], environ=shell) == [
        'ignored: GR_SIGNPOSTS=1 in the shell environment (settings come only from settings files and explicit options)',
        'ignored: PD39ROUTE_SLOW_PLATEAU=3 in the shell environment (settings come only from settings files and '
        'explicit options)'], 'every setting-shaped shell variable left out is named as ignored')
    try:
        clean_env({'PATH': '/x'}, environ=shell)
        ck.check(False, 'a setting named like a system variable is refused')
    except Clash:
        ck.check(True, 'a setting named like a system variable is refused')
    try:
        clean_env({'XROUTE_A': '1'}, {'XROUTE_A': '2'}, environ=shell)
        ck.check(False, 'a helper variable named like a setting is refused')
    except Clash:
        ck.check(True, 'a helper variable named like a setting is refused')
    ck.check(clean_env({'KEEP_ROUTE': '1', 'VROUTE_EPS': '0.1'}, environ=shell)[SEAL] == 'VROUTE_EPS',
          'only setting-shaped names are sealed (a wrapper variable such as KEEP_ROUTE passes, unsealed)')
    ck.check('PD39ROUTE_X' not in clean_env({}, environ=shell) and clean_env({}, environ=shell)[SEAL] == '',
          'no settings: an empty seal (the router then expects none)')

def check_command_lines(ck, fx):
    """The command line: env, run and settings, with a clean sealed environment and the leaked variable named."""
    import subprocess
    a, c = fx.a, fx.c
    r = subprocess.run([sys.executable, __file__, 'env', a, 'XROUTE_C=4'], capture_output=True, text=True,
                       env={'PATH': os.environ.get('PATH', '/bin'), 'PD39ROUTE_LEAK': '1'})
    lines = r.stdout.splitlines()
    ck.check(r.returncode == 0 and 'XROUTE_C=4' in lines and f'{SEAL}=XROUTE_A,XROUTE_B,XROUTE_C,XROUTE_P' in lines
          and not any(ln.startswith('PD39ROUTE_LEAK') for ln in lines) and 'ignored: PD39ROUTE_LEAK=1' in r.stderr,
          'command line: env prints the clean, sealed environment and names the leaked variable')
    r = subprocess.run([sys.executable, __file__, 'run', a, 'XROUTE_C=4', '--', 'env'], capture_output=True, text=True,
                       env={'PATH': os.environ.get('PATH', '/bin'), 'PD39ROUTE_LEAK': '1'})
    ck.check(r.returncode == 0 and sorted(x for x in r.stdout.splitlines() if not x.startswith('LC_')) == sorted(
        [f"PATH={os.environ.get('PATH', '/bin')}", 'XROUTE_A=1', 'XROUTE_B=2', 'XROUTE_P=x;y', 'XROUTE_C=4',
         f'{SEAL}=XROUTE_A,XROUTE_B,XROUTE_C,XROUTE_P']) and 'ignored: PD39ROUTE_LEAK=1' in r.stderr,
          'command line: run gives the command exactly the clean, sealed environment (locale aside: Python sets LC_CTYPE)')
    r = subprocess.run([sys.executable, __file__, 'settings', a, c], capture_output=True, text=True)
    ck.check(r.returncode == 2 and 'would replace' in r.stderr and not r.stdout, 'command line: a clash exits 2, prints nothing')

def check_repository_files(ck):
    """The repository's own settings files parse, and every documented stack of them resolves."""
    for f in sorted(os.listdir(HERE)):  # the repository's own settings files, in the stacks the flows use
        if f.endswith('.env'):
            try:
                parse_file(os.path.join(HERE, f))
            except Clash as e:
                ck.check(False, f'{f} parses: {e}')
    stacks = [['@standard.env', '@fast08.env'], ['@standard.env', '@fast08.env', '@speed08.env'],
              ['@standard.env', '@standard24.env', '@fast24.env'],
              ['@standard.env', '@standard24.env', '@fast24.env', '@standard25.env'],
              ['@standard.env', '@standard24.env', '@lean24.env'], ['@standard.env', '@standard24.env', '@lean24b.env']]
    good = True
    for s in stacks:
        try:
            resolve(s)
        except Clash as e:
            good = False
            print(f'    {" ".join(s)}: {e}')
    ck.check(good, 'every documented stack of the repository\'s settings files resolves (each redefinition marked)')

def check_record_line(ck, fx):
    """The record line (2026-12-13): the binary's own hash, the source, the configuration as given and resolved."""
    d, a, w = fx.d, fx.a, fx.w
    import subprocess
    fake = os.path.join(d, 'pdXroute')
    w('pdXroute', '#!/bin/sh\nexit 0\n')
    os.chmod(fake, 0o755)
    r = subprocess.run([sys.executable, __file__, 'record', '--router', fake, a, 'XROUTE_C=4'], capture_output=True,
                       text=True)
    import hashlib
    hb = hashlib.sha256(open(fake, 'rb').read()).hexdigest()[:16]
    hs = hashlib.sha256(b'XROUTE_A=1\nXROUTE_B=2\nXROUTE_C=4\nXROUTE_P=x;y\n').hexdigest()[:16]
    ck.check(r.returncode == 0 and r.stdout.startswith(f'record: router pdXroute ({fake}) sha256 {hb} built ') and
          f'config {a} XROUTE_C=4 -> 4 settings sha256 {hs}' in r.stdout and ' source ' in r.stdout,
          'record: names the binary by its hash, the source, and the configuration as given and resolved')
    r = subprocess.run([sys.executable, __file__, 'run', a, '--', fake, 'x'], capture_output=True, text=True)
    ck.check(r.returncode == 0 and f'record: router pdXroute ({fake}) sha256 {hb}' in r.stderr,
          'record: run writes the record line for the router it starts')
    lg = os.path.join(d, 'rec.log')
    r = subprocess.run([sys.executable, __file__, 'env', '--log', lg, '--router', fake, a], capture_output=True, text=True)
    ck.check(r.returncode == 0 and f'sha256 {hb}' in open(lg).read() and 'record:' not in r.stdout,
          'record: env --router writes it to the log, never into the environment')

def selftest():
    """Runs every check; 0 when all pass."""
    ck = Checker()
    fx = Fixture()
    check_resolution(ck, fx)
    check_clashes(ck, fx)
    check_clean_environment(ck)
    check_command_lines(ck, fx)
    check_repository_files(ck)
    check_record_line(ck, fx)
    print('SELF TEST ' + ('PASS' if ck.ok else 'FAIL'))
    return 0 if ck.ok else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
