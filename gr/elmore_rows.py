#!/usr/bin/env python3
"""elmore_rows.py -- per-net layer-bias rows from an Elmore delay model, for pd39route's PD39ROUTE_TIMING_ROWS
(HISTORY_COST_SWEEP.md Part 215). Standard library only.

  python3 gr/elmore_rows.py DESIGN_DIR SLACK_FILE|none MODE OUT.rows K KP [LIBERTY] [--tree OUT.tree] [--power-mult FILE]
      |  --selftest

The timing bias of the 2025 loop (Part 133) pulls a classed net's wire toward low-resistance layers, per step:
k[class] x R_l / max R. A delay model says otherwise: one micron of wire on layer l adds about
    d_l = R_drv x C_l + R_l x C_down          (kOhm x fF/um = ps/um)
to the net's delay, R_drv the driver's resistance and C_down the capacitance below the wire. With NanGate45's values
the driver term dominates, so metal4-8 (the highest C) are the worst layers for delay and metal2 beats them, where the
resistance-only bias ranks metal7-8 next to metal9-10. On blind mempool_tile_wrap these rows took the contest score
from 0.4879 to 0.1768 at K 70 (1st place 0.3576); on blind ariane 1.4605 -> 1.4368 at K 35 (Part 215).

Classes are the router's own (TimingLayerModel::classify): a net's slack -- the file's (MODE replace), the input pin
slack lowered by the file's (MODE min), or the input pin slack alone (SLACK_FILE none) -- over the worst; >= 0.7, 0.4,
0.1 -> class 3, 2, 1, weights 1, 1/2, 1/4 (the loop's k3, k3/2, k3/4). For each classed net:
    row_l = K x weight x d_l + KP x C_l / max C
(the second term is the loop's power term, kept as the class rows have it). R_drv: the driver pin's drive resistance,
the slope of the Liberty cell_rise / cell_fall tables against load (the middle transition row, averaged over the
pin's arcs); a driver the library does not describe (a port, a macro) takes the median of the classed nets'. C_down:
the sink pins' input capacitance (1.5 fF for a pin the library does not list) x (1 for one sink, 1/2 for more) plus
half the wire's (the pins' half-perimeter x the mean C of metal2-10). R_l, C_l: standard25.env's PD39ROUTE_LAYER_R /
_LAYER_C (NanGate45's setRC.tcl). A net the file does not class is not listed (its class-0 row, the power term, stays).

--power-mult FILE (Part 250): the power term of each listed net's row times its multiplier -- the per-net switching
activity of power_mult.py (`<net index> <m>` lines, hash-sign comments; an unlisted net keeps 1): row_l = K x weight x d_l +
m x KP x C_l / max C. The router applies PD39ROUTE_POWER_MULT to class rows and tree rows but leaves a net's own row as
given, so without this the classed nets kept the uniform power term. The tree file is unchanged (the router scales it).

--tree OUT.tree (Part 227) also writes pd39route's PD39ROUTE_TIMING_TREE file for the same nets: per net knet = K x
weight, R_drv, and each sink by its pin index with its input capacitance and its criticality -- its share of the net's
negative input pin slack (the .net's per-pin slack; sinks with none: an equal share each), summing to 1. The router
then weighs each GCell step by its place in the net's tree (pd39route.cpp, TimingTree); the rows file stays the
fallback for a net whose tree it cannot root.
"""
import os
import re
import statistics
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIBERTY = os.path.join(HERE, 'bench', 'ispd25', 'ISPD2025_benchmarks', 'NanGate45', 'lib',
                       'NangateOpenCellLibrary_typical.lib')
WEIGHT = {1: 0.25, 2: 0.5, 3: 1.0}


def layer_rc(env_path=os.path.join(HERE, 'standard25.env')):
    """Each layer's resistance and capacitance, read from the settings file."""
    vals = {}
    for line in open(env_path):
        if '=' in line and not line.startswith('#'):
            k, v = line.rstrip('\n').split('=', 1)
            vals[k] = v
    return ([float(x) for x in vals['PD39ROUTE_LAYER_R'].split(',')],
            [float(x) for x in vals['PD39ROUTE_LAYER_C'].split(',')])


def liberty(path):
    """({cell: {output pin: kOhm}}, {cell: {input pin: fF}}) -- drive resistance from the delay tables' slope against
    load (ns per fF x 1000 = kOhm; NanGate45: time 1 ns, capacitance 1 fF), input pin capacitance."""
    acc, caps = {}, {}
    cell = pin = table = direction = None
    idx2, rows = None, []
    for line in open(path):
        s = line.strip()
        m = re.match(r'cell \((\w+)\)', s)
        if m:
            cell, pin = m.group(1), None
            continue
        m = re.match(r'pin \((\w+)\)', s)
        if m:
            pin, direction = m.group(1), None
            continue
        m = re.match(r'direction\s*:\s*(\w+)', s)
        if m:
            direction = m.group(1)
            continue
        m = re.match(r'capacitance\s*:\s*([\d.eE+-]+)', s)
        if m and cell and pin and direction == 'input':
            caps.setdefault(cell, {})[pin] = float(m.group(1))
            continue
        m = re.match(r'(cell_rise|cell_fall)\s*\(', s)
        if m:
            table, idx2, rows = m.group(1), None, []
            continue
        if table:
            if s.startswith('index_2'):
                idx2 = [float(v) for v in re.search(r'"([^"]*)"', s).group(1).split(',')]
            elif s.startswith('values') or s.startswith('"'):
                for q in re.findall(r'"([^"]*)"', s):
                    rows.append([float(v) for v in q.split(',')])
            if s.endswith('}'):
                if idx2 and rows and len(rows[len(rows) // 2]) == len(idx2) and idx2[-1] > idx2[0]:
                    r = rows[len(rows) // 2]
                    acc.setdefault((cell, pin), []).append(1000.0 * (r[-1] - r[0]) / (idx2[-1] - idx2[0]))
                table = None
    drive = {}
    for (c, p), v in acc.items():
        drive.setdefault(c, {})[p] = sum(v) / len(v)
    return drive, caps


def components(def_path):
    """{instance: cell} from the DEF's COMPONENTS."""
    comp, on = {}, False
    for line in open(def_path, errors='replace'):
        if line.startswith('COMPONENTS'):
            on = True
        elif line.startswith('END COMPONENTS'):
            break
        elif on and line.lstrip().startswith('- '):  # Part 277: OpenROAD's write_def indents these lines
            a = line.split()
            comp[a[1].replace('\\', '')] = a[2]
    return comp


def net_blocks(net_path):
    """Yield (net index, [its pin lines, stripped]) in the .net's order."""
    i, pins = -1, None
    for line in open(net_path):
        s = line.strip()
        if s == '(':
            i += 1
            pins = []
        elif s == ')':
            if pins is not None:
                yield i, pins
            pins = None
        elif pins is not None and ',' in s and '[' in s:
            pins.append(s)


def first_access(text):
    """The match of a pin's first access point, (layer, x, y), or None."""
    return re.search(r'\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)', text)


def nets(net_path):
    """Yield (net index, [(pin name, slack, (x, y) of its first access point)]) in the .net's order."""
    for i, lines in net_blocks(net_path):
        pins = []
        for s in lines:
            nm, rest = s.split(',', 1)
            sl = rest.split(',', 1)[0].strip()
            m = first_access(rest)
            if m:
                pins.append((nm.strip().replace('\\', ''), float(sl), (int(m.group(2)), int(m.group(3)))))
        yield i, pins


def nets_layers(net_path):
    """Yield (net index, [layer of each pin's first access point]) in the .net's order (Part 232, gr/tree_depth.py)."""
    for i, lines in net_blocks(net_path):
        found = [first_access(s.split(',', 1)[1]) for s in lines]
        yield i, [int(m.group(1)) for m in found if m]


def classes(slack):
    """The router's classes from per-net slack (TimingLayerModel::classify, reference: the worst)."""
    neg = [v for v in slack.values() if v < 0]
    if not neg:
        return {}
    worst = min(neg)
    out = {}
    for i, v in slack.items():
        if v < 0:
            r = min(1.0, v / worst)
            c = 3 if r >= 0.7 else 2 if r >= 0.4 else 1 if r >= 0.1 else 0
            if c:
                out[i] = c
    return out


def read_grad(path, q=0.99, floor=0.01, ref_min=0.0):
    """Part 253: grad_arcs.py's file ('<net index> <G> <g per sink>' lines, hash-sign comments) -> ({net: weight}, {net:
    [share per sink]}): weight G / ref capped at 1, ref the q-quantile of the listed G; nets below floor dropped; a
    sink's share g_s / G (summing to 1)."""
    G, gs = {}, {}
    for line in open(path):
        if line[0] != '#' and line.strip():
            a = line.split()
            G[int(a[0])] = float(a[1])
            gs[int(a[0])] = [float(x) for x in a[2:]]
    import grad_arcs  # the weight rule, in one place
    ids = sorted(G)
    nw, _ = grad_arcs.net_weights([G[i] for i in ids], [gs[i] for i in ids], q, floor, ref_min)
    return {ids[k]: v[0] for k, v in nw.items()}, {ids[k]: v[1] for k, v in nw.items()}


def read_mult(path):
    """power_mult.py's file: '<net index> <multiplier>' per line, hash-sign comments."""
    m = {}
    for line in open(path):
        if line[0] != '#' and line.strip():
            a = line.split()
            m[int(a[0])] = float(a[1])
    return m


def read_file_slack(slack_file):
    """{net index: slack} from the slack file ('none': empty)."""
    file_slack = {}
    if slack_file != 'none':
        for line in open(slack_file):
            if line[0] != '#' and line.strip():
                a = line.split()
                file_slack[int(a[0])] = float(a[1])
    return file_slack


def net_slacks(allnets, file_slack, slack_file, mode):
    """The slack each net is classed by: the file's (mode replace) or the lower of the .net's and the file's (min)."""
    if slack_file == 'none' or mode == 'min':
        slack = {i: min(p[1] for p in pins) for i, pins in allnets.items() if pins}
        for i, v in file_slack.items():
            if i in slack and v < slack[i]:
                slack[i] = v
        return slack
    if mode == 'replace':
        return file_slack
    raise ValueError('mode must be replace or min')


def gcell_microns(cap_path):
    """The GCell width in microns, from the third line of the .cap (DEF units 2000 per micron)."""
    with open(cap_path) as f:
        f.readline()
        f.readline()
        return float(f.readline().split()[0]) / 2000.0


def net_electrics(sel, allnets, drive, caps, comp, um, cmean):
    """Per selected net: the driver's resistance (None if the library lacks it), the capacitance below the wire and the
    sink capacitances."""
    rdrv, cdown, sinkcap = {}, {}, {}
    for i in sel:
        pins = allnets.get(i)
        if not pins:
            continue
        inst, _, p = pins[0][0].rpartition('/')
        rdrv[i] = drive.get(comp.get(inst), {}).get(p)
        cs = 0.0
        sinkcap[i] = []
        for nm, _, _ in pins[1:]:
            inst, _, p = nm.rpartition('/')
            c = caps.get(comp.get(inst), {}).get(p, 1.5)
            cs += c
            sinkcap[i].append(c)
        xs = [q[2][0] for q in pins]
        ys = [q[2][1] for q in pins]
        hp = (max(xs) - min(xs) + max(ys) - min(ys)) * um
        cdown[i] = cs * (1.0 if len(pins) == 2 else 0.5) + hp * cmean / 2.0
    return rdrv, cdown, sinkcap


def write_rows(out, K, kp, slack_file, mode, grad, gq, gfloor, gref, gw, pmult, cls, rdrv, cdown, rmed, R, C):
    """Writes OUT: a header line, then one '<net index> <row>' line per classed net."""
    cmax = max(C)
    with open(out, 'w') as f:
        f.write(f'# elmore_rows.py: K {K}, kp {kp}, slack {slack_file} ({mode}); {len(cdown)} classed nets'
                + (f'; weights from {grad} (q {gq}, floor {gfloor}, ref at least {gref:g}): {len(gw)} weighted'
                   if gw is not None else '')
                + (f'; power term per net ({sum(1 for i in cdown if i in pmult)} listed)' if pmult is not None else '') + '\n')
        for i in sorted(cdown):
            rd = rdrv[i] if rdrv[i] is not None else rmed
            pm = pmult.get(i, 1.0) if pmult is not None else 1.0
            wt = WEIGHT[cls[i]] if gw is None else gw.get(i, 0.0)
            row = [K * wt * (rd * C[ln] + R[ln] * cdown[i]) + pm * kp * C[ln] / cmax for ln in range(len(R))]
            f.write(f'{i} ' + ' '.join(f'{v:.6g}' for v in row) + '\n')


def sink_criticality(pins, gcrit_i):
    """Each sink's share of the net's criticality: the gradient's when it has one for every sink, else by slack."""
    neg = [max(0.0, -p[1]) for p in pins[1:]]
    tot = sum(neg)
    crit = [v / tot for v in neg] if tot > 0 else [1.0 / len(neg)] * len(neg)
    if gcrit_i is not None and len(gcrit_i) == len(neg):
        crit = gcrit_i
    return crit


def write_tree(tree, K, kp, slack_file, mode, um, gw, gcrit, cls, allnets, rdrv, cdown, sinkcap, rmed):
    """Writes the --tree file: the header, then one line per weighted net with its sinks' capacitance and criticality."""
    with open(tree, 'w') as f:
        f.write(f'# elmore_rows.py --tree: K {K}, kp {kp}, slack {slack_file} ({mode}); {len(cdown)} classed nets\n')
        f.write(f'tree {um:.9g} {kp:.9g}\n')
        for i in sorted(cdown):
            wt = WEIGHT[cls[i]] if gw is None else gw.get(i, 0.0)
            if wt <= 0:  # Part 253: no gradient -- the row (the power term) alone
                continue
            rd = rdrv[i] if rdrv[i] is not None else rmed
            crit = sink_criticality(allnets[i], gcrit.get(i))
            f.write(f'{i} {K * wt:.9g} {rd:.9g} {len(crit)} ' +
                    ' '.join(f'{k + 1} {sinkcap[i][k]:.9g} {crit[k]:.9g}' for k in range(len(crit))) + '\n')


def build(design_dir, slack_file, mode, out, K, kp, lib=LIBERTY, rc=None, tree=None, pmult=None, grad=None,
          gq=0.99, gfloor=0.01, gref=0.0):
    """Write OUT (one '<net index> <row>' line per classed net), and TREE when given; return a one-line summary."""
    d = design_dir.rstrip('/')
    name = os.path.basename(d)
    R, C = rc or layer_rc()
    allnets = dict(nets(os.path.join(d, name + '.net')))
    slack = net_slacks(allnets, read_file_slack(slack_file), slack_file, mode)
    cls = classes(slack)
    gw, gcrit = None, {}
    if grad is not None:  # Part 253: the weights and sink shares from the arc gradient (grad_arcs.py --out)
        gw, gcrit = read_grad(grad, gq, gfloor, gref)
    sel = sorted(set(cls) | set(gw or {}))
    drive, caps = liberty(lib)
    comp = components(os.path.join(d, name + '.def'))
    um = gcell_microns(os.path.join(d, name + '.cap'))
    rdrv, cdown, sinkcap = net_electrics(sel, allnets, drive, caps, comp, um, statistics.mean(C[1:]))
    known = [v for v in rdrv.values() if v is not None]
    rmed = statistics.median(known) if known else 2.0
    write_rows(out, K, kp, slack_file, mode, grad, gq, gfloor, gref, gw, pmult, cls, rdrv, cdown, rmed, R, C)
    if tree:
        write_tree(tree, K, kp, slack_file, mode, um, gw, gcrit, cls, allnets, rdrv, cdown, sinkcap, rmed)
    return (f'{len(cdown)} classed nets (1/2/3: ' + '/'.join(str(sum(1 for c in cls.values() if c == k)) for k in (1, 2, 3))
            + f'), {sum(1 for v in rdrv.values() if v is None)} without a library driver (median {rmed:.3f} kOhm used)'
            + (f'; {len(gw)} weighted by the arc gradient, {len(cdown) - len(gw)} power term only' if gw is not None else ''))


def selftest():
    """A hand-made 3-layer design: two nets, one critical (class 3) with a known driver and sink, one with positive
    slack (unlisted); the row matches the formula by hand."""
    import tempfile
    t = tempfile.mkdtemp()
    d = os.path.join(t, 'tiny')
    os.makedirs(d)
    lib = os.path.join(t, 'tiny.lib')
    open(lib, 'w').write('cell (BUF) {\n pin (A) {\n  direction : input;\n  capacitance : 2.0;\n }\n'
                         ' pin (Z) {\n  direction : output;\n  timing () {\n   cell_rise (t) {\n'
                         '    index_1 ("0.1, 0.2, 0.3");\n    index_2 ("0, 10");\n'
                         '    values ("0.01, 0.03", \\\n     "0.02, 0.05", \\\n     "0.03, 0.07");\n   }\n  }\n }\n}\n')
    # Part 277: u2 written the way OpenROAD's write_def does (indented); the sink's capacitance and the rows depend on it
    open(os.path.join(d, 'tiny.def'), 'w').write('COMPONENTS 2 ;\n- u1 BUF ;\n    - u2 BUF + PLACED ( 0 0 ) N ;\nEND COMPONENTS\n')
    open(os.path.join(d, 'tiny.cap'), 'w').write('3 4 4\n0.5 4 5 5 5 -1 -10 100 0.000001\n4200 4200 4200\n4200 4200 4200\n')
    open(os.path.join(d, 'tiny.net'), 'w').write(
        'a\n(\nu1/Z, -2e-10, [(0, 0, 0)]\nu2/A, -2e-10, [(0, 3, 1)]\n)\nb\n(\nu2/Z, 1e-10, [(0, 1, 1)]\nu1/A, 1e-10, [(0, 2, 1)]\n)\n')
    out = os.path.join(t, 'tiny.rows')
    R, C = [3.0, 2.0, 1.0], [0.1, 0.2, 0.05]
    build(d, 'none', 'min', out, 10.0, 1.0, lib, (R, C))
    rows = [ln.split() for ln in open(out) if not ln.startswith('#')]
    rd = 1000.0 * (0.05 - 0.02) / 10.0           # the middle row's slope: 3 kOhm
    cdown = 2.0 * 1.0 + (3 + 1) * 2.1 * statistics.mean(C[1:]) / 2.0
    want = [10.0 * 1.0 * (rd * C[ln] + R[ln] * cdown) + 1.0 * C[ln] / 0.2 for ln in range(3)]
    ok = len(rows) == 1 and rows[0][0] == '0' and all(abs(float(rows[0][1 + ln]) - want[ln]) < 1e-3 * want[ln] for ln in range(3))
    ok &= classes({0: -1.0, 1: -0.5, 2: -0.2, 3: -0.05, 4: 0.3}) == {0: 3, 1: 2, 2: 1}
    # --tree: the same net, its one sink (pin 1) with the whole criticality; a second sink with no negative slack
    # gets none, and a net whose sinks have none splits it equally
    tr = os.path.join(t, 'tiny.tree')
    build(d, 'none', 'min', out, 10.0, 1.0, lib, (R, C), tr)
    lines = [ln.split() for ln in open(tr) if not ln.startswith('#')]
    ok &= lines[0] == ['tree', f'{2.1:.9g}', '1'] and len(lines) == 2
    ok &= lines[1][:4] == ['0', '10', f'{rd:.9g}', '1'] and lines[1][4:] == ['1', '2', '1']
    open(os.path.join(d, 'tiny.net'), 'w').write(
        'a\n(\nu1/Z, -2e-10, [(0, 0, 0)]\nu2/A, -2e-10, [(0, 3, 1)]\nu1/A, 1e-10, [(0, 1, 1)]\n)\n'
        'b\n(\nu2/Z, -1e-10, [(0, 1, 1)]\nu1/A, 0, [(0, 2, 1)]\nu2/A, 1e-10, [(0, 2, 2)]\n)\n')
    build(d, 'none', 'min', out, 10.0, 1.0, lib, (R, C), tr)
    lines = [ln.split() for ln in open(tr) if not ln.startswith('#')]
    ok &= len(lines) == 3 and lines[1][3:] == ['2', '1', '2', '1', '2', '2', '0']
    ok &= lines[2][3:] == ['2', '1', '2', '0.5', '2', '2', '0.5']
    # --power-mult (Part 250): net 0's power part times its multiplier (2.5), the timing part unchanged; an unlisted net
    # keeps 1, and a multiplier of 0 drops the power part
    open(os.path.join(d, 'tiny.net'), 'w').write(
        'a\n(\nu1/Z, -2e-10, [(0, 0, 0)]\nu2/A, -2e-10, [(0, 3, 1)]\n)\nb\n(\nu2/Z, 1e-10, [(0, 1, 1)]\nu1/A, 1e-10, [(0, 2, 1)]\n)\n')
    for mfile, pm in (('0 2.5\n', 2.5), ('# none\n1 3\n', 1.0), ('0 0\n', 0.0)):
        mf = os.path.join(t, 'tiny.mult')
        open(mf, 'w').write(mfile)
        build(d, 'none', 'min', out, 10.0, 1.0, lib, (R, C), pmult=read_mult(mf))
        got = [ln.split() for ln in open(out) if not ln.startswith('#')]
        wantm = [10.0 * 1.0 * (rd * C[ln] + R[ln] * cdown) + pm * 1.0 * C[ln] / 0.2 for ln in range(3)]
        okm = len(got) == 1 and all(abs(float(got[0][1 + ln]) - wantm[ln]) < 1e-3 * wantm[ln] for ln in range(3))
        if not okm:
            print('elmore_rows selftest: --power-mult FAIL', mfile.strip(), got, wantm)
        ok &= okm
    # --grad (Part 253): weights from the gradient file -- ref the q-quantile of the listed G (here 4), net 1 (positive
    # slack, unclassed) weighted 1 and listed; net 0 (classed) weighted 1/4 with its own sink share; then net 0 left
    # out of the file: its row is the power term alone and the tree skips it
    gf = os.path.join(t, 'tiny.grad')
    hpb = 1 * 2.1  # net b: pins (1, 1) and (2, 1), one GCell of 2.1 um
    cdb = 2.0 * 1.0 + hpb * statistics.mean(C[1:]) / 2.0
    for gtext, w0 in (('# x\n0 1 1\n1 4 4\n', 0.25), ('1 4 4\n', 0.0)):
        open(gf, 'w').write(gtext)
        build(d, 'none', 'min', out, 10.0, 1.0, lib, (R, C), tr, grad=gf)
        got = {int(ln.split()[0]): [float(x) for x in ln.split()[1:]] for ln in open(out) if not ln.startswith('#')}
        wa = [10.0 * w0 * (rd * C[ln] + R[ln] * cdown) + 1.0 * C[ln] / 0.2 for ln in range(3)]
        wb = [10.0 * 1.0 * (rd * C[ln] + R[ln] * cdb) + 1.0 * C[ln] / 0.2 for ln in range(3)]
        okg = sorted(got) == [0, 1] and all(abs(got[0][ln] - wa[ln]) < 1e-3 * wa[ln] for ln in range(3))
        okg &= all(abs(got[1][ln] - wb[ln]) < 1e-3 * wb[ln] for ln in range(3))
        tl = [ln.split() for ln in open(tr) if not ln.startswith('#')]
        want_t = ([['0', f'{10 * w0:.9g}', f'{rd:.9g}', '1', '1', '2', '1']] if w0 else []) + \
            [['1', '10', f'{rd:.9g}', '1', '1', '2', '1']]
        okg &= tl[1:] == want_t
        if not okg:
            print('elmore_rows selftest: --grad FAIL', gtext.strip(), got, wa, wb, tl)
        ok &= okg
    open(gf, 'w').write('1 4 4\n')  # Part 254: ref at least 8 -- net 1's weight 4 / 8
    build(d, 'none', 'min', out, 10.0, 1.0, lib, (R, C), tr, grad=gf, gref=8.0)
    tl = [ln.split() for ln in open(tr) if not ln.startswith('#')]
    okr = tl[1:] == [['1', '5', f'{rd:.9g}', '1', '1', '2', '1']]
    if not okr:
        print('elmore_rows selftest: --grad-ref-min FAIL', tl)
    ok &= okr
    print('elmore_rows selftest:', 'pass' if ok else f'FAIL {rows} vs {want}')
    return ok


def check_number(p, v, what, lo):
    """Reports through p a K or KP that is not a finite number (above lo when lo is given, else not negative)."""
    try:
        x = float(v)
        if not (x == x and abs(x) != float('inf')) or (lo is not None and not x > lo) or x < 0:
            raise ValueError
    except ValueError:
        p.add(f"{what} must be a number {'> 0' if lo is not None else '>= 0'} (got '{v}')")


def check_fraction(p, opts, o, lo, hi):
    """Reports through p a --grad-q / --grad-floor that is not a number in (lo, hi], and a missing --grad."""
    try:
        x = float(opts[o])
        if not (lo < x <= hi) and not (o == '--grad-floor' and x == 0):
            raise ValueError
    except ValueError:
        p.add(f"{o} must be a number in (0, 1] (got '{opts[o]}')")
    if '--grad' not in opts:
        p.add(f'{o} needs --grad')


def check_grad_options(p, opts):
    """Checks the --grad family of options."""
    if '--grad' in opts:
        p.need_file(opts['--grad'], '--grad FILE')
    for o, lo, hi in (('--grad-q', 0.0, 1.0), ('--grad-floor', 0.0, 1.0)):
        if o in opts:
            check_fraction(p, opts, o, lo, hi)
    if '--grad-ref-min' in opts:  # Part 254
        try:
            x = float(opts['--grad-ref-min'])
            if not (x >= 0 and x != float('inf')):
                raise ValueError
        except ValueError:
            p.add(f"--grad-ref-min must be a number >= 0 (got '{opts['--grad-ref-min']}')")
        if '--grad' not in opts:
            p.add('--grad-ref-min needs --grad')


def check_arguments(p, opts, a):
    """Checks the positional arguments and every option, reporting every problem through p."""
    if len(a) not in (6, 7):
        p.add(f'{len(a)} arguments given; 6 or 7 expected')
        return
    d = a[0].rstrip('/')
    if p.need_dir(d, 'DESIGN_DIR'):
        for ext in ('.def', '.net', '.cap'):
            p.need_file(os.path.join(d, os.path.basename(d) + ext), f"the design's {ext} file")
    if a[1] != 'none':
        p.need_file(a[1], 'SLACK_FILE')
    if a[2] not in ('replace', 'min'):
        p.add(f"MODE must be replace or min (got '{a[2]}')")
    p.need_output(a[3], 'OUT.rows')
    for v, what, lo in ((a[4], 'K', 0.0), (a[5], 'KP', None)):
        check_number(p, v, what, lo)
    p.need_file(a[6] if len(a) > 6 else LIBERTY, 'LIBERTY')
    p.need_file(os.path.join(HERE, 'standard25.env'), 'standard25.env (the layer R and C)')
    if '--tree' in opts:
        p.need_output(opts['--tree'], '--tree OUT.tree')
    if '--power-mult' in opts:
        p.need_file(opts['--power-mult'], '--power-mult FILE')
    check_grad_options(p, opts)


def main():
    """Checks every argument and input first (Part 216), then writes the rows and prints the summary."""
    if '--selftest' in sys.argv:
        sys.exit(0 if selftest() else 1)
    # Part 216 (the user, 2026-11-24): every argument and input checked first, every problem reported
    import flowcheck
    opts, a, p = flowcheck.parse_options(sys.argv[1:], {'--tree': 'path', '--power-mult': 'path', '--grad': 'path',
                                                        '--grad-q': 'value', '--grad-floor': 'value',
                                                        '--grad-ref-min': 'value'}, None,
                                         'elmore_rows.py')
    check_arguments(p, opts, a)
    p.stop_if_any('usage:\n  python3 gr/elmore_rows.py DESIGN_DIR SLACK_FILE|none MODE OUT.rows K KP [LIBERTY] '
                  '[--tree OUT.tree] [--power-mult FILE] [--grad FILE [--grad-q Q] [--grad-floor F] [--grad-ref-min R]]'
                  '  |  --selftest')
    print(build(a[0], a[1], a[2], a[3], float(a[4]), float(a[5]), a[6] if len(a) > 6 else LIBERTY,
                tree=opts.get('--tree'), pmult=read_mult(opts['--power-mult']) if '--power-mult' in opts else None,
                grad=opts.get('--grad'), gq=float(opts.get('--grad-q', 0.99)), gfloor=float(opts.get('--grad-floor', 0.01)),
                gref=float(opts.get('--grad-ref-min', 0.0))))


if __name__ == '__main__':
    main()
