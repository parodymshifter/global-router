"""hotspot_cg_output.py -- the output half of gr/hotspot_cg.py: the route reader helpers, the layer rebalancing and the
writer of a whole-route solution as a legal 3D route file.

Split out of hotspot_cg.py (HISTORY_COST_SWEEP.md Part 286); its methods are mixed into class Hotspot."""

import os
import sys
import time
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hotspot_mix as hm



def pins_of(gr_path, g, want):
    """{net: {pin tile: set of layers (0-based)}} for the nets in `want`."""
    out = {}
    f = open(gr_path)
    n = 0
    for line in f:
        if line.startswith('num net'):
            n = int(line.split()[-1])
            break
    for _ in range(n):
        a = f.readline().split()
        name, npins = a[0], int(a[2])
        if name in want:
            tiles = defaultdict(set)
            for _ in range(npins):
                p = f.readline().split()
                tiles[((int(float(p[0])) - g['llx']) // g['tw'], (int(float(p[1])) - g['lly']) // g['th'])].add(int(p[2]) - 1)
            out[name] = dict(tiles)
        else:
            for _ in range(npins):
                f.readline()
    return out


def net_block(g, header, wire, pintiles):
    """A net's solution block from its 3D wire edges: the wire, then at every tile one via stack over the layers its
    wire and pins touch there."""
    def X(c):
        """The x coordinate of a tile column."""
        return g['llx'] + c * g['tw']
    def Y(r):
        """The y coordinate of a tile row."""
        return g['lly'] + r * g['th']
    lines = [header]
    at = defaultdict(set)
    for (x, y), ls in pintiles.items():
        at[(x, y)].update(ls)
    for d, x, y, ln in sorted(set(wire)):
        q = (x + 1, y) if d == 0 else (x, y + 1)
        at[(x, y)].add(ln)
        at[q].add(ln)
        lines.append(f'({X(x)},{Y(y)},{ln + 1})-({X(q[0])},{Y(q[1])},{ln + 1})')
    for (x, y), ls in sorted(at.items()):
        for ln in range(min(ls), max(ls)):
            lines.append(f'({X(x)},{Y(y)},{ln + 1})-({X(x)},{Y(y)},{ln + 2})')
    return '\n'.join(lines) + '\n!\n'


def layer_usage(g, route):
    """The use of every 3D edge by a route file's wire."""
    use3 = defaultdict(int)
    for name, _, segs in hm.nets_of(route):
        w = g['width'].get(name, 1)
        for e in hm.edges_of(g, segs):
            use3[e] += w + g['spacing'][e[3]]
    return use3


def total_overflow(g, use3):
    """The units above capacity over every 3D edge."""
    return sum(u - hm.cap_of(g, e) for e, u in use3.items() if u > hm.cap_of(g, e))


def movable_wire(g, use3, room, route):
    """The over-capacity edges that have room on another layer: {edge: the nets with wire on it}."""
    want = {}
    for e, u in use3.items():
        if u > hm.cap_of(g, e) and any(room(e[:3] + (ln,)) > 0 for ln in range(g['nl']) if ln != e[3]):
            want[e] = []
    if want:
        for name, _, segs in hm.nets_of(route):
            for e in want.keys() & set(hm.edges_of(g, segs)):
                want[e].append(name)
    return want


def layer_moves(g, use3, route):
    """Moves wire off over-capacity layers while another layer of the edge has room, keeping use3 up to date:
    {net: [(edge, the edge it moves to)]}."""
    def room(e):
        """The free capacity of an edge."""
        return hm.cap_of(g, e) - use3.get(e, 0)
    nl, sp = g['nl'], g['spacing']
    want = movable_wire(g, use3, room, route)
    moves = defaultdict(list)
    for e in sorted(want):
        for name in want[e]:
            if room(e) >= 0:
                break
            w = g['width'].get(name, 1)
            to = max((e[:3] + (ln,) for ln in range(nl) if ln != e[3]), key=room)
            if room(to) < w + sp[to[3]]:
                break
            use3[e] -= w + sp[e[3]]
            use3[to] += w + sp[to[3]]
            moves[name].append((e, to))
    return moves


def rebalance(g, gr_path, src, dst):
    """Layer rebalancing of a route file: where a layer of a 2D edge is over capacity and another layer of the same
    edge has room for a net, one net's wire on that edge moves to the layer with room (its vias rebuilt as in
    net_block). Vias have no capacity in ISPD 2008, so every move takes that net's units off the overflow. Needed
    after --out: re-wiring opens room on upper layers of edges whose bottom layer the base left over capacity
    (bigblue4: 12 edges, 24 units)."""
    t0 = time.time()
    use3 = layer_usage(g, src)
    before = total_overflow(g, use3)
    moves = layer_moves(g, use3, src)
    pins = pins_of(gr_path, g, moves) if moves else {}
    with open(dst, 'w') as f:
        for name, block, segs in hm.nets_of(src):
            if name not in moves:
                f.write(block)
                continue
            wire = set(hm.edges_of(g, segs))
            for e, to in moves[name]:
                wire.discard(e)
                wire.add(to)
            f.write(net_block(g, block.split('\n', 1)[0], wire, pins.get(name, {})))
    print(f'layer rebalancing: {sum(len(v) for v in moves.values())} wire edges of {len(moves)} nets moved to a layer with '
          f'room; predicted 3D overflow {before} -> {total_overflow(g, use3)}; wrote {dst} ({time.time() - t0:.0f} s)', flush=True)


def straight_runs(es):
    """The maximal straight runs of an edge list (edges of one direction that follow each other)."""
    seen = set(es)
    runs = []
    for e in es:
        d, x, y = e
        if ((d, x - 1, y) if d == 0 else (d, x, y - 1)) in seen:
            continue
        run = [e]
        while True:
            x, y = (x + 1, y) if d == 0 else (x, y + 1)
            if (d, x, y) not in seen:
                break
            run.append((d, x, y))
        runs.append(run)
    return runs

class Output:
    """Writes the chosen whole-route solution; the state it reads is Hotspot's."""

    def write_alt(self):
        """Part 210 (gr/hotspot_flow.py): the best whole-route rounding other than the base, written whatever its overflow."""
        # Part 210 (gr/hotspot_flow.py): the best whole-route rounding other than the base, written whatever its
        # overflow -- a start for the router's late stages (newblue1: a rounding at 68 against a base of 22 let them
        # reach 0)
        if self.alt:
            o, ch = min(self.alt, key=lambda t: t[0])
            print(f'--alt-out: the best start other than the base ({o}; base {self.model0})', flush=True)
            self.write_route(ch, o, sys.argv[sys.argv.index('--alt-out') + 1])
        else:
            print('--alt-out: no start other than the base; no file written', flush=True)

    def write_best(self):
        """The best whole-route solution as a route file (--force-out writes the best start that is not the base)."""
        out = sys.argv[sys.argv.index('--out') + 1]
        if '--force-out' in sys.argv and self.best_of >= self.model0 and self.alt:
            # Part 210: write the best start that is not the base even though it is worse -- a whole-route rounding of
            # the solved mix, for the router's region stage to negotiate from (PD3ROUTE_LA_FROM)
            self.best_of, self.best = min(self.alt, key=lambda t: t[0])
            print(f'--force-out: writing the best start other than the base ({self.best_of}; base {self.model0})', flush=True)
        elif self.best_of >= self.model0:
            print(f'--out: no whole-route solution below the base ({self.best_of} against {self.model0}); no file written', flush=True)
            return True
        self.write_route(self.best, self.best_of, out)
        return False

    def write_route(self, choice, model_of, out):
        """The whole-route solution `choice` as a legal 3D route file. A changed net keeps its base wire outside the
        window on its layers; its new inside wire goes, one straight run at a time, on the layer of that direction with
        the most room along the whole run (per edge where no single layer has room); all its vias are dropped and
        rebuilt -- at every tile of the net one stack over the layers its wire and pins touch there. Vias have no
        capacity in ISPD 2008, so this adds no overflow; it is not a via-minimal assignment (the wirelength it scores
        is an upper limit). The 3D usage is restored after, so a second file can be written from the same state."""
        undo = []
        changed = sorted(n for n in self.nets if choice.get(n, 0) != 0)
        self.remove_inside_wire(changed, undo)
        new3, lost = self.rewire(changed, choice, undo)
        g = self.g
        of_new = sum(u - hm.cap_of(g, e) for e, u in self.use3.items() if u > hm.cap_of(g, e))
        print(f'{os.path.basename(out)}: {len(changed)} nets changed; predicted 3D overflow {of_new} (the 2D model '
              f'{model_of}; base {self.of3}); {lost} edges placed on a layer without room for a whole net', flush=True)
        raw = out + '.raw'
        with open(raw, 'w') as f:
            for name, block, _ in hm.nets_of(self.base):
                if name not in new3:
                    f.write(block)
                else:
                    f.write(net_block(g, block.split('\n', 1)[0], new3[name], self.pins.get(name, {})))
        rebalance(g, self.gr, raw, out)
        os.remove(raw)
        for e, v in undo:
            self.use3[e] -= v
        print(f'wrote {out} ({time.time() - self.t0:.0f} s)', flush=True)

    def add_use(self, undo, e, v):
        """Adds v to the 3D usage of an edge and records it, so write_route can restore the usage."""
        self.use3[e] = self.use3.get(e, 0) + v
        undo.append((e, v))

    def remove_inside_wire(self, changed, undo):
        """Takes the changed nets' old inside wire out of the 3D usage."""
        for n in changed:
            w = self.unit[n] - self.sp[0]
            for e in self.base3[n]:
                if self.inside(e[:3]):
                    self.add_use(undo, e, -(w + self.sp[e[3]]))

    def rewire(self, changed, choice, undo):
        """The new 3D wire of each changed net: its wire outside the window plus its new inside runs placed on layers.
        Returns ({net: wire edges}, edges placed on a layer without room for a whole net)."""
        g = self.g
        hlay = [ln for ln in range(self.nl) if g['hcap'][ln] > 0]
        vlay = [ln for ln in range(self.nl) if g['vcap'][ln] > 0]
        new3 = {}
        lost = 0
        for n in changed:
            wire = [e for e in self.base3[n] if not self.inside(e[:3])]
            for run in straight_runs(sorted(self.cols[n][choice[n]][0])):
                lost += self.place_run(run, self.unit[n], hlay if run[0][0] == 0 else vlay, wire, undo)
            new3[n] = wire
        return new3, lost

    def place_run(self, run, a, lays, wire, undo):
        """Puts a straight run on the layer with the most room along it (per edge where none has room for width a);
        appends the 3D edges to wire and returns the edges that found no layer with room."""
        g = self.g
        slack = {ln: min(hm.cap_of(g, e + (ln,)) - self.use3.get(e + (ln,), 0) for e in run) for ln in lays}
        ln = max(lays, key=lambda l_: slack[l_])
        if slack[ln] >= a:
            for e in run:
                self.add_use(undo, e + (ln,), a)
                wire.append(e + (ln,))
            return 0
        lost = 0
        for e in run:
            ln = max(lays, key=lambda l_: hm.cap_of(g, e + (l_,)) - self.use3.get(e + (l_,), 0))
            if hm.cap_of(g, e + (ln,)) - self.use3.get(e + (ln,), 0) < a:
                lost += 1
            self.add_use(undo, e + (ln,), a)
            wire.append(e + (ln,))
        return lost

