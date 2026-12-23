#!/usr/bin/env python3
"""tree_depth.py -- how far a route's critical sinks sit from their shortest possible path (HISTORY_COST_SWEEP.md Part 232,
item 1's first measurement). Standard library only.

  python3 gr/tree_depth.py ROUTE DESIGN_DIR SLACK_FILE|none MODE [--top N] [--list OUT.tsv]  |  --selftest

A shallow-light Steiner tree (SALT; `recaps/unexplored-2026-11-26.md` idea 4) can shorten a net's path from its
driver to a sink only down to their Manhattan distance. So before building it, measure the room: for every net the
Elmore stage classes (the same classes as `elmore_rows.py`: SLACK_FILE and MODE as there), the route's path length from
the driver's GCell to each sink's GCell, along the route's own wire projected to 2D (vias join layers at one GCell), against
the Manhattan distance between them. Each sink is weighed by its criticality, as in `elmore_rows.py --tree`: its share
of the net's negative input pin slack (equal shares when none is negative).

Reports, over the classed nets (and over the N most critical with --top N): the criticality-weighted detour
sum(crit x (path - manhattan)) / sum(crit x manhattan), its distribution per net, and the share of nets with no detour
at all. A small detour means topology has little to give on these routes; layer choice already holds the rest.
Coordinates: the route's points are DEF units; a GCell is floor(x / gcell size), the size from the .cap's third line
(the convention `elmore_rows.py` reads; checked on blind ariane: route 497700 548100 -> GCell (118, 130), the .net's).
"""
import os
import sys
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import elmore_rows


def net_segments(path, want, read):
    """{net name: [read(the words of a segment line)]} for the nets of a route file named in `want`."""
    out, name, segs = {}, None, None
    with open(path) as f:
        for line in f:
            s = line.strip()
            if s == '(':
                segs = [] if name in want else None
            elif s == ')':
                out[name] = segs
                name, segs = None, None
            elif s and name is None:
                name = s
            elif segs is not None and s:
                segs.append(read(s.split()))
    return {n: v for n, v in out.items() if v is not None}


def route_nets(path, want):
    """{net name: [(x1, y1, x2, y2)]} in DEF units for the nets named in `want` (2D projection; vias give x1 == x2, y1 == y2)."""
    return net_segments(path, want, lambda a: (int(a[0]), int(a[1]), int(a[3]), int(a[4])))


def unit_steps(a, b):
    """The steps (tile, next tile) of the straight run from tile a to tile b."""
    dx = (b[0] > a[0]) - (b[0] < a[0])
    dy = (b[1] > a[1]) - (b[1] < a[1])
    p = a
    while p != b:
        q = p[0] + dx, p[1] + dy
        yield p, q
        p = q


def graph(segs, g):
    """Adjacency over GCells from the route's segments (each planar segment is a straight run of GCells)."""
    adj = {}
    for x1, y1, x2, y2 in segs:
        a, b = (x1 // g, y1 // g), (x2 // g, y2 // g)
        adj.setdefault(a, set())
        adj.setdefault(b, set())
        if a[0] != b[0] and a[1] != b[1]:
            raise ValueError(f'diagonal segment {x1} {y1} {x2} {y2}')
        for p, q in unit_steps(a, b):
            adj.setdefault(p, set()).add(q)
            adj.setdefault(q, set()).add(p)
    return adj


def dists(adj, src):
    """Every node's distance from src, in steps."""
    d = {src: 0}
    dq = deque([src])
    while dq:
        p = dq.popleft()
        for q in adj.get(p, ()):
            if q not in d:
                d[q] = d[p] + 1
                dq.append(q)
    return d


def design_file(design_dir, ext):
    """The path of the design's file with this extension."""
    d = design_dir.rstrip('/')
    return os.path.join(d, os.path.basename(d) + ext)


def gcell_size(design_dir):
    """The GCell's size in DEF units, from the .cap's third line."""
    with open(design_file(design_dir, '.cap')) as f:
        f.readline()
        f.readline()
        return int(float(f.readline().split()[0]))


def net_names(path):
    """The names of a .net file's nets in its order; a name is the line before "("."""
    names, prev = [], None
    with open(path) as f:
        for line in f:
            s = line.strip()
            if s == '(':
                names.append(prev)
            elif s:
                prev = s
    return names


def net_slacks(allnets, slack_file, mode):
    """{net index: slack}: the .net's own worst pin slack, the slack file's, or the smaller of both (mode min)."""
    file_slack = {}
    if slack_file != 'none':
        for line in open(slack_file):
            if line[0] != '#' and line.strip():
                a = line.split()
                file_slack[int(a[0])] = float(a[1])
    if slack_file != 'none' and mode != 'min':
        return file_slack
    slack = {i: min(p[1] for p in pins) for i, pins in allnets.items() if pins}
    for i, v in file_slack.items():
        if i in slack and v < slack[i]:
            slack[i] = v
    return slack


def criticality(pins):
    """Each sink's share of the net's negative slack; equal shares when none is negative."""
    neg = [max(0.0, -p[1]) for p in pins[1:]]
    tot = sum(neg)
    return [v / tot for v in neg] if tot > 0 else [1.0 / len(neg)] * len(neg)


def path_lengths(pins, segs, g):
    """A net's criticality-weighted Manhattan and path lengths, its worst sink detour, and its sinks off the route."""
    adj = graph(segs, g)
    src = pins[0][2]
    dd = dists(adj, src) if src in adj else {}
    wpath = wman = worst = 0.0
    missing = 0
    for crit, p in zip(criticality(pins), pins[1:]):
        m = abs(p[2][0] - src[0]) + abs(p[2][1] - src[1])
        if p[2] not in dd:
            missing += 1
            continue
        wpath += crit * dd[p[2]]
        wman += crit * m
        if m > 0:
            worst = max(worst, dd[p[2]] / m - 1)
    return wman, wpath, worst, missing


def measure(route, design_dir, slack_file, mode, top=None, listing=None):
    """Measures the classed nets' trees: one row per net."""
    names = net_names(design_file(design_dir, '.net'))
    allnets = dict(elmore_rows.nets(design_file(design_dir, '.net')))
    slack = net_slacks(allnets, slack_file, mode)
    cls = elmore_rows.classes(slack)
    g = gcell_size(design_dir)
    order = sorted(cls, key=lambda i: slack[i])
    routes = route_nets(route, {names[i] for i in order})
    rows = []
    for i in order:
        pins = allnets[i]
        if len(pins) >= 2 and names[i] in routes:
            rows.append((i, names[i], cls[i], slack[i], len(pins) - 1, *path_lengths(pins, routes[names[i]], g)))
    if listing:
        with open(listing, 'w') as f:
            f.write('index\tnet\tclass\tslack\tsinks\tcrit_manhattan\tcrit_path\tworst_sink_detour\tsinks_off_route\n')
            f.writelines('\t'.join(str(v) for v in r) + '\n' for r in rows)
    return rows


def route_nets3(path, want):
    """{net name: [(x1, y1, l1, x2, y2, l2)]}, DEF units and 0-based layers (metal1 = 0), for the nets in `want`."""
    return net_segments(path, want, lambda a: (int(a[0]), int(a[1]), int(a[2][5:]) - 1, int(a[3]), int(a[4]), int(a[5][5:]) - 1))


def rc_graph(segs, g, um, R, C):
    """The route as a graph over (GCell, layer): {node: [(neighbour, resistance, capacitance)]}."""
    adj = {}

    def link(p, q, r, c):
        """Joins p and q by an edge of resistance r and capacitance c."""
        adj.setdefault(p, []).append((q, r, c))
        adj.setdefault(q, []).append((p, r, c))
    for x1, y1, l1, x2, y2, l2 in segs:
        a, b = (x1 // g, y1 // g), (x2 // g, y2 // g)
        if a == b:
            for ln in range(min(l1, l2), max(l1, l2)):
                link((a[0], a[1], ln), (a[0], a[1], ln + 1), 0.0, 0.0)
            adj.setdefault((a[0], a[1], l1), [])
            continue
        if l1 != l2 or (a[0] != b[0] and a[1] != b[1]):
            raise ValueError(f'bad segment {x1} {y1} {l1} {x2} {y2} {l2}')
        for p, q in unit_steps(a, b):
            link((p[0], p[1], l1), (q[0], q[1], l1), R[l1] * um, C[l1] * um)
    return adj


def pin_node(adj, pt, layer):
    """The graph node of a pin: on its layer, else the lowest at its GCell; None if there is none."""
    if (pt[0], pt[1], layer) in adj:
        return pt[0], pt[1], layer
    return min((n for n in adj if n[0] == pt[0] and n[1] == pt[1]), default=None)


def rooted(adj, root):
    """The tree seen from its root: (each node's parent, the resistance and capacitance of the edge to it, the nodes in
    breadth-first order)."""
    parent, edge, order = {root: None}, {root: (0.0, 0.0)}, [root]
    for p in order:
        for q, r, c in adj[p]:
            if q not in parent:
                parent[q], edge[q] = p, (r, c)
                order.append(q)
    return parent, edge, order


def elmore_net(segs, g, um, R, C, rdrv, drv, sinks):
    """The routed tree's Elmore delay to each sink, split as (driver term R_drv x C_total, wire path term, planar steps on
    the path). segs in DEF units; drv and sinks are ((gx, gy), layer, pin cap fF) -- a sink's cap is placed at its node.
    Planar steps cost R_l x um and C_l x um on their layer; vias cost nothing (the model elmore_rows.py uses)."""
    adj = rc_graph(segs, g, um, R, C)
    root = pin_node(adj, *drv[:2])
    if root is None:
        return None
    parent, edge, order = rooted(adj, root)
    below = {n: 0.0 for n in order}
    sink_nodes = []
    for s in sinks:
        n = pin_node(adj, s[0], s[1])
        sink_nodes.append(n if n in parent else None)
        if n in parent:
            below[n] += s[2]
    for n in reversed(order[1:]):
        below[parent[n]] += below[n] + edge[n][1]
    delay, steps = {root: 0.0}, {root: 0}
    for n in order[1:]:
        r, c = edge[n]
        delay[n] = delay[parent[n]] + r * (c / 2.0 + below[n])
        steps[n] = steps[parent[n]] + (1 if c > 0 else 0)
    drv_term = rdrv * below[root]
    return [(drv_term, delay[n], steps[n]) if n is not None else None for n in sink_nodes]


class Cells:
    """The electrical side of a design's pins, by the cell each belongs to: "instance/pin" names as in the .net."""

    def __init__(self, design_dir, lib=elmore_rows.LIBERTY):
        """Reads the library and the design's components."""
        self.drives, self.caps = elmore_rows.liberty(lib)
        self.comp = elmore_rows.components(design_file(design_dir, '.def'))

    def look_up(self, table, pin, default):
        """The table's value for the pin's cell and pin name, or the default."""
        inst, _, p = pin.rpartition('/')
        return table.get(self.comp.get(inst), {}).get(p, default)

    def cap(self, pin):
        """An input pin's capacitance in fF; 1.5 if the library has none."""
        return self.look_up(self.caps, pin, 1.5)

    def drivers(self, pins):
        """The drive resistance in kOhm of each pin; the median of the known ones where the library has none."""
        found = [self.look_up(self.drives, p, None) for p in pins]
        known = sorted(v for v in found if v is not None)
        median = known[len(known) // 2] if known else 2.0
        return [median if v is None else v for v in found]


def weighted_terms(pins, res):
    """A net's criticality-weighted driver and path terms and the bound (see elmore_split), from elmore_net's result."""
    src = pins[0][2]
    dt = pt = bound = 0.0
    for crit, p, s in zip(criticality(pins), pins[1:], res):
        if s is None:
            continue
        m = abs(p[2][0] - src[0]) + abs(p[2][1] - src[1])
        dt += crit * s[0]
        pt += crit * s[1]
        if s[2] > 0:
            bound += crit * s[1] * max(0.0, 1.0 - m / s[2])
    return dt, pt, bound


def elmore_split(route, design_dir, slack_file, mode, lib=elmore_rows.LIBERTY):
    """Per classed net with 2+ sinks: criticality-weighted driver term, path term, and the path term's share that a
    Manhattan-length path would remove (path x (1 - manhattan / planar steps)) -- an upper bound on what a shallower
    tree could gain from path length alone, before the extra wire it costs."""
    multi = [r for r in measure(route, design_dir, slack_file, mode) if r[4] > 1]
    allnets = dict(elmore_rows.nets(design_file(design_dir, '.net')))
    layers = dict(elmore_rows.nets_layers(design_file(design_dir, '.net')))
    R, C = elmore_rows.layer_rc()
    cells = Cells(design_dir, lib)
    g = gcell_size(design_dir)
    routes = route_nets3(route, {r[1] for r in multi})
    out = []
    for r, rd in zip(multi, cells.drivers([allnets[r[0]][0][0] for r in multi])):
        pins, lay = allnets[r[0]], layers[r[0]]
        sinks = [(q[2], ln, cells.cap(q[0])) for q, ln in zip(pins[1:], lay[1:])]
        res = elmore_net(routes[r[1]], g, g / 2000.0, R, C, rd, (pins[0][2], lay[0]), sinks)
        if res is not None:
            out.append((r, *weighted_terms(pins, res)))
    return out


def summary(rows, label):
    """A summary of the rows, as text."""
    if not rows:
        return f'{label}: no nets'
    man = sum(r[5] for r in rows)
    path = sum(r[6] for r in rows)
    per = sorted((r[6] / r[5] - 1) if r[5] > 0 else 0.0 for r in rows)
    def q(f):
        """The value at a fraction of the sorted list."""
        return per[min(len(per) - 1, int(f * len(per)))]
    zero = sum(1 for v in per if v <= 1e-9)
    off = sum(r[8] for r in rows)
    multi = sum(1 for r in rows if r[4] > 1)
    return (f'{label}: {len(rows)} nets ({multi} with 2+ sinks), crit-weighted detour {path / man - 1 if man else 0:+.1%} '
            f'({path:.0f} vs {man:.0f} GCells); per net median {q(0.5):+.1%}, p90 {q(0.9):+.1%}, p99 {q(0.99):+.1%}; '
            f'no detour {zero / len(rows):.0%}; sinks off the route {off}')


def selftest():
    """The self test: small trees whose depths are known."""
    import tempfile
    ok = True
    # an L from (0,0) to (2,1) plus a branch back toward the source: the sink at (2,1) is 3 steps, Manhattan 3
    adj = graph([(0, 0, 8, 0), (8, 0, 8, 4), (8, 4, 8, 4)], 4)
    ok &= dists(adj, (0, 0)) == {(0, 0): 0, (1, 0): 1, (2, 0): 2, (2, 1): 3}
    # a detour: (0,0) -> (0,2) -> (2,2) -> (2,0); the sink at (2,0) is 6 steps, Manhattan 2
    adj = graph([(0, 0, 0, 8), (0, 8, 8, 8), (8, 8, 8, 0)], 4)
    ok &= dists(adj, (0, 0))[(2, 0)] == 6
    try:
        graph([(0, 0, 4, 4)], 4)
        ok = False
    except ValueError:
        pass
    # end to end on a one-net design: driver (0,0), critical sink (2,0) reached by the detour above, slack -1
    with tempfile.TemporaryDirectory() as t:
        dd = os.path.join(t, 'toy')
        os.makedirs(dd)
        open(os.path.join(dd, 'toy.cap'), 'w').write('1 3 3\n0 0\n4 4 4\n4 4 4\n')
        open(os.path.join(dd, 'toy.net'), 'w').write('n0\n(\nu/Z, -1e-9, [(0, 0, 0)]\nv/A, -1e-9, [(0, 2, 0)]\n)\n')
        rt = os.path.join(t, 'toy.route')
        open(rt, 'w').write('n0\n(\n2 2 metal1 2 2 metal2\n2 2 metal2 2 10 metal2\n2 10 metal3 10 10 metal3\n'
                            '10 10 metal2 10 2 metal2\n)\n')
        rows = measure(rt, dd, 'none', 'min')
        ok &= len(rows) == 1 and rows[0][5] == 2 and rows[0][6] == 6 and abs(rows[0][7] - 2.0) < 1e-9
    # Elmore on a hand-made line: driver at GCell 0, sinks (1 fF each) at 1 and 2, one layer with R = C = 1 per step,
    # R_drv 10: C below the root 4, so the driver term is 40; the sinks' path terms 1 x (0.5 + 3) = 3.5 and
    # 3.5 + 1 x (0.5 + 1) = 5.0 (a mutated formula, e.g. c instead of c / 2, fails this)
    res = elmore_net([(0, 0, 0, 2, 0, 0)], 1, 1.0, [1.0], [1.0], 10.0, ((0, 0), 0),
                     [((1, 0), 0, 1.0), ((2, 0), 0, 1.0)])
    ok &= res == [(40.0, 3.5, 1), (40.0, 5.0, 2)]
    # a via stack joins layers at one GCell at no cost; a sink on another layer is found through it
    res = elmore_net([(0, 0, 0, 0, 0, 1), (0, 0, 1, 1, 0, 1)], 1, 1.0, [1.0, 2.0], [1.0, 1.0], 0.0, ((0, 0), 0),
                     [((1, 0), 1, 0.0)])
    ok &= res == [(0.0, 1.0, 1)]
    print('tree_depth selftest', 'PASS' if ok else 'FAIL')
    return ok


if __name__ == '__main__':
    a = sys.argv[1:]
    if a == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    top = listing = None
    if '--top' in a:
        k = a.index('--top')
        top = int(a[k + 1])
        del a[k:k + 2]
    if '--elmore' in a:
        a.remove('--elmore')
        out = elmore_split(*a)
        for label, sel in (('2+ sinks, all classes', out), ('2+ sinks, class 3', [o for o in out if o[0][2] == 3])):
            dt = sum(o[1] for o in sel)
            pt = sum(o[2] for o in sel)
            bd = sum(o[3] for o in sel)
            print(f'{label}: {len(sel)} nets; crit-weighted delay per net: driver {dt / len(sel):.1f} ps, wire path '
                  f'{pt / len(sel):.1f} ps (path share {pt / (dt + pt):.1%}); path-length bound {bd / (dt + pt):.1%} of '
                  f'the delay' if sel else f'{label}: none')
        big = sorted(out, key=lambda o: -o[3])[:8]
        for o in big:
            print(f'   {o[0][1][:44]} class {o[0][2]} sinks {o[0][4]}: driver {o[1]:.1f} path {o[2]:.1f} bound {o[3]:.1f} ps')
        sys.exit(0)
    if '--list' in a:
        k = a.index('--list')
        listing = a[k + 1]
        del a[k:k + 2]
    if len(a) != 4:
        sys.exit(__doc__)
    route, design_dir, slack_file, mode = a
    rows = measure(route, design_dir, slack_file, mode, top=top, listing=listing)
    print(summary(rows, 'classed'))
    if top:
        print(summary(rows[:top], f'top {top}'))
    for c in (3, 2, 1):
        print(summary([r for r in rows if r[2] == c], f'class {c}'))
