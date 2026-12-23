#!/usr/bin/env python3
"""grad_arcs.py -- Part 245 step B1 (HISTORY_COST_SWEEP.md Part 253): the arc-level timing gradient of the ISPD 2026
gradient-guided router (Xiao et al., doi:10.1145/3764386.3779588, section 3.1), from the contest's own per-pin slacks.
Standard library only.

  python3 gr/grad_arcs.py DESIGN_DIR [--lib-dir DIR] [--gamma F] [--endpoints N] [--out FILE]   |   --selftest

The objective is the contest score's timing part, S = w_wns x WNS + w_tns x TNS / N (N endpoints; lower is better,
both weights negative, from the design's .cap). Its gradient against each pin's arrival time is pushed from the
endpoints back to the start points:
- an endpoint e with negative slack s_e gets |w_tns| / N (TNS) plus |w_wns| x p_e (WNS as a log-sum-exp soft-min over
  the failing endpoints: p_e = exp(-s_e / gamma) / sum, the paper's eqs. 8-9);
- a net's driver gets the sum of its sinks' (eq. 16);
- a cell's output is split over the inputs that reach it by a combinational arc (Liberty), by a soft-max of the inputs'
  arrival times, which -- inputs of one cell sharing their required time -- is a soft-max of minus their slacks
  (eqs. 13-14);
- a sink's arc gradient is the sink's own (eq. 17).
Sequential cells and macros end paths (setup / recovery checks: endpoints) and start them (clock-to-output arcs are not
followed); a port is an endpoint as a sink and a start point as a driver. gamma is a fraction of |WNS| (the paper's
value is unreadable in the copy read, Part 252), the same at endpoints and cells; 0 is the hard max.

What a net gets (net_weights): G = its driver's gradient (the sum of its sinks'), its weight G / ref capped at 1 (ref:
a quantile of the positive G), and each sink's share g_s / G -- the knet / K and crit of pd39route's
PD39ROUTE_TIMING_TREE file (`elmore_rows.py --grad` writes it).

--out FILE writes "<net index> <G> <g_1> ... <g_m>" (sinks in the .net's order) for every net with G > 0.
"""
import math
import os
import re
import sys

THROUGH = {None, 'combinational', 'combinational_rise', 'combinational_fall', 'three_state_enable',
           'three_state_disable'}  # arcs a data path follows through a cell (not a register's clear / preset: Q starts
                                   # a path, and the reset tree is untimed -- slack 1e30 -- on every design read)
CHECK = re.compile(r'(setup|recovery)_')                # an input with one of these is an endpoint


def base(pin):
    """A bus member's bus name ('addr_in[3]' -> 'addr_in'); other pins as they are."""
    return pin.split('[', 1)[0]


TOKEN = re.compile(r'(\w+)\s*\(([^(){};]*)\)\s*\{|(\})|(\w+)\s*:\s*([^;{}]*);')


class LibertyTokens:
    """What the tokens of one Liberty file have said so far: the open groups, the pins' directions, the timing groups."""

    def __init__(self):
        """Starts outside every group."""
        self.stack, self.pins, self.groups, self.cur = [], {}, [], None

    def cell(self):
        """The name of the cell the open groups are in, or None."""
        return next((n for k, n in self.stack if k == 'cell'), None)

    def open_group(self, kind, name):
        """A group's head: name (args) {."""
        self.stack.append((kind, name))
        if kind == 'timing':
            self.cur = {'related': [], 'type': None}

    def close_group(self):
        """A closing brace; a timing group is kept with its cell and pin."""
        kind, _ = self.stack.pop()
        if kind != 'timing':
            return
        cell = self.cell()
        pin = next((n for k, n in reversed(self.stack) if k in ('pin', 'bus')), None)
        if cell and pin:
            self.groups.append((cell, base(pin), self.cur['related'], self.cur['type']))
        self.cur = None

    def attribute(self, key, val):
        """An attribute: a pin's direction, or a timing group's related pins or type."""
        kind, name = self.stack[-1]
        if key == 'direction' and kind in ('pin', 'bus'):
            cell = self.cell()
            if cell:
                self.pins[(cell, base(name))] = val
        elif self.cur is not None and kind == 'timing':
            if key == 'related_pin':
                self.cur['related'] = [base(x) for x in val.replace('"', ' ').split()]
            elif key == 'timing_type':
                self.cur['type'] = val


def lib_arcs(paths):
    """Liberty files -> {cell: (through {output: set(inputs)}, checks set(inputs))}, pins by base name. Read as tokens
    (a group's head "name (args) {", "}", an attribute "name : value ;"); everything else is skipped."""
    cells = {}
    for path in paths:
        text = re.sub(r'/\*.*?\*/', ' ', open(path, errors='replace').read(), flags=re.S).replace('\\\n', ' ')
        lib = LibertyTokens()
        for m in TOKEN.finditer(text):
            if m.group(1):
                lib.open_group(m.group(1), m.group(2).strip().strip('"'))
            elif lib.stack and m.group(3):
                lib.close_group()
            elif lib.stack:
                lib.attribute(m.group(4), m.group(5).strip().strip('"').strip())
        for cell, pin, rel, ty in lib.groups:
            thr, chk = cells.setdefault(cell, ({}, set()))
            d = lib.pins.get((cell, pin))
            if d == 'output' and ty in THROUGH:
                thr.setdefault(pin, set()).update(rel)
            elif d == 'input' and ty and CHECK.match(ty):
                chk.add(pin)
    return cells


def read_net(path):
    """The .net -> [[(pin name, slack)], ...] in its order, the driver first."""
    out, cur = [], None
    for line in open(path):
        s = line.strip()
        if s == '(':
            cur = []
        elif s == ')':
            if cur is not None:
                out.append(cur)
            cur = None
        elif cur is not None and '[' in s and ',' in s:
            nm, rest = s.split(',', 1)
            cur.append((nm.strip().replace('\\', ''), float(rest.split(',', 1)[0])))
    return out


def softmax_neg(slacks, gamma):
    """Shares by minus slack: exp(-(s - min) / gamma) normalised; gamma <= 0: the worst ones share equally."""
    lo = min(slacks)
    if gamma <= 0:
        k = [1.0 if s == lo else 0.0 for s in slacks]
    else:
        k = [math.exp(-(s - lo) / gamma) for s in slacks]
    t = sum(k)
    return [x / t for x in k]


def index_pins(nets):
    """Numbers the pins of read_net's lists. Returns (name, slack per pin, driver pin per net, sink pins per net,
    pin id by name)."""
    pid, name, slack = {}, [], []
    drv, sinks = [], []
    for pins in nets:
        ids = []
        for nm, sl in pins:
            i = pid.get(nm)
            if i is None:
                i = pid[nm] = len(name)
                name.append(nm)
                slack.append(sl)
            ids.append(i)
        drv.append(ids[0] if ids else -1)
        sinks.append(ids[1:])
    return name, slack, drv, sinks, pid


def cell_inputs(pid, inst, thr_b):
    """The pin ids of the inputs that reach a cell output by a combinational arc, or None."""
    ins = [pid[f'{inst}/{q}'] for q in sorted(thr_b) if f'{inst}/{q}' in pid]
    if not ins:  # a bus: its members are named in the .net, not the bus
        ins = [j for q in sorted(thr_b) for j in [pid.get(f'{inst}/{q}')] if j is not None]
    return ins or None


def classify_pins(name, pid, pred_net, cells, inst_cell):
    """Per pin: the inputs that reach it through its cell (or None), whether it is an endpoint, and the cell types
    the Liberty files did not know."""
    P = len(name)
    pred_cell = [None] * P               # a cell output's inputs (combinational arcs)
    end = [False] * P
    unknown = set()
    for i, nm in enumerate(name):
        inst, sl, pin = nm.rpartition('/')
        if not sl:                       # a port: an endpoint as a sink, a start point as a driver
            end[i] = pred_net[i] >= 0
            continue
        c = cells.get(inst_cell.get(inst))
        if c is None:
            unknown.add(inst_cell.get(inst))
            continue
        thr, chk = c
        b = base(pin)
        if b in chk:
            end[i] = True
        if b in thr:
            pred_cell[i] = cell_inputs(pid, inst, thr[b])
    return pred_cell, end, unknown


def topological_order(pred_net, pred_cell):
    """Topological order of the forward graph (driver -> sink, input -> output); pins on a loop are left out."""
    P = len(pred_net)
    succ = [[] for _ in range(P)]
    indeg = [0] * P
    for i in range(P):
        ps = ([pred_net[i]] if pred_net[i] >= 0 else []) + (pred_cell[i] or [])
        for p in ps:
            succ[p].append(i)
        indeg[i] = len(ps)
    order = [i for i in range(P) if indeg[i] == 0]
    k = 0
    while k < len(order):
        for j in succ[order[k]]:
            indeg[j] -= 1
            if indeg[j] == 0:
                order.append(j)
        k += 1
    return order


def push_back(g, order, pred_net, pred_cell, slack, gam):
    """Pushes the endpoint gradients back through the nets and cells, last pin first."""
    for v in reversed(order):
        if g[v] == 0.0:
            continue
        if pred_net[v] >= 0:
            g[pred_net[v]] += g[v]
        if pred_cell[v]:
            for q, sh in zip(pred_cell[v], softmax_neg([slack[q] for q in pred_cell[v]], gam)):
                g[q] += g[v] * sh


def backprop(nets, cells, inst_cell, w_wns, w_tns, n_end, gamma):
    """The gradient of S against every pin's arrival time. nets: read_net's lists; inst_cell: {instance: cell};
    gamma: absolute, in the slacks' unit. Returns (G per net, [g per sink] per net, stats)."""
    name, slack, drv, sinks, pid = index_pins(nets)
    P = len(name)
    pred_net = [-1] * P                  # a sink's driver
    for d, ss in zip(drv, sinks):
        for s in ss:
            pred_net[s] = d
    pred_cell, end, unknown = classify_pins(name, pid, pred_net, cells, inst_cell)
    order = topological_order(pred_net, pred_cell)
    # seeds at the failing endpoints
    g = [0.0] * P
    fail = [i for i in range(P) if end[i] and slack[i] < 0]
    wns = min((slack[i] for i in fail), default=0.0)
    gam = gamma * abs(wns)
    if fail:
        p = softmax_neg([slack[i] for i in fail], gam)
        for i, pe in zip(fail, p):
            g[i] = abs(w_wns) * pe + abs(w_tns) / n_end
    push_back(g, order, pred_net, pred_cell, slack, gam)
    G = [g[d] if d >= 0 else 0.0 for d in drv]
    gs = [[g[s] for s in ss] for ss in sinks]
    regs = {name[i].rpartition('/')[0] for i in range(P) if end[i] and '/' in name[i]}
    stats = {'pins': P, 'endpoints': sum(end), 'registers_outputs': len(regs) + sum(1 for i in range(P) if end[i]
                                                                                  and '/' not in name[i]), 'failing': len(fail), 'wns': wns, 'gamma': gam,
             'loop_pins': P - len(order), 'unknown_cells': sorted(x for x in unknown if x)[:5],
             'seed': sum(g[i] for i in fail) if fail else 0.0}
    return G, gs, stats


def net_weights(G, gs, q=0.99, wmin=0.01, ref_min=0.0):
    """{net index: (weight, [crit per sink])} for the nets whose weight G / ref (capped at 1) is at least wmin; ref the
    q-quantile of the positive G, or ref_min if larger (Part 254: G is the score's change per ns of delay, so a design
    whose timing is worth little in score -- visible NVDLA, q99 4e-4 -- is not scaled up to the others' bias). crit is
    each sink's share of G (summing to 1)."""
    pos = sorted(x for x in G if x > 0)
    if not pos:
        return {}, 0.0
    ref = max(ref_min, pos[min(len(pos) - 1, max(0, int(math.ceil(q * len(pos))) - 1))])
    out = {}
    for i, (x, s) in enumerate(zip(G, gs)):
        w = min(1.0, x / ref) if x > 0 else 0.0
        if w >= wmin and s:
            out[i] = (w, [v / x for v in s])
    return out, ref


def design_grad(design_dir, lib_dir, gamma, n_end=None):
    """The whole design: (G, gs, stats) from its .net, .def, .cap and lib_dir's Liberty files."""
    import elmore_rows  # the DEF components reader
    d = design_dir.rstrip('/')
    nm = os.path.basename(d)
    cells = lib_arcs(sorted(os.path.join(lib_dir, f) for f in os.listdir(lib_dir) if f.endswith('.lib')))
    with open(os.path.join(d, nm + '.cap')) as f:
        f.readline()
        w = [float(x) for x in f.readline().split()[-4:]]
    nets = read_net(os.path.join(d, nm + '.net'))
    comp = elmore_rows.components(os.path.join(d, nm + '.def'))
    if n_end is None:  # count the endpoints first (the contest's N, when not given)
        _, _, st = backprop(nets, cells, comp, w[0], w[1], 1, gamma)
        n_end = max(1, st['registers_outputs'])  # OpenROAD's count (the contest's N on ariane and NVDLA, Part 215)
    G, gs, st = backprop(nets, cells, comp, w[0], w[1], n_end, gamma)
    st['n_end'], st['w_wns'], st['w_tns'] = n_end, w[0], w[1]
    return G, gs, st


TEST_LIB = ('library (t) {\n'
            ' cell (INV) { pin (A) { direction : input; capacitance : 1; }\n'
            '  pin (Z) { direction : output; timing () { related_pin : "A"; } } }\n'
            ' cell (ND2) { pin (A) { direction : input; }\n pin (B) { direction : input; }\n'
            '  pin (Z) { direction : output;\n   timing () {\n    related_pin : "A";\n   }\n'
            '   timing () {\n    related_pin : "B";\n    timing_type : combinational_fall;\n   }\n  }\n }\n'
            ' cell (DFF) {\n  pin (D) {\n   direction : input;\n   timing () {\n    related_pin : "CK";\n'
            '    timing_type : setup_rising;\n   }\n   timing () {\n    related_pin : "CK";\n    timing_type : hold_rising;\n'
            '   }\n  }\n  pin (CK) { direction : input; clock : true; }\n'
            '  pin (Q) {\n   direction : output;\n   timing () {\n    related_pin : "CK";\n    timing_type : rising_edge;\n'
            '   }\n  }\n }\n'
            ' cell (DFFR) {\n  pin (D) { direction : input; timing () { related_pin : "CK"; timing_type : setup_rising; } }\n'
            '  pin (RN) { direction : input; timing () { related_pin : "CK"; timing_type : recovery_rising; } }\n'
            '  pin (CK) { direction : input; }\n  pin (Q) { direction : output;\n'
            '   timing () { related_pin : "CK"; timing_type : rising_edge; }\n'
            '   timing () { related_pin : "RN"; timing_type : clear; }\n  }\n }\n'
            ' cell (RAM) {\n  bus (rd_out) {\n   direction : output;\n   timing () {\n    related_pin : "clk" ;\n'
            '    timing_type : rising_edge;\n   }\n  }\n  bus (addr_in) {\n   direction : input;\n   timing () {\n'
            '    related_pin : clk;\n    timing_type : setup_rising ;\n   }\n  }\n }\n}\n')
TEST_INST = {'s1': 'DFFR', 'u1': 'ND2', 'u2': 'INV', 'f1': 'DFF', 'f2': 'DFF', 'f3': 'DFF', 'f4': 'DFF', 'm': 'RAM'}
TEST_NETS = [[('s1/Q', -3.0), ('u1/A', -3.0), ('u2/A', -1.0)],
             [('in1', -2.0), ('u1/B', -2.0)],
             [('u1/Z', -3.0), ('f1/D', -3.0), ('f2/D', -2.0)],
             [('u2/Z', -1.0), ('f3/D', -1.0)],
             [('in2', 0.5), ('f4/D', 0.5), ('m/addr_in[3]', 0.5)],
             [('rst', 1e30), ('s1/RN', 1e30)]]  # an untimed reset: no gradient through s1's clear arc


def near(got, want, tol=1e-9):
    """Whether two lists of numbers agree to within tol."""
    return all(abs(a - b) < tol for a, b in zip(got, want))


def selftest_liberty(folder):
    """The arcs read from the test library: (whether they are right, the arcs)."""
    lp = os.path.join(folder, 'a.lib')
    open(lp, 'w').write(TEST_LIB)
    cells = lib_arcs([lp])
    ok = cells.get('INV') == ({'Z': {'A'}}, set()) and cells.get('ND2') == ({'Z': {'A', 'B'}}, set())
    ok &= cells.get('DFF') == ({}, {'D'}) and cells.get('RAM') == ({}, {'addr_in'})
    ok &= cells.get('DFFR') == ({}, {'D', 'RN'})  # the clear arc is not a data arc
    if not ok:
        print('grad_arcs selftest: Liberty FAIL', cells)
    return ok, cells


def selftest_gamma0(cells):
    """Gamma 0: every gradient goes to the worst input; a loop (two inverters in a ring) is left out and counted."""
    G, gs, st = backprop(TEST_NETS, cells, TEST_INST, -10.0, -100.0, 4, 0.0)
    want = [85.0, 0.0, 60.0, 25.0, 0.0, 0.0]  # seeds f1 10 + 25, f2 25, f3 25; u1/Z 60 -> all to A (worst); s1/Q 60 + 25
    ok = near(G, want) and near(gs[0][:2], [60.0, 25.0])
    ok &= st['endpoints'] == 6 and st['registers_outputs'] == 6 and st['failing'] == 3 and st['loop_pins'] == 0
    ok &= abs(st['seed'] - 85.0) < 1e-9
    if not ok:
        print('grad_arcs selftest: gamma 0 FAIL', G, gs, st)
    ring = [[('r1/Z', -3.0), ('r2/A', -3.0)], [('r2/Z', -3.0), ('r1/A', -3.0)]]
    G2, _, st2 = backprop(TEST_NETS + ring, cells, dict(TEST_INST, r1='INV', r2='INV'), -10.0, -100.0, 4, 0.0)
    return ok and st2['loop_pins'] == 4 and abs(G2[0] - 85.0) < 1e-9


def selftest_gamma1(cells):
    """Gamma 1 (a fraction of |WNS| = 3, so 3 ns): WNS soft-min over f1 -3, f2 -2, f3 -1; u1 splits A -3 / B -2."""
    G, gs, _ = backprop(TEST_NETS, cells, TEST_INST, -10.0, -100.0, 4, 1.0 / 3.0)
    e = [math.exp(3), math.exp(2), math.exp(1)]
    seed = [10 * x / sum(e) + 25 for x in e]
    z = seed[0] + seed[1]
    a, b = e[0] / (e[0] + e[1]), e[1] / (e[0] + e[1])
    want = [z * a + seed[2], z * b, z, seed[2], 0.0, 0.0]
    ok = near(G, want) and abs(G[0] + G[1] - 85.0) < 1e-9 and near(gs[2][:2], seed[:2])  # conserved
    if not ok:
        print('grad_arcs selftest: gamma 1 FAIL', G, want)
    return ok


def selftest_weights(cells):
    """net_weights: ref the largest (q 1): 85 -> 1, 60 -> 0.706, 25 -> 0.294; G 0 nets are not listed."""
    G, gs, _ = backprop(TEST_NETS, cells, TEST_INST, -10.0, -100.0, 4, 0.0)
    nw, ref = net_weights(G, gs, 1.0, 0.01)
    ok = ref == 85.0 and sorted(nw) == [0, 2, 3] and abs(nw[2][0] - 60 / 85) < 1e-12
    ok &= abs(sum(nw[0][1]) - 1.0) < 1e-12 and abs(nw[0][1][0] - 60 / 85) < 1e-12
    nw, _ = net_weights(G, gs, 1.0, 0.5)  # the floor drops net 3 (0.294)
    ok &= sorted(nw) == [0, 2]
    nw, ref = net_weights(G, gs, 1.0, 0.01, 170.0)  # Part 254: ref_min above the quantile -- 85 -> 0.5, 25 -> 0.147
    ok &= ref == 170.0 and abs(nw[0][0] - 0.5) < 1e-12 and abs(nw[3][0] - 25 / 170) < 1e-12
    nw, ref = net_weights(G, gs, 1.0, 0.01, 10.0)  # below it: the quantile, unchanged
    ok &= ref == 85.0 and nw[0][0] == 1.0
    if not ok:
        print('grad_arcs selftest: net_weights FAIL', nw, ref)
    return ok


def selftest():
    """A hand-made netlist (slacks in ns): s1 (a flip-flop) launches n0 to u1/A and u2/A; port in1 drives u1/B; u1 (two
    inputs) drives f1/D and f2/D; u2 drives f3/D; port in2 drives f4/D (positive). Checked by hand at gamma 0 and 1."""
    import tempfile
    t = tempfile.mkdtemp()
    ok, cells = selftest_liberty(t)
    ok &= selftest_gamma0(cells)
    ok &= selftest_gamma1(cells)
    ok &= selftest_weights(cells)
    # read_net: the .net's own format
    net = os.path.join(t, 'x.net')
    open(net, 'w').write('a\n(\ns1/Q, -3e-10, [(0, 1, 2)]\nu\\/1/A, 1e-10, [(0, 1, 3), (1, 1, 3)]\n)\n')
    ok &= read_net(net) == [[('s1/Q', -3e-10), ('u/1/A', 1e-10)]]
    print('grad_arcs selftest:', 'pass' if ok else 'FAIL')
    return ok


def number_option(opts, name, default, kind, valid, rule, p):
    """The option's value as `kind`, or the default if it is not given; a bad one is added to the problems p."""
    if name not in opts:
        return default
    try:
        v = kind(opts[name])
        if valid(v):
            return v
    except ValueError:
        pass
    p.add(f"{name} must be {rule} (got '{opts[name]}')")
    return default


def read_command_line(argv):
    """The checked command line: (design folder, library folder, gamma, endpoints, output file or None)."""
    import flowcheck
    opts, a, p = flowcheck.parse_options(argv, {'--lib-dir': 'value', '--gamma': 'value', '--endpoints': 'value',
                                                '--out': 'value'}, 1, 'grad_arcs.py')
    here = os.path.dirname(os.path.abspath(__file__))
    lib_dir = opts.get('--lib-dir', os.path.join(here, 'bench', 'ispd25', 'ISPD2025_benchmarks', 'NanGate45', 'lib'))
    d = a[0].rstrip('/') if a else ''
    if a and p.need_dir(d, 'DESIGN_DIR'):
        for ext in ('.def', '.net', '.cap'):
            p.need_file(os.path.join(d, os.path.basename(d) + ext), f"the design's {ext} file")
    p.need_dir(lib_dir, '--lib-dir')
    gamma = number_option(opts, '--gamma', 0.05, float, lambda v: v >= 0, 'a number >= 0', p)
    n_end = number_option(opts, '--endpoints', None, int, lambda v: v >= 1, 'a positive integer', p)
    if '--out' in opts:
        p.need_output(opts['--out'], '--out')
    p.stop_if_any(__doc__)
    return a[0], lib_dir, gamma, n_end, opts.get('--out')


def main(argv):
    """The command line: the gradient of one design's nets, printed as quantiles and written to --out."""
    design, lib_dir, gamma, n_end, out = read_command_line(argv)
    G, gs, st = design_grad(design, lib_dir, gamma, n_end)
    stats = ' '.join(f'{k} {v}' for k, v in st.items())
    print(stats)
    pos = sorted(x for x in G if x > 0)
    print(f'nets with G > 0: {len(pos)} of {len(G)}; G quantiles 50/90/99/100%: '
          + ' '.join(f'{pos[min(len(pos) - 1, int(q * len(pos)))]:.4g}' for q in (0.5, 0.9, 0.99, 1.0)) if pos else '')
    if out is None:
        return
    with open(out, 'w') as f:
        f.write(f'# grad_arcs.py {design} gamma {gamma}: {stats}\n')
        for i, (x, s) in enumerate(zip(G, gs)):
            if x > 0:
                f.write(f'{i} {x:.9g} ' + ' '.join(f'{v:.9g}' for v in s) + '\n')


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    main(sys.argv[1:])
