"""layer_swap_wires.py -- a route's wires as runs, findable by net and by GCell edge and layer, for gr/layer_swap_count.py
(HISTORY_COST_SWEEP.md Part 306). Standard library only."""
import collections
import re

ACCESS = re.compile(r'\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)')  # an access point of the .net: layer, x, y


def merged(steps):
    """The maximal runs [lo, hi) of a set of integers."""
    out = []
    for s in sorted(steps):
        if out and out[-1][1] == s:
            out[-1][1] = s + 1
        else:
            out.append([s, s + 1])
    return out


def covered(runs, point):
    """The layers of the runs that touch a GCell."""
    return {z for z, v, c, lo, hi in runs if point[1 - v] == c and lo <= point[v] <= hi}


def net_runs(lines, g):
    """A net's wires as runs (layer, vertical?, fixed coordinate, lo, hi), and {GCell: the layers its vias touch}."""
    steps, vias = collections.defaultdict(set), collections.defaultdict(set)
    for w in lines:
        x1, y1, x2, y2 = (int(w[k]) // g for k in (0, 1, 3, 4))
        z1, z2 = int(w[2][5:]) - 1, int(w[5][5:]) - 1
        if z1 != z2:
            vias[x1, y1].update((z1, z2))
        elif y1 == y2:
            steps[z1, 0, y1].update(range(min(x1, x2), max(x1, x2)))
        else:
            steps[z1, 1, x1].update(range(min(y1, y2), max(y1, y2)))
    return [(z, v, c, lo, hi) for (z, v, c), s in steps.items() for lo, hi in merged(s)], vias


def net_pins(pin_lines, runs, vias):
    """{GCell: the pin layers the route reaches there}: per pin line of the .net, its first access point (layer, x, y)
    that a wire or via of the net touches; and the ends of via stacks that lead to neither a wire nor a pin (kept, so
    that a rewritten net loses nothing)."""
    pins = {}
    for line in pin_lines:
        for m in ACCESS.finditer(line.split(',', 1)[1]):
            z, x, y = (int(v) for v in m.groups())
            if z in covered(runs, (x, y)) or z in vias.get((x, y), ()):
                pins.setdefault((x, y), set()).add(z)
                break
    for point, layers in vias.items():
        used = covered(runs, point) | pins.get(point, set())
        ends = {z for z in (min(layers), max(layers)) if not used or not min(used) <= z <= max(used)}
        if ends:
            pins.setdefault(point, set()).update(ends)
    return pins


class Wires:
    """Every wire of a route as a run, findable by net and by the GCell edge and layer it uses."""

    def __init__(self, coef, um, rc, via_price):
        """An empty set of wires with the cost model's numbers."""
        self.coef, self.um, (self.R, self.C), self.via_price = coef, um, rc, via_price
        self.runs, self.by_net, self.pins = {}, collections.defaultdict(set), {}
        self.at = collections.defaultdict(set)
        self.next = 0
        self.changed = set()  # the nets a swap has moved

    def add(self, net, run):
        """Adds one run of a net."""
        z, v, c, lo, hi = run
        self.runs[self.next] = net, z, v, c, lo, hi
        self.by_net[net].add(self.next)
        for s in range(lo, hi):
            self.at[v, c, s, z].add(self.next)
        self.next += 1

    def remove(self, k):
        """Removes run k."""
        net, z, v, c, lo, hi = self.runs.pop(k)
        self.by_net[net].discard(k)
        for s in range(lo, hi):
            self.at[v, c, s, z].discard(k)

    def rate(self, net, z):
        """The net's modelled score per GCell step on layer z."""
        a, b = self.coef[net]
        return (a * self.C[z] + b * self.R[z]) * self.um

    def total(self):
        """The modelled score of all wire."""
        return sum(self.rate(r[0], r[1]) * (r[5] - r[4]) for r in self.runs.values())

    def steps(self):
        """The wire length in GCell steps."""
        return sum(r[5] - r[4] for r in self.runs.values())

    def layers_at(self, net, point, skip):
        """The layers net touches at a GCell without run `skip`."""
        out = set(self.pins[net].get(point, ()))
        for k in self.by_net[net]:
            _, z, v, c, lo, hi = self.runs[k]
            if k != skip and point[1 - v] == c and lo <= point[v] <= hi:
                out.add(z)
        return out

    def vias_added(self, k, lo, hi, q):
        """The vias added by moving run k's part [lo, hi) to layer q."""
        net, p, v, c, rlo, rhi = self.runs[k]
        n = 0
        for s in range(lo, hi + 1):
            others = self.layers_at(net, (c, s) if v else (s, c), k)
            if (s == lo and rlo < lo) or (s == hi and hi < rhi):
                others.add(p)
            before, after = others | {p}, others | {q}
            n += (max(after) - min(after)) - (max(before) - min(before))
        return n

    def move(self, k, lo, hi, q):
        """Moves run k's part [lo, hi) to layer q; the rest stays."""
        net, p, v, c, rlo, rhi = self.runs[k]
        self.remove(k)
        self.changed.add(net)
        self.add(net, (q, v, c, lo, hi))
        for a, b in ((rlo, lo), (hi, rhi)):
            if a < b:
                self.add(net, (p, v, c, a, b))
