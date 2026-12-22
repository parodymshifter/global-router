#!/usr/bin/env python3
"""hotspot_cg.py -- the ceiling of purpose-made candidate routes around an ISPD 2008 hotspot, by column generation
(HISTORY_COST_SWEEP.md Part 208).

  python3 gr/hotspot_cg.py DESIGN.gr BASE.route[.gz] WORK_PREFIX [--margin 30] [--box 10] [--rounds 15] [--time 600]
                           [--out ROUTE] [--no-dive] [--no-int] [--dive-price] [--dive-frac 0.25]
                           [--spare S[,g]] [--starts K] [--union] [--lns] [--lns-size 4,250,20]
                           [--prices-out FILE [--prices-only]] [--force-out] [--alt-out ROUTE] [--kpe] [--stats]
                           [--only x0,y0,x1,y1]   (only the over-capacity edges in that box; the rest stay)
                           [--dwalk K]   (K seeds of gr/dwalk's random-walk rounding of the split nets, Part 213)
                           [--wl x0,y0,x1,y1]   (wirelength mode, Part 214: the box is the window; overflow may not
                                                 rise, inside wire falls -- for designs at zero overflow)
  python3 gr/hotspot_cg.py --rebalance DESIGN.gr IN.route OUT.route

Part 206 chose among each net's routes in six complete routings and found fractional room only (bigblue4 326 ->
252) and no whole-route mix below the base. This asks what routes made for the purpose could reach, before any
generator is built into the router. In 2D (the flow's layer assignment adds no overflow; every net here takes
width + spacing on every layer alike): the window is the bounding box of the base's over-capacity 2D edges grown by
--margin tiles. A net with wire inside the window keeps its wire outside and may re-wire inside: its pins inside
and the points where its outside wire meets the window must be joined again by wire inside the window. The master
program (HiGHS, interior point with crossover) picks a mix of each net's candidate inside-routes to minimise 2D
overflow; its edge prices (the duals) price a new candidate per net -- the net's parts re-joined by cheapest paths
under those prices, growing from one part to the nearest other (the router's own growth rule), inside the parts'
bounding box grown by --box tiles -- and the loop repeats until no net finds a cheaper route or --rounds is
reached. Every round's optimum is the best fractional mix of the candidates so far: an estimate from above of what
candidates of this kind can reach (the growth rule is a heuristic, so it is not a proof that nothing lower exists).
After the last round: a whole-route (integer) solution by single-net moves from the base and from the mix's
heaviest routes, as Part 206's --local. --out ROUTE writes the better of the two as a legal 3D route file (the
changed nets' inside wire put on layers with room, their vias rebuilt); score it with gr_verify and eval2008.pl.
Standard library only; needs `highs` on the PATH and gr/hotspot_mix.py beside it.
"""

import os
import random
import subprocess
import sys
import time
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hotspot_mix as hm
from hotspot_cg_columns import EPS, Columns, ends
from hotspot_cg_master import Master
from hotspot_cg_output import Output, pins_of, rebalance


class Hotspot(Columns, Master, Output):
    """One run: the base route, its window and nets, the candidate routes and the whole-route searches."""

    def read_options(self):
        """Reads the command line: the three paths, the options with values and the flags."""
        args = [a for a in sys.argv[1:] if not a.startswith('--')]
        if '--dive-frac' in sys.argv:
            args.remove(sys.argv[sys.argv.index('--dive-frac') + 1])
        if '--lns-size' in sys.argv:
            args.remove(sys.argv[sys.argv.index('--lns-size') + 1])
        if '--prices-out' in sys.argv:
            args.remove(sys.argv[sys.argv.index('--prices-out') + 1])
        for k in ('--out', '--alt-out', '--only', '--dwalk', '--wl'):
            if k in sys.argv:
                args.remove(sys.argv[sys.argv.index(k) + 1])
        self.wl = None  # --wl x0,y0,x1,y1 (Part 214): wirelength mode -- this box is the window, overflow may not rise, wire falls
        if '--wl' in sys.argv:
            self.wl = [int(v) for v in sys.argv[sys.argv.index('--wl') + 1].split(',')]
            if len(self.wl) != 4:
                sys.exit('--wl takes x0,y0,x1,y1')
        self.only = None  # --only x0,y0,x1,y1 (Part 213): work on the over-capacity edges inside this box only
        if '--only' in sys.argv:
            self.only = [int(v) for v in sys.argv[sys.argv.index('--only') + 1].split(',')]
            if len(self.only) != 4:
                sys.exit('--only takes x0,y0,x1,y1')
        self.spare, self.spare_w = 0, 0.05
        if '--spare' in sys.argv:  # --spare S[,g]: the last S units of every edge's capacity cost g per unit in the mix
            v = sys.argv[sys.argv.index('--spare') + 1]
            args.remove(v)
            self.spare = int(v.split(',')[0])
            self.spare_w = float(v.split(',')[1]) if ',' in v else 0.05
        self.opt = {'--margin': 30, '--box': 10, '--rounds': 15, '--time': 600, '--starts': 1}
        for k in list(self.opt):
            if k in sys.argv:
                self.opt[k] = int(sys.argv[sys.argv.index(k) + 1])
                args.remove(sys.argv[sys.argv.index(k) + 1])
        self.gr, self.base, self.prefix = args[0], args[1], args[2]
        self.starts = self.opt['--starts']
        self.kpe = '--kpe' in sys.argv
        self.kpe_broken = [0]  # trees the exchange left disconnected (a fault: the original is kept)
        self.t0 = time.time()

    def read_base(self):
        """Reads the design and the base route; the 2D and 3D usage of the base and its over-capacity edges. True when the design cannot be projected to 2D."""
        self.g = hm.read_gr(self.gr)
        self.sp, self.nl = self.g['spacing'], self.g['nl']
        if len(set(self.sp)) != 1:
            print('layers differ in minimum spacing: the 2D projection is not exact for this design')
            return True
        self.capc = {}
        # pass 1: 2D and 3D usage of the base
        self.use2, self.use3 = defaultdict(int), defaultdict(int)
        for name, _, segs in hm.nets_of(self.base):
            w = self.g['width'].get(name, 1)
            for e in hm.edges_of(self.g, segs):
                self.use3[e] += w + self.sp[e[3]]
                self.use2[e[:3]] += w + self.sp[e[3]]
        self.of3 = sum(u - hm.cap_of(self.g, e) for e, u in self.use3.items() if u > hm.cap_of(self.g, e))
        self.over = {e: u - self.cap2(e) for e, u in self.use2.items() if u > self.cap2(e)}
        self.of2 = sum(self.over.values())
        return False

    def cap2(self, e):
        """The 2D capacity of an edge: the capacities of its layers summed (cached)."""
        c = self.capc.get(e)
        if c is None:
            c = self.capc[e] = sum(hm.cap_of(self.g, (e[0], e[1], e[2], ln)) for ln in range(self.nl))
        return c

    def set_window(self):
        """Sets the window (the over-capacity edges grown by the margin, or --wl's box, or --union's tiles). True when the base has no 2D overflow."""
        if self.only is not None:  # the other hotspots stay as they are (their overflow counts as outside the window)
            self.over = {e: v for e, v in self.over.items() if self.only[0] <= e[1] <= self.only[2] and self.only[1] <= e[2] <= self.only[3]}
        if self.wl is not None:
            self.x0, self.y0, self.x1, self.y1 = max(0, self.wl[0]), max(0, self.wl[1]), min(self.g['nx'] - 1, self.wl[2]), min(self.g['ny'] - 1, self.wl[3])
            self.m = self.opt['--margin']
        else:
            if not self.over:
                print('the base has no 2D overflow')
                return True
            self.m = self.opt['--margin']
            self.x0 = max(0, min(e[1] for e in self.over) - self.m)
            self.x1 = min(self.g['nx'] - 1, max(e[1] + (e[0] == 0) for e in self.over) + self.m)
            self.y0 = max(0, min(e[2] for e in self.over) - self.m)
            self.y1 = min(self.g['ny'] - 1, max(e[2] + (e[0] == 1) for e in self.over) + self.m)

        # --union: the window is the tiles within the margin of an over-capacity edge (several hotspots: one box around
        # newblue7's holds most of the design), not their bounding box
        self.win = None
        if '--union' in sys.argv:
            self.win = set()
            for d, x, y in self.over:
                for dx in range(-self.m, self.m + 2 if d == 0 else self.m + 1):
                    for dy in range(-self.m, self.m + 2 if d == 1 else self.m + 1):
                        if 0 <= x + dx < self.g['nx'] and 0 <= y + dy < self.g['ny']:
                            self.win.add((x + dx, y + dy))
        return False

    def in_win(self, n):
        """Whether a tile is in the window: inside its box and, with --union, in its tile set."""
        return self.x0 <= n[0] <= self.x1 and self.y0 <= n[1] <= self.y1 and (self.win is None or n in self.win)

    def inside(self, e):
        """Whether a 2D edge is inside the window: both its tiles are."""
        d, x, y = e
        if d == 0:
            return self.in_win((x, y)) and self.in_win((x + 1, y))
        return self.in_win((x, y)) and self.in_win((x, y + 1))

    def report_window(self):
        """Counts the 2D overflow outside the window and prints the window."""
        self.of_out = sum(v for e, v in self.over.items() if not self.inside(e))
        print(f'base {os.path.basename(self.base)}: overflow {self.of3} (3D), {self.of2} in 2D on {len(self.over)} 2D edges; window x {self.x0}-{self.x1} '
              f'y {self.y0}-{self.y1} ({len(self.win) if self.win is not None else (self.x1 - self.x0 + 1) * (self.y1 - self.y0 + 1)} tiles), 2D overflow outside it {self.of_out} ({time.time() - self.t0:.0f} s)',
              flush=True)

    def find_window_nets(self):
        """Finds the nets with wire inside the window (the 2D demand and the 3D edges of each) and their pin tiles."""
        # pass 2: the nets with wire inside the window
        self.route2 = {}
        self.base3 = {}  # a movable net's 3D wire edges in the base (for --out)
        for name, _, segs in hm.nets_of(self.base):
            d2 = None
            w = self.g['width'].get(name, 1)
            for e in hm.edges_of(self.g, segs):
                e2 = e[:3]
                if d2 is None:
                    if not self.inside(e2):
                        continue
                    d2 = defaultdict(int)
                    for f_ in hm.edges_of(self.g, segs):
                        d2[f_[:3]] += w + self.sp[f_[3]]
                    break
            if d2 is not None:
                self.route2[name] = dict(d2)
                self.base3[name] = hm.edges_of(self.g, segs)
        self.pins = pins_of(self.gr, self.g, self.route2)
        print(f'{len(self.route2)} nets with wire inside the window ({time.time() - self.t0:.0f} s)', flush=True)

    def build_nets(self):
        """Per net with more than one part inside the window: the parts to join again and the base's inside route as its first column."""
        # per net: the parts to re-join (pins and outside wire), the base's inside route
        self.nets = []      # names of movable nets
        self.parts = {}     # name -> list of lists of nodes inside the window, one list per part
        self.cols = {}      # name -> [ (dict edge -> demand, edge count) ]
        self.unit = {}
        self.fix3 = {}      # 3D usage of the wire that stays, inside the window
        for e, u in self.use3.items():
            if self.inside(e[:3]):
                self.fix3[e] = u
        kept = 0
        for name, d2 in self.route2.items():
            ins = {e: a for e, a in d2.items() if self.inside(e)}
            par = {}

            def find(a):
                """The root of a node's set (path halving)."""
                while par[a] != a:
                    par[a] = par[par[a]]
                    a = par[a]
                return a

            for p in self.pins.get(name, ()):
                par.setdefault(p, p)
            for e in d2:
                if e not in ins:
                    a, b = ends(e)
                    par.setdefault(a, a)
                    par.setdefault(b, b)
                    ra, rb = find(a), find(b)
                    if ra != rb:
                        par[ra] = rb
            comp = defaultdict(list)
            for node in par:
                if self.in_win(node):
                    comp[find(node)].append(node)
            if len(comp) < 2:  # nothing to join inside: its inside wire (if any) stays as it is
                kept += 1
                continue
            self.nets.append(name)
            self.parts[name] = list(comp.values())
            self.cols[name] = [(ins, len(ins))]
            w = self.g['width'].get(name, 1)
            self.unit[name] = w + self.sp[0]
            for e in self.base3[name]:
                if self.inside(e[:3]):
                    self.fix3[e] -= w + self.sp[e[3]]
        del self.route2
        print(f'{len(self.nets)} movable nets ({kept} others keep their inside wire: one part only); '
              f'{sum(len(p) for p in self.parts.values())} part nodes ({time.time() - self.t0:.0f} s)', flush=True)

    def print_stats(self):
        """Part 211: how many parts the movable nets have, and how much wire the multi-part ones carry. True with --stats-only."""
        if '--stats' in sys.argv:  # Part 211: how many parts the movable nets have, and how much wire the multi-part ones carry
            from collections import Counter
            cnt = Counter(min(len(self.parts[n]), 9) for n in self.nets)
            hot_edges = {e for e in self.over if self.inside(e)}
            on_hot = [n for n in self.nets if any(e in hot_edges for e in self.cols[n][0][0])]
            cnt_hot = Counter(min(len(self.parts[n]), 9) for n in on_hot)
            wire = Counter()
            for n in self.nets:
                wire[min(len(self.parts[n]), 9)] += self.cols[n][0][1]
            tot = sum(wire.values())
            print('parts per movable net (9 = 9 or more): ' + ', '.join(f'{k}: {cnt[k]}' for k in sorted(cnt)), flush=True)
            print(f'  on the {len(hot_edges)} over-capacity edges inside ({len(on_hot)} nets): '
                  + ', '.join(f'{k}: {cnt_hot[k]}' for k in sorted(cnt_hot)), flush=True)
            print('  share of the inside wire: ' + ', '.join(f'{k}: {100 * wire[k] / tot:.1f}%' for k in sorted(wire)), flush=True)
            # the nets on the over-capacity edges: their pin tiles over the whole design, and how many of their parts
            # inside the window hold a pin (the others are only points where the net's outside wire meets the window)
            bins = (2, 3, 5, 10, 20, 50, 100, 1000000)
            def lab(v):
                """The label of the bin a value falls in."""
                return next(f'<={b}' if b < 1000000 else '>100' for b in bins if v <= b)
            pc = Counter(lab(len(self.pins.get(n, {}))) for n in on_hot)
            print(f'  pin tiles of those {len(on_hot)} nets (whole design): ' + ', '.join(
                f'{b}: {pc[b]}' for b in [lab(b) for b in bins] if pc[b]), flush=True)
            pin_parts = sum(1 for n in on_hot for p in self.parts[n] if any(t in self.pins.get(n, {}) for t in p))
            all_parts = sum(len(self.parts[n]) for n in on_hot)
            dem = Counter()
            for e in hot_edges:
                for n in self.nets:
                    if e in self.cols[n][0][0]:
                        dem[lab(len(self.pins.get(n, {})))] += self.cols[n][0][0][e]
            dt = sum(dem.values())
            print(f'  their parts: {all_parts}, of which {pin_parts} hold a pin ({100 * pin_parts / max(1, all_parts):.0f}%); '
                  f'demand on the over-capacity edges by pin tiles: ' + ', '.join(
                      f'{b}: {100 * dem[b] / dt:.0f}%' for b in [lab(b) for b in bins] if dem[b]), flush=True)
            if '--stats-only' in sys.argv:
                return True
        return False

    def cost_setup(self):
        """The exact 2D cost of an edge: the unit every movable net takes, the cache of edge_info and the window size."""
        # The exact 2D cost of an edge (Part 208: summing the layers' capacities was 12 units optimistic on bigblue4 --
        # a layer with an odd number of units left takes one more net for 1 unit of overflow, not 0). With every movable
        # net taking A units per layer: T = A x (nets that fit free, layer by layer), M = layers with a positive remainder
        # smaller than A (each takes one more net at less than full cost; counted as half cost per unit, exact for A = 2
        # and odd remainders), C = overflow of the wire that stays. Cost of u units of movable demand:
        # C + max(0, ceil((u - T) / 2), u - T - M).
        self.A = self.sp[0] + 1
        self.info = {}
        self.W, self.H = self.x1 - self.x0 + 1, self.y1 - self.y0 + 1

    def start_prices(self):
        """Round 0: price 1 on every inside edge the base overflows; the exact 2D model on the base."""
        self.fix_edges = sorted({e[:3] for e in self.fix3})
        # round 0: no program yet -- price 1 on every inside edge the base overflows
        self.pi = {}
        load0 = defaultdict(int)
        for n in self.nets:
            for e, a in self.cols[n][0][0].items():
                load0[e] += a
        for e, u in load0.items():
            if self.cost_e(e, u) > 0:
                self.pi[e] = 1.0
        self.model0 = self.of_out + sum(self.edge_info(e)[2] for e in self.fix_edges) + sum(self.cost_e(e, u) for e, u in load0.items())
        if self.wl is not None:  # Part 214: the base's objective in wirelength mode (overflow + EPS x inside wire)
            wire0 = sum(self.cols[n][0][1] for n in self.nets)
            self.model0 = self.model0 + EPS * wire0
            print(f'wirelength mode: window x {self.x0}-{self.x1} y {self.y0}-{self.y1}, base inside wire {wire0} (movable nets)', flush=True)
        print(f'the exact 2D model on the base: {self.model0} (3D {self.of3}; the layers\' capacities summed: {self.of2})', flush=True)

    def master_rounds(self):
        """The column generation loop: price a new route per net, solve the master, repeat until no net finds a cheaper route."""
        self.weights = {}
        self.history = []
        for rnd in range(self.opt['--rounds'] + 1):
            t1 = time.time()
            tried, added = self.price_round(self.pi, self.nets, None)
            print(f'round {rnd}: {tried} nets priced, {added} new routes ({time.time() - t1:.0f} s)'
                  + (f'; key-path exchange left {self.kpe_broken[0]} trees disconnected so far' if self.kpe else ''), flush=True)
            if added == 0:
                print('no net finds a cheaper route: the candidates are complete for this growth rule', flush=True)
                break
            if rnd == self.opt['--rounds']:
                break
            t1 = time.time()
            free = {n: list(range(len(self.cols[n]))) for n in self.nets if len(self.cols[n]) > 1}
            obj, pi_new, w_new, status, nhot, ncols = self.program(free, {}, False, f'r{rnd + 1}')
            if obj is None:  # keep the last solved mix (a failed master's empty weights sent every later step to the base)
                print(f'  master {rnd + 1}: {status}; stopping with the mix of round {rnd}', flush=True)
                break
            self.pi, self.weights = pi_new, w_new
            split = sum(1 for w_ in self.weights.values() if max(w_.values()) < 0.999)
            self.history.append(obj)
            print(f'  master {rnd + 1}: {status}; overflow of the best mix {obj:.2f} (base {self.model0}); {len(self.weights)} nets with '
                  f'candidates, {ncols} routes, {nhot} edges that can overflow, {split} nets split'
                  + (f', {self.program_margin:.1f} units inside the {self.spare}-unit margin' if self.spare else '') + f' ({time.time() - t1:.0f} s, '
                  f'total {time.time() - self.t0:.0f} s)', flush=True)
        print(f'best mix by round: {", ".join(f"{h:.1f}" for h in self.history)} ({time.time() - self.t0:.0f} s)', flush=True)

    def write_prices(self):
        """Part 210: the last master's edge prices, for the router's PD39ROUTE_PRICE_SEED. True with --prices-only."""
        if '--prices-out' in sys.argv:
            # Part 210: the last master's edge prices (its duals; what the window needs each edge's capacity to cost for
            # its best mix), for pd39route's PD39ROUTE_PRICE_SEED
            pf = sys.argv[sys.argv.index('--prices-out') + 1]
            pos = {e: v for e, v in self.pi.items() if v > 1e-9}
            with open(pf, 'w') as f:
                f.write(f'# Part 210: hotspot_cg.py edge prices for {os.path.basename(self.gr)} from {os.path.basename(self.base)}; '
                        f'margin {self.m}, spare {self.spare},{self.spare_w}; best mix {self.history[-1] if self.history else None}\n')
                for (d, x, y), v in sorted(pos.items()):
                    f.write(f'{"H" if d == 0 else "V"} {x} {y} {v:.6g}\n')
            vs = sorted(pos.values())
            print(f'prices written to {pf}: {len(vs)} edges, median {vs[len(vs) // 2] if vs else 0:.4g}, '
                  f'max {vs[-1] if vs else 0:.4g}', flush=True)
            if '--prices-only' in sys.argv:
                return True
        return False

    def report_mix(self):
        """What the last mix does to the base."""
        if self.weights:  # what the last mix does to the base
            moved = sum(1 for w_ in self.weights.values() if max(w_, key=w_.get) != 0)
            wl0 = sum(self.cols[n][0][1] for n in self.weights)
            wl1 = sum(v * self.cols[n][k][1] for n, w_ in self.weights.items() for k, v in w_.items())
            print(f'the last mix against the base: {moved} of {len(self.nets)} movable nets mostly on another route; their wire '
                  f'inside the window {wl0} -> {wl1:.0f} edges ({100 * (wl1 / max(1, wl0) - 1):+.2f}%)', flush=True)

    def start_search(self):
        """The state of the whole-route searches: the random generator, the nets with a choice, the edges and the static overflow."""
        self.rng = random.Random(1)
        self.free_nets = sorted(n for n in self.nets if len(self.cols[n]) > 1)
        self.edges = self.all_edges()
        self.static = self.of_out + sum(self.edge_info(e)[2] for e in self.fix_edges)

    def all_edges(self):
        """Every edge that a candidate route of a movable net uses."""
        es = set()
        for n in self.nets:
            for c in self.cols[n]:
                es.update(c[0])
        return es

    def search(self, choice, label):
        """Single-net moves with plateau walks (Part 206's --local) on the exact 2D cost."""
        load = dict.fromkeys(self.edges, 0)
        for n in self.nets:
            for e, a in self.cols[n][choice.get(n, 0)][0].items():
                load[e] += a
        obj = start = self.static + sum(self.cost_e(e, u) for e, u in load.items())
        if self.wl is not None:  # Part 214: overflow first, wire second -- one number, wire weighted EPS per edge
            obj = start = obj + EPS * sum(self.cols[n][choice.get(n, 0)][1] for n in self.nets)
        t1, sweeps, idle, moves = time.time(), 0, 0, 0
        while idle < 60 and time.time() - t1 < self.opt['--time']:
            self.rng.shuffle(self.free_nets)
            before = obj
            for n in self.free_nets:
                k0 = choice.get(n, 0)
                cur = self.cols[n][k0][0]
                best_d, best_k = 1, -1
                for k, c in enumerate(self.cols[n]):
                    if k == k0:
                        continue
                    new, d = c[0], 0
                    for e, a in cur.items():
                        b = new.get(e, 0)
                        if a != b:
                            d += self.cost_e(e, load[e] - a + b) - self.cost_e(e, load[e])
                    for e, b in new.items():
                        if e not in cur:
                            d += self.cost_e(e, load[e] + b) - self.cost_e(e, load[e])
                    if self.wl is not None:
                        d += EPS * (c[1] - self.cols[n][k0][1])
                    if d < best_d:
                        best_d, best_k = d, k
                if best_k >= 0 and (best_d < -1e-12 or (abs(best_d) <= 1e-12 and self.rng.random() < 0.3)):
                    for e, a in cur.items():
                        load[e] -= a
                    for e, b in self.cols[n][best_k][0].items():
                        load[e] += b
                    choice[n] = best_k
                    obj += best_d
                    moves += 1
            sweeps += 1
            idle = 0 if obj < before else idle + 1
        print(f'whole routes from {label}: overflow {start} -> {obj} in {sweeps} sweeps, {moves} moves '
              f'({time.time() - t1:.0f} s)', flush=True)
        return obj, choice

    def base_start(self):
        """The first whole-route search, from the base."""
        self.best_of, self.best = self.search({}, 'the base')
        self.alt = []  # Part 210: every other start's end state, for --force-out (a start for the router's own negotiation)

    def heavy_start(self):
        """A whole-route search from the mix's heaviest routes."""
        self.heavy = {n: max(w_, key=w_.get) for n, w_ in self.weights.items()}
        o, ch = self.search(dict(self.heavy), "the mix's heaviest routes")
        self.alt.append((o, dict(ch)))
        if o < self.best_of:
            self.best_of, self.best = o, ch

    def dwalk_starts(self):
        """Part 213: random-walk rounding of the split nets by gr/dwalk, K seeds, each finished by the same single-net search."""
        # Part 213: random-walk (discrepancy-style) rounding of the split nets by gr/dwalk, K seeds, each finished
        # by the same single-net search
        K = int(sys.argv[sys.argv.index('--dwalk') + 1])
        split = sorted(n for n, w_ in self.weights.items() if max(w_.values()) < 0.999)
        ks = {n: [k for k, v in sorted(self.weights[n].items()) if v > 1e-6] for n in split}
        fixed_load = defaultdict(int)
        for n in self.nets:
            if n not in ks:
                for e, a in self.cols[n][self.heavy.get(n, 0)][0].items():
                    fixed_load[e] += a
        eidx = {}
        for n in split:
            for k in ks[n]:
                for e in self.cols[n][k][0]:
                    eidx.setdefault(e, len(eidx))
        dump = f'{self.prefix}.dwalk.in'
        with open(dump, 'w') as f:
            f.write(f'dwalk 1 {len(split)} {len(eidx)}\n')
            for e in sorted(eidx, key=eidx.get):
                T, M, _ = self.edge_info(e)
                f.write(f'E {T} {M} {fixed_load.get(e, 0)}\n')
            for n in split:
                tot = sum(self.weights[n][k] for k in ks[n])
                f.write(f'N {len(ks[n])}\n')
                for k in ks[n]:
                    c = self.cols[n][k][0]
                    f.write(f'C {self.weights[n][k] / tot:.12f} {len(c)} ' + ' '.join(f'{eidx[e]} {a}' for e, a in c.items()) + '\n')
        print(f'random walk: {len(split)} split nets, {sum(len(v) for v in ks.values())} routes, {len(eidx)} edges '
              f'({dump})', flush=True)
        exe = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'dwalk')
        for seed in range(1, K + 1):
            outp = f'{self.prefix}.dwalk.{seed}'
            r = subprocess.run([exe, dump, outp, '--seed', str(seed)], capture_output=True, text=True)
            last = [ln for ln in r.stderr.splitlines() if ln.startswith('dwalk: cost')]
            if r.returncode != 0 or not os.path.exists(outp):
                print(f'random walk seed {seed}: dwalk failed ({r.returncode}): {r.stderr[-300:]}', flush=True)
                continue
            picks = [int(ln) for ln in open(outp)]
            ch = dict(self.heavy)
            for n, j in zip(split, picks):
                ch[n] = ks[n][j]
            print(f'random walk seed {seed}: {last[0][7:] if last else "?"}', flush=True)
            o, ch = self.search(ch, f'the random walk (seed {seed})')
            self.alt.append((o, dict(ch)))
            if o < self.best_of:
                self.best_of, self.best = o, ch

    def integer_start(self):
        """The split nets settled exactly: the integer program over them with the whole nets fixed, then single-net moves over every net."""
        # the split nets settled exactly: every net whole in the mix (weight >= 0.999 on one route) stays there, the
        # integer program runs over the rest with the routes that carry weight (Part 206's reduction failed with
        # 41-78% of the nets split; here it is a few percent), then single-net moves over every net
        t1 = time.time()
        free = {n: sorted(k for k, v in w_.items() if v > 1e-6) for n, w_ in self.weights.items() if max(w_.values()) < 0.999}
        if '--no-int' in sys.argv:
            free = {}
        obj, _, wi, status, nhot, ncols = self.program(free, self.heavy, True, 'int') if free else (None, 0, 0, 'skipped', 0, 0)
        if obj is None:
            print(f'integer program over the {len(free)} split nets: {status}; no solution', flush=True)
        else:
            exact = dict(self.heavy)
            for n, w_ in wi.items():
                exact[n] = max(w_, key=w_.get)
            print(f'integer program over the {len(free)} split nets ({ncols} routes, {nhot} edges): {status}; overflow '
                  f'{obj:.2f} ({time.time() - t1:.0f} s)', flush=True)
            o, ch = self.search(exact, 'the integer program\'s solution')
            self.alt.append((o, dict(ch)))
            if o < self.best_of:
                self.best_of, self.best = o, ch

    def dive(self):
        """A dive through the relaxation: fix the whole nets and a quarter of the split nets, solve again over the rest, repeat."""
        # a dive through the relaxation: fix every net that is whole in the mix and the quarter of the split nets
        # with the largest weight on one route, solve the relaxation over the rest again, repeat until none is left
        # (the integer program above settles the split nets against one fixed context; the dive lets the rest of
        # the mix answer each batch that is fixed)
        t1 = time.time()
        fixed = {n: 0 for n in self.nets if n not in self.weights}
        w_now = self.weights
        free = {n: list(range(len(self.cols[n]))) for n in self.weights}
        solves = priced = 0
        dive_frac = float(sys.argv[sys.argv.index('--dive-frac') + 1]) if '--dive-frac' in sys.argv else 0.25
        last = None
        base_floor = self.history[-1] if self.history else 0.0  # the full mix's overflow: no need to price below it
        while free:
            top = sorted(((max(w_.values()), n) for n, w_ in w_now.items() if n in free), reverse=True)
            whole = [n for v, n in top if v >= 0.999]
            split = [n for v, n in top if v < 0.999]
            for n in whole + split[:max(1, int(len(split) * dive_frac + 0.999))]:
                fixed[n] = max(w_now[n], key=w_now[n].get)
                del free[n]
            if not free:
                break
            obj, pi_d, w_new, status, _, _ = self.program(free, fixed, False, 'dive')
            solves += 1
            for _ in range(2 if obj is not None and '--dive-price' in sys.argv else 0):
                # the nets still free get new routes priced against the fixed ones (a dive that only re-mixes the
                # routes made for the full mix ended near 400 on newblue1)
                if obj < base_floor + 0.5:
                    break
                _, more = self.price_round(pi_d, sorted(free), free)
                priced += more
                if not more:
                    break
                obj2, pi2, w2, status, _, _ = self.program(free, fixed, False, 'dive')
                solves += 1
                if obj2 is None:
                    break
                obj, pi_d, w_new = obj2, pi2, w2
            if obj is None:
                print(f'dive: {status} with {len(free)} nets left; the rest take their heaviest routes', flush=True)
                for n in free:
                    fixed[n] = max(w_now[n], key=w_now[n].get)
                break
            last = obj
            w_now = w_new
        print(f'dive: {solves} relaxations, {priced} routes priced on the way, the last at '
              f'{last if last is None else round(last, 2)} ({time.time() - t1:.0f} s)', flush=True)
        self.edges = self.all_edges()
        self.free_nets = sorted(n for n in self.nets if len(self.cols[n]) > 1)
        o, ch = self.search(fixed, 'the dive')
        self.alt.append((o, dict(ch)))
        if o < self.best_of:
            self.best_of, self.best = o, ch

    def evaluate(self, choice):
        """The whole design's 2D overflow when each net takes the column choice gives it, and the edge loads."""
        load = defaultdict(int)
        for n in self.nets:
            for e, a in self.cols[n][choice.get(n, 0)][0].items():
                load[e] += a
        return self.static + sum(self.cost_e(e, u) for e, u in load.items()), load

    def neighbourhood(self, seed, lns_r, lns_n):
        """The nets using an edge within lns_r tiles of an over-capacity edge, nearest first, up to lns_n of them, each
        free over all its candidates."""
        users = defaultdict(list)
        for n in self.nets:
            if len(self.cols[n]) > 1:
                for e in self.cols[n][self.best.get(n, 0)][0]:
                    if abs(e[1] - seed[1]) <= lns_r and abs(e[2] - seed[2]) <= lns_r:
                        users[max(abs(e[1] - seed[1]), abs(e[2] - seed[2]))].append(n)
        free = {}
        for r in range(lns_r + 1):  # nearest first, up to lns_n nets
            for n in users[r]:
                if n not in free and len(free) < lns_n:
                    free[n] = list(range(len(self.cols[n])))
        return free

    def lns(self):
        """--lns: neighbourhoods re-solved exactly. Around each over-capacity edge of the best whole-route solution,
        every net now using an edge within a few tiles is set free over all its candidates and the integer program
        is solved with every other net where it is (seconds: a few hundred nets); the answer is kept when the
        whole design's overflow falls. Sweeps repeat until one gains nothing. Single-net moves cannot trade two
        nets against each other; fixing the mix's whole nets fixes too much (the integer program over the split
        nets has a bound well above the mix); this moves a neighbourhood's nets together from a whole-route start."""
        t1 = time.time()
        lns_r, lns_n, lns_t = 4, 250, 20  # --lns-size R,N,T: radius in tiles, nets per neighbourhood, seconds per solve
        if '--lns-size' in sys.argv:
            lns_r, lns_n, lns_t = (int(v) for v in sys.argv[sys.argv.index('--lns-size') + 1].split(','))
        solves = wins = 0
        cur, load = self.evaluate(self.best)
        start = cur
        for _ in range(6):
            gained = False
            seeds = sorted((e for e, u in load.items() if self.cost_e(e, u) > 0), key=lambda e: (-self.cost_e(e, load[e]), e))
            for seed in seeds:
                if self.cost_e(seed, load[seed]) <= 0 or time.time() - t1 > 6 * self.opt['--time']:
                    continue
                free = self.neighbourhood(seed, lns_r, lns_n)
                if not free:
                    continue
                obj, _, wi, status, _, _ = self.program(free, self.best, True, 'lns', lns_t)
                solves += 1
                print(f'  neighbourhood around {seed}: {len(free)} nets, {status}; objective '
                      f'{"none" if obj is None else round(obj, 3)} (current {cur})', flush=True)
                if obj is None or obj > cur - 0.5:
                    continue
                trial = dict(self.best)
                for n, w_ in wi.items():
                    trial[n] = max(w_, key=w_.get)
                o, l_ = self.evaluate(trial)
                if o < cur:
                    self.best, cur, load = trial, o, l_
                    wins += 1
                    gained = True
            if not gained:
                break
        print(f'neighbourhoods re-solved: overflow {start} -> {cur} in {solves} integer programs, {wins} kept '
              f'({time.time() - t1:.0f} s)', flush=True)
        if cur < self.best_of:
            self.best_of = cur
            o, ch = self.search(dict(self.best), 'the re-solved neighbourhoods')
            if o < self.best_of:
                self.best_of, self.best = o, ch

    def write_outputs(self):
        """Writes the --alt-out route (the best start other than the base) and the --out route (the best solution)."""
        if '--alt-out' in sys.argv:
            self.write_alt()
        if '--out' in sys.argv:
            self.write_best()

    def __init__(self):
        """Starts with no master solved yet."""
        self.program_margin = 0.0

    def run(self):
        """The whole flow: options, base, window, nets, the column generation rounds, the whole-route searches, the outputs."""
        self.read_options()
        if self.read_base() or self.set_window():
            return
        self.report_window()
        self.find_window_nets()
        self.build_nets()
        if '--stats' in sys.argv and self.print_stats():
            return
        self.cost_setup()
        self.start_prices()
        self.master_rounds()
        if self.write_prices():
            return
        self.report_mix()
        self.start_search()
        self.base_start()
        if self.weights:
            self.heavy_start()
            if '--dwalk' in sys.argv:
                self.dwalk_starts()
            self.integer_start()
        if self.weights and '--no-dive' not in sys.argv:
            self.dive()
        if '--lns' in sys.argv:
            self.lns()
        if '--out' in sys.argv or '--alt-out' in sys.argv:
            self.write_outputs()


def main():
    """The command line: the layer rebalancing alone, or a whole run."""
    if '--rebalance' in sys.argv:  # hotspot_cg.py --rebalance DESIGN.gr IN.route OUT.route
        i = sys.argv.index('--rebalance')
        rebalance(hm.read_gr(sys.argv[i + 1]), sys.argv[i + 1], sys.argv[i + 2], sys.argv[i + 3])
        return
    Hotspot().run()


if __name__ == '__main__':
    main()
