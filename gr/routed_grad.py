#!/usr/bin/env python3
"""routed_grad.py -- the timing gradient of gr/grad_arcs.py from a finished route's own slacks instead of the .net's
(HISTORY_COST_SWEEP.md Part 308). The .net's slacks were estimated before routing: after it, many of the paths they call
failing meet their timing. Standard library only; the slacks come from the contest's OpenROAD (gr/pin_slack.tcl).

  python3 gr/routed_grad.py DESIGN_DIR ROUTE ENDPOINTS OUT.arcs   |   --selftest

ENDPOINTS: the contest's endpoint count N. OUT.arcs has grad_arcs.py's format; OUT.arcs.slacks keeps the pin slacks. The
folder of OUT must not contain a space (OpenROAD). A pin OpenROAD gives no slack is untimed (1e30).
"""
import os
import subprocess
import sys

import elmore_rows
import grad_arcs

HERE = os.path.dirname(os.path.abspath(__file__))
UNTIMED = 1e30
GAMMA = 0.05  # grad_arcs.py's default


def script(folder):
    """Writes the OpenROAD script into the folder: timing_slack.tcl's set-up, then pin_slack.tcl."""
    with open(os.path.join(HERE, 'timing_slack.tcl')) as f:
        head, mark, _ = f.read().partition('source "./NanGate45/setRC.tcl"\n')
    if not mark:
        raise SystemExit('routed_grad.py: timing_slack.tcl no longer sources setRC.tcl')
    path = os.path.join(folder, 'pin_slack.tcl')
    with open(os.path.join(HERE, 'pin_slack.tcl')) as f, open(path, 'w') as out:
        out.write(head + mark + f.read())
    return path


def measure(design_dir, route, out):
    """Has OpenROAD write the route's pin slacks to `out`; returns what it printed about them."""
    import timing_loop as tl
    d = os.path.abspath(design_dir)
    tcl = script(os.path.dirname(os.path.abspath(out)))
    env = tl.tool_env({'DESIGN': os.path.basename(d), 'DESIGN_DIR': os.path.dirname(d),
                       'ROUTE': os.path.abspath(route), 'OUT': os.path.abspath(out)})
    r = subprocess.run([tl.OPENROAD, '-exit', tcl], cwd=tl.EVAL_DIR, env=env, capture_output=True, text=True,
                       stdin=subprocess.DEVNULL)
    if 'PINSLACKS' not in r.stdout:
        raise SystemExit('routed_grad.py: OpenROAD failed:\n' + (r.stdout + r.stderr)[-2000:])
    return ' '.join(r.stdout[r.stdout.index('\nROUTE ') + 1:].split())


def read_slacks(path):
    """{pin name: slack} of a pin slack file, names without backslashes as grad_arcs.read_net gives them."""
    out = {}
    with open(path) as f:
        for line in f:
            name, _, slack = line.rstrip('\n').rpartition('\t')
            out[name.replace('\\', '')] = min(float(slack), UNTIMED)  # OpenROAD prints INF
    return out


def with_slacks(nets, slacks):
    """The nets of read_net with the routed slacks, and how many of their pins had none."""
    missing = sum(1 for pins in nets for name, _ in pins if name not in slacks)
    return [[(name, slacks.get(name, UNTIMED)) for name, _ in pins] for pins in nets], missing


def gradient(design_dir, slack_file, n_end):
    """grad_arcs.backprop's (G, per-sink gradients, stats) on the routed slacks."""
    d = design_dir.rstrip('/')
    base = os.path.join(d, os.path.basename(d))
    lib = os.path.join(HERE, 'bench', 'ispd25', 'ISPD2025_benchmarks', 'NanGate45', 'lib')
    cells = grad_arcs.lib_arcs(sorted(os.path.join(lib, f) for f in os.listdir(lib) if f.endswith('.lib')))
    with open(base + '.cap') as f:
        f.readline()
        w_wns, w_tns = (float(x) for x in f.readline().split()[-4:-2])
    nets, missing = with_slacks(grad_arcs.read_net(base + '.net'), read_slacks(slack_file))
    g, sinks, stats = grad_arcs.backprop(nets, cells, elmore_rows.components(base + '.def'), w_wns, w_tns, n_end, GAMMA)
    stats['pins_without_slack'] = missing
    return g, sinks, stats


def write(path, title, g, sinks):
    """The gradient file: "<net index> <G> <g_1> ... <g_m>" for every net with G > 0."""
    with open(path, 'w') as f:
        f.write(f'# {title}\n')
        for i, (x, s) in enumerate(zip(g, sinks)):
            if x > 0:
                f.write(f'{i} {x:.9g} ' + ' '.join(f'{v:.9g}' for v in s) + '\n')


def selftest():
    """grad_arcs' hand-made netlist: its own slacks given back as routed ones change nothing; a repaired path drops out."""
    import tempfile
    with tempfile.TemporaryDirectory() as folder:
        lib, table = os.path.join(folder, 'a.lib'), os.path.join(folder, 's')
        with open(lib, 'w') as f:
            f.write(grad_arcs.TEST_LIB)
        with open(table, 'w') as f:
            f.writelines(f'{n}\t{s}\n' for pins in grad_arcs.TEST_NETS for n, s in pins if n != 's1/RN')
        cells, slacks = grad_arcs.lib_arcs([lib]), read_slacks(table)
        ok = 'source "./NanGate45/setRC.tcl"\n# pin_slack.tcl' in open(script(folder)).read()

    def grad(values):
        """The nets' gradient at gamma 0 with these pin slacks."""
        nets, missing = with_slacks(grad_arcs.TEST_NETS, values)
        return grad_arcs.backprop(nets, cells, grad_arcs.TEST_INST, -10.0, -100.0, 4, 0.0)[0], missing
    ok &= grad(slacks) == ([85.0, 0.0, 60.0, 25.0, 0.0, 0.0], 1)       # one pin without a slack, untimed anyway
    ok &= grad(dict(slacks, **{'f3/D': 0.1}))[0] == [60.0, 0.0, 60.0, 0.0, 0.0, 0.0]
    print('SELF TEST', 'PASS' if ok else 'FAIL')
    return ok


def main():
    """Reads the command line, measures the slacks and writes the gradient."""
    a = sys.argv[1:]
    if a == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    if len(a) != 4 or not os.path.isdir(a[0]) or not os.path.isfile(a[1]) or not a[2].isdigit() or ' ' in a[3]:
        sys.exit(__doc__.split('\n\n')[1] + '\n(a missing file, or a wrong option)')
    said = measure(a[0], a[1], a[3] + '.slacks')
    g, sinks, stats = gradient(a[0], a[3] + '.slacks', int(a[2]))
    line = ' '.join(f'{k} {v}' for k, v in stats.items())
    print(said, '\n' + line, f'nets_with_gradient {sum(1 for x in g if x > 0)}')
    write(a[3], f'routed_grad.py {a[0]} {a[1]}: {line}', g, sinks)


if __name__ == '__main__':
    main()
