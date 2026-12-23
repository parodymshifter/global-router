#!/usr/bin/env python3
"""hotspot_mix.py -- joint selection over complete routings of one ISPD 2008 design (HISTORY_COST_SWEEP.md Part 206).

  python3 gr/hotspot_mix.py DESIGN.gr OUT.route ROUTE1[.gz] ROUTE2[.gz] ... [--margin 10] [--time 600]
                            [--relax-only] [--no-reduce] [--highs] [--local]

The first test of Part 151's option 5 (choose one route per net jointly, by integer programming), with no new
candidate generator: the candidates are each net's routes in several complete, legal routings of the design (the
reorderings portfolio leaves six). The first route file is the base. Every net with wire inside the window -- the
bounding box of the base's over-capacity edges grown by --margin tiles -- may take its route from any of the files;
every other net keeps its base route. An integer program (SCIP, the `scip` command, started from the base) picks one route per movable
net to minimise total overflow, counted as the evaluators count it: per 3D edge, the sum over nets of (the net's
minimum width + the layer's minimum spacing) above the edge's capacity. Exact for this candidate set (or the best
found in --time seconds, with the solver's bound). A tiny wirelength term breaks ties. The chosen routes are written
as OUT.route; score it with gr_verify and eval2008.pl -- the program's own count is only a prediction.
Modes (Part 206): --relax-only stops after the relaxation (HiGHS, interior point: the bound alone); --no-reduce
keeps every candidate in the integer program and starts it from the base; --highs solves it with HiGHS instead of
SCIP; --local replaces the integer program by a single-net-move search with plateau walks, from the base and from
the relaxation's heaviest routes. Standard library only; needs `highs` (and `scip` unless --highs or --local) on the
PATH.
"""
import gzip
import os
import random
import re
import subprocess
import sys
import time
from collections import defaultdict


class NonBlankLines:
    """A design file read line by line, without its blank lines (they carry nothing in a .gr)."""

    def __init__(self, raw):
        """Wraps the open file."""
        self.raw = raw

    def readline(self):
        """The next line that is not blank; an empty string at the end."""
        while True:
            line = self.raw.readline()
            if not line or line.strip():
                return line


def read_adjustments(f):
    """The capacity adjustments that end a design file: {(dir, x, y, layer): capacity}."""
    adj = {}
    line = f.readline()
    for _ in range(int(line.split()[0]) if line.strip() else 0):
        c1, r1, l1, c2, r2, _, cap = (int(v) for v in f.readline().split())
        if r1 == r2:
            adj[(0, min(c1, c2), r1, l1 - 1)] = cap
        else:
            adj[(1, c1, min(r1, r2), l1 - 1)] = cap
    return adj


def read_gr(path):
    """Reads an ISPD 2008 design's header and capacity adjustments."""
    f = NonBlankLines(open(path))
    nx, ny, nl = (int(v) for v in f.readline().split()[1:4])
    vcap = [int(v) for v in f.readline().split()[2:]]
    hcap = [int(v) for v in f.readline().split()[2:]]
    f.readline()  # minimum width
    spacing = [int(v) for v in f.readline().split()[2:]]
    f.readline()  # via spacing
    llx, lly, tw, th = (int(float(v)) for v in f.readline().split())
    nnets = int(f.readline().split()[-1])
    width = {}
    for _ in range(nnets):
        a = f.readline().split()
        width[a[0]] = int(a[3]) if len(a) > 3 else 1
        for _ in range(int(a[2])):
            f.readline()
    return {'nx': nx, 'ny': ny, 'nl': nl, 'vcap': vcap, 'hcap': hcap, 'spacing': spacing, 'llx': llx, 'lly': lly,
            'tw': tw, 'th': th, 'width': width, 'adj': read_adjustments(f)}


def nets_of(path):
    """Yield (name, text block, [(x1, y1, l1, x2, y2, l2)]) per net of a solution file."""
    f = gzip.open(path, 'rt') if path.endswith('.gz') else open(path)
    name, block, segs = None, [], []
    for line in f:
        if line[0] == '(':
            block.append(line)
            a = re.split(r'[(),\-]+', line.strip())
            segs.append(tuple(int(float(v)) for v in a[1:7]))
        elif line[0] == '!':
            block.append(line)
            yield name, ''.join(block), segs
            name, block, segs = None, [], []
        elif line.strip():
            name = line.split()[0]
            block = [line]
            segs = []


def edges_of(g, segs):
    """The 3D unit edges of a net's wire segments, each as written (dir, x, y, layer)."""
    out = []
    for x1, y1, l1, x2, y2, l2 in segs:
        if l1 != l2:
            continue
        c1, c2 = (x1 - g['llx']) // g['tw'], (x2 - g['llx']) // g['tw']
        r1, r2 = (y1 - g['lly']) // g['th'], (y2 - g['lly']) // g['th']
        if r1 == r2:
            out.extend((0, x, r1, l1 - 1) for x in range(min(c1, c2), max(c1, c2)))
        else:
            out.extend((1, c1, y, l1 - 1) for y in range(min(r1, r2), max(r1, r2)))
    return out


def cap_of(g, e):
    """The capacity of a 3D edge: its adjusted value, or its layer's own."""
    c = g['adj'].get(e)
    return c if c is not None else (g['hcap'] if e[0] == 0 else g['vcap'])[e[3]]


def parse_options(argv):
    """The command line: (positional arguments, options with their numbers)."""
    args = [a for a in argv if not a.startswith('--')]
    opt = {'--margin': 10, '--time': 600}
    for k in list(opt):
        if k in argv:
            opt[k] = int(argv[argv.index(k) + 1])
            args.remove(argv[argv.index(k) + 1])
    return args, opt


class Mix:
    """One run: the design, the candidate routings, and the state the steps share (usage outside the movable nets,
    each movable net's candidate routes, the options)."""

    def __init__(self, g, out, files, opt, argv):
        """Keeps the inputs and starts with no usage and no candidates."""
        self.g, self.out, self.files, self.opt, self.argv = g, out, files, opt, argv
        self.t0 = time.time()
        self.use = defaultdict(int)
        self.base_of = 0
        self.over = {}
        self.near = set()
        self.cand = defaultdict(list)  # name -> [(edge multiset as dict, block, file index, wirelength, key)]
        self.movable = set()

    def base_usage(self):
        """Pass 1: the base's usage and its overflow per edge."""
        g, sp, use = self.g, self.g['spacing'], self.use
        for name, _, segs in nets_of(self.files[0]):
            w = g['width'].get(name, 1)
            for e in edges_of(g, segs):
                use[e] += w + sp[e[3]]
        self.over = {e: u - cap_of(g, e) for e, u in use.items() if u > cap_of(g, e)}
        self.base_of = sum(self.over.values())

    def make_window(self):
        """The window: every tile within `margin` of an over-capacity edge (the union of those neighbourhoods, not
        their bounding box: newblue7's overflow sits in several hotspots, and one box around them held 207831 nets)."""
        over, m = self.over, self.opt['--margin']
        x0, x1 = min(e[1] for e in over) - m, max(e[1] for e in over) + m
        y0, y1 = min(e[2] for e in over) - m, max(e[2] for e in over) + m
        near = self.near
        for e in over:
            for dx in range(-m, m + 2):
                for dy in range(-m, m + 2):
                    near.add((e[1] + dx, e[2] + dy))
        print(f'base {os.path.basename(self.files[0])}: overflow {self.base_of} on {len(over)} edges; window x {x0}-{x1} '
              f'y {y0}-{y1} ({time.time() - self.t0:.0f} s); the window is {len(near)} tiles around the over-capacity '
              f'edges', flush=True)

    def inwin(self, e):
        """Whether an edge lies in the window."""
        return (e[1], e[2]) in self.near

    def collect_candidates(self):
        """Pass 2: the movable nets (wire inside the window in the base) and their distinct candidate routes."""
        g, sp, cand, movable = self.g, self.g['spacing'], self.cand, self.movable
        for name, _block, segs in nets_of(self.files[0]):
            if any(self.inwin(e) for e in edges_of(g, segs)):
                movable.add(name)
        for fi, path in enumerate(self.files):
            for name, block, segs in nets_of(path):
                if name not in movable:
                    continue
                d = defaultdict(int)
                w = g['width'].get(name, 1)
                for e in edges_of(g, segs):
                    d[e] += w + sp[e[3]]
                key = tuple(sorted(d.items()))
                if all(key != c[4] for c in cand[name]):
                    cand[name].append((dict(d), block, fi, block.count('\n'), key))
        for name in movable:  # frozen usage: the base without the movable nets
            for e, a in cand[name][0][0].items():
                self.use[e] -= a
        multi = [n for n in movable if len(cand[n]) > 1]
        print(f'{len(movable)} movable nets, {len(multi)} with more than one distinct route '
              f'({sum(len(cand[n]) for n in multi)} candidates) ({time.time() - self.t0:.0f} s)', flush=True)

    def hot_edges(self):
        """The edges that can overflow under some choice of routes, and the overflow of the edges that cannot."""
        g, cand, use = self.g, self.cand, self.use
        worst = defaultdict(int)
        for n in self.movable:
            mx = defaultdict(int)
            for c in cand[n]:
                for e, a_ in c[0].items():
                    mx[e] = max(mx[e], a_)
            for e, a_ in mx.items():
                worst[e] += a_
        hot = {e for e, a_ in worst.items() if use[e] + a_ > cap_of(g, e)}
        const = sum(max(0, use[e] - cap_of(g, e)) for e in use if e not in hot)
        return hot, const

    def add_first_route(self, load, n, eid):
        """Adds to `load` the use that net n's first candidate makes of the hot edges."""
        for e, a_ in self.cand[n][0][0].items():
            if e in eid:
                load[eid[e]] += a_

    def write_objective(self, f, multi, eid, vid):
        """Writes the objective and fills vid; returns, per hot edge, the (use, variable) pairs that cross it."""
        rows = defaultdict(list)
        f.write('Minimize\n obj:')
        f.writelines(f' + o{i}' for i in eid.values())
        for ni, n in enumerate(multi):
            for k, c in enumerate(self.cand[n]):
                v = vid[(n, k)] = f'x{ni}_{k}'
                f.write(f' + {1e-6 * c[3]:.6f} {v}')
                for e in [e for e in c[0] if e in eid]:
                    rows[eid[e]].append((c[0][e], v))
        return rows

    def write_lp(self, relax, multi, eid, vid):
        """Writes the program over the current candidates (filling vid); returns the file name and, per hot edge, the
        usage of the nets that have only one route."""
        lp = self.out + ('.relax.lp' if relax else '.lp')
        fixed = defaultdict(int)
        for n in self.movable:
            if len(self.cand[n]) == 1:
                self.add_first_route(fixed, n, eid)
        with open(lp, 'w') as f:
            rows = self.write_objective(f, multi, eid, vid)
            f.write('\nSubject To\n')
            for e, i in eid.items():
                f.write(f' c{i}: o{i}' + ''.join(f' - {a_} {v}' for a_, v in rows[i])
                        + f' >= {self.use[e] + fixed[i] - cap_of(self.g, e)}\n')
            for ni, n in enumerate(multi):
                f.write(f' s{ni}:' + ''.join(f' + x{ni}_{k}' for k in range(len(self.cand[n]))) + ' = 1\n')
            f.write('Bounds\n')
            f.writelines(f' o{i} >= 0\n' for i in eid.values())
            if not relax:
                f.write('Binary\n')
                f.writelines(f' {v}\n' for v in vid.values())
            f.write('End\n')
        return lp, fixed

    def write_start(self, multi, eid, fixed):
        """The integer program's start: every net on its first candidate (the base's route), with the overflow it has."""
        start = self.out + '.start.sol'
        load = defaultdict(int)
        for n in multi:
            self.add_first_route(load, n, eid)
        with open(start, 'w') as f:
            f.writelines(f'x{ni}_0 1\n' for ni in range(len(multi)))
            for e, i in eid.items():
                o = self.use[e] + fixed[i] + load[i] - cap_of(self.g, e)
                if o > 0:
                    f.write(f'o{i} {o}\n')
        return start

    def run_highs_mip(self, lp, sol, vid):
        """HiGHS for the integer program (SCIP's simplex did not finish newblue4's root relaxation in 1800 s: dual bound
        -5.98; HiGHS solves it in seconds). Its start must be in its own solution format, so it writes one itself: the
        same program with every route variable fixed to the base. Returns the solver's summary lines."""
        out = self.out
        fixed_lp, fixed_sol = out + '.fixed.lp', out + '.fixed.sol'
        text = open(lp).read()
        fix = ''.join(f' {v} = {1 if k == 0 else 0}\n' for (n_, k), v in vid.items())
        with open(fixed_lp, 'w') as f:
            f.write(text.replace('Binary\n', fix + 'Binary\n'))
        subprocess.run(['highs', '--solution_file', fixed_sol, fixed_lp], capture_output=True, text=True)
        r = subprocess.run(['highs', '--time_limit', str(self.opt['--time']), '--read_solution_file', fixed_sol,
                            '--solution_file', sol, lp], capture_output=True, text=True)
        return [ln for ln in r.stdout.splitlines() if re.search(r'Primal bound|Dual bound|Status|Solution status|MIP start', ln)]

    def run_solver(self, relax, lp, sol, multi, vid, eid, fixed):
        """Runs the solver on the program file: HiGHS' interior point for the relaxation, otherwise SCIP (or HiGHS with
        --highs) started from the base. Returns the summary lines."""
        if relax:
            # interior point: the simplex did not finish the margin-10 relaxation in 600 s
            r = subprocess.run(['highs', '--solver', 'ipm', '--time_limit', str(self.opt['--time']), '--solution_file', sol,
                                lp], capture_output=True, text=True)
            return [ln for ln in r.stdout.splitlines() if re.search(r'Objective value|Model status|HiGHS run time', ln)]
        start = self.write_start(multi, eid, fixed)
        if '--highs' in self.argv:
            return self.run_highs_mip(lp, sol, vid)
        r = subprocess.run(['scip', '-c', f'read {lp}', '-c', f'read {start}', '-c', f'set limits time {self.opt["--time"]}',
                            '-c', 'optimize', '-c', f'write solution {sol}', '-c', 'quit'], capture_output=True, text=True)
        return [ln for ln in r.stdout.splitlines() if re.search(r'^(SCIP Status|Primal Bound|Dual Bound|Solving Time)', ln)]

    @staticmethod
    def read_solution(sol):
        """The route variables' values from a solution file."""
        vals = {}
        for line in open(sol):
            if line.startswith('# Dual solution'):
                break  # an LP's file goes on with reduced costs under the same names: primal values only
            a_ = line.split()
            if len(a_) >= 2 and a_[0][0] == 'x':
                try:
                    vals[a_[0]] = float(a_[1])
                except ValueError:
                    pass
        return vals

    def solve(self, relax):
        """Build the program over the current candidates and solve it: the relaxation with HiGHS, or the integer
        program with SCIP started from every net's first candidate."""
        cand = self.cand
        multi = [n for n in self.movable if len(cand[n]) > 1]
        hot, const = self.hot_edges()
        eid = {e: i for i, e in enumerate(sorted(hot))}
        vid = {}
        lp, fixed = self.write_lp(relax, multi, eid, vid)
        print(f'{"relaxation" if relax else "integer program"}: {len(multi)} free nets, {len(vid)} route variables, '
              f'{len(eid)} edges that can overflow, constant {const} ({time.time() - self.t0:.0f} s)', flush=True)
        sol = self.out + ('.relax.sol' if relax else '.sol')
        if os.path.exists(sol):
            os.remove(sol)
        if not vid:
            return multi, vid, {}, eid, const
        tail = self.run_solver(relax, lp, sol, multi, vid, eid, fixed)
        print('  ' + ' | '.join(' '.join(ln.split()) for ln in tail)[:400], flush=True)
        return multi, vid, self.read_solution(sol), eid, const

    def best_move(self, n, choice, load, capd):
        """The candidate route of net n with the largest drop in overflow when it replaces the net's current one:
        (change in overflow, route index), or (1, -1) when none is better than staying."""
        cand = self.cand
        cur = cand[n][choice.get(n, 0)][0]
        best_d, best_k = 1, -1
        for k, c in enumerate(cand[n]):
            if k == choice.get(n, 0):
                continue
            new, d = c[0], 0
            for e, a_ in cur.items():
                b_ = new.get(e, 0)
                if a_ != b_:
                    over_ = load[e] - capd[e]
                    d += max(0, over_ - a_ + b_) - max(0, over_)
            for e, b_ in new.items():
                if e not in cur:
                    over_ = load[e] - capd[e]
                    d += max(0, over_ + b_) - max(0, over_)
            if d < best_d:
                best_d, best_k = d, k
        return best_d, best_k

    def switch_route(self, n, choice, k, load):
        """Moves net n to its candidate k, in choice and in the load of the edges."""
        for e, a_ in self.cand[n][choice.get(n, 0)][0].items():
            load[e] -= a_
        for e, b_ in self.cand[n][k][0].items():
            load[e] += b_
        choice[n] = k

    def local_run(self, choice, label, free, edges, capd, rng):
        """One start of the local search: sweeps until 60 sweeps without a gain or --time seconds."""
        load = {e: self.use[e] for e in edges}
        for n in self.movable:
            for e, a_ in self.cand[n][choice.get(n, 0)][0].items():
                load[e] += a_
        obj = start = sum(max(0, load[e] - capd[e]) for e in edges)
        t1, sweeps, idle, moves = time.time(), 0, 0, 0
        while idle < 60 and time.time() - t1 < self.opt['--time']:
            rng.shuffle(free)
            before = obj
            for n in free:
                best_d, best_k = self.best_move(n, choice, load, capd)
                if best_k >= 0 and (best_d < 0 or (best_d == 0 and rng.random() < 0.3)):
                    self.switch_route(n, choice, best_k, load)
                    obj += best_d
                    moves += 1
            sweeps += 1
            idle = 0 if obj < before else idle + 1
        print(f'local search from {label}: overflow on the candidates\' edges {start} -> {obj} in {sweeps} sweeps, '
              f'{moves} moves ({time.time() - t1:.0f} s)', flush=True)
        return obj, start, choice

    def local_search(self, lp_first):
        """--local: a search built for this program instead of a generic solver. From a start (the base; then the
        relaxation's heaviest route per net), sweep the free nets in random order and move each to its route with the
        largest drop in overflow; a move that leaves overflow unchanged is taken 3 times in 10 (a walk along the
        plateau), a move that raises it never. Ends after 60 sweeps without a gain or --time seconds per start.
        Returns the better end state and its overflow."""
        rng = random.Random(1)
        cand = self.cand
        free = sorted(n for n in self.movable if len(cand[n]) > 1)
        edges = set()
        for n in self.movable:
            for c in cand[n]:
                edges.update(c[0])
        capd = {e: cap_of(self.g, e) for e in edges}
        obj_b, start_b, ch_b = self.local_run({}, 'the base', free, edges, capd, rng)
        best_obj, best_ch = obj_b, ch_b
        if lp_first:
            obj_l, _, ch_l = self.local_run(dict(lp_first), 'the relaxation\'s heaviest routes', free, edges, capd, rng)
            if obj_l < best_obj:
                best_obj, best_ch = obj_l, ch_l
        return best_ch, self.base_of + best_obj - start_b

    def reduce_candidates(self, multi, vid, vals):
        """Part 206, step 1: a net whose relaxation weight sits on one route (>= 0.999) is fixed to it; a split net keeps
        the routes that carry weight, the heaviest first (the integer program's start). Returns the number of nets
        fixed and split."""
        cand = self.cand
        whole = split = 0
        for n in (multi if vals else []):
            w_ = [vals.get(vid[(n, k)], 0.0) for k in range(len(cand[n]))]
            order = sorted(range(len(w_)), key=lambda k: -w_[k])
            if w_[order[0]] >= 0.999:
                cand[n] = [cand[n][order[0]]]
                whole += 1
            else:
                cand[n] = [cand[n][k] for k in order if w_[k] > 1e-6]
                split += 1
        return whole, split

    def integer_choice(self):
        """Solves the integer program; returns the chosen route per net and its predicted overflow."""
        cand, use = self.cand, self.use
        multi, vid, vals, eid, const = self.solve(relax=False)
        chosen = {}
        for (n, k), v in vid.items():
            if vals.get(v, 0.0) > 0.5:
                chosen[n] = k
        pred = const
        tot = defaultdict(int)
        for n in self.movable:
            for e, a in cand[n][chosen.get(n, 0)][0].items():
                if e in eid:
                    tot[e] += a
        for e in eid:
            pred += max(0, use[e] + tot[e] - cap_of(self.g, e))
        return chosen, pred

    def write_route(self, chosen, pred):
        """Reports the prediction and writes the chosen routes as the output route file."""
        cand, files, out = self.cand, self.files, self.out
        from_file = defaultdict(int)
        for n in self.movable:
            from_file[cand[n][chosen.get(n, 0)][2]] += 1
        print(f'predicted overflow {pred} (base {self.base_of}); movable nets by source file: '
              + ', '.join(f'{os.path.basename(files[i])}: {from_file[i]}' for i in sorted(from_file)), flush=True)
        with open(out, 'w') as f:
            for name, block, _ in nets_of(files[0]):
                f.write(cand[name][chosen.get(name, 0)][1] if name in self.movable else block)
        print(f'wrote {out} ({time.time() - self.t0:.0f} s)')

    def run(self):
        """The whole run: base usage, window, candidates, the relaxation, then the integer program or the local search."""
        argv, cand = self.argv, self.cand
        self.base_usage()
        if not self.over:
            print('the base has no overflow')
            return
        self.make_window()
        self.collect_candidates()
        if len(self.movable) > 150000:
            print(f'{len(self.movable)} movable nets: too many for this tool (the overflow is not one hotspot)')
            return
        multi, vid, vals, eid, const = self.solve(relax=True)
        if '--relax-only' in argv:  # Part 206: the bound alone
            return
        if not vals:
            print('relaxation: no solution in the time limit; the integer program keeps every candidate', flush=True)
        lp_first = {}  # per net, the route carrying the most weight in the relaxation (the local search's second start)
        for n in (multi if vals else []):
            w_ = [vals.get(vid[(n, k)], 0.0) for k in range(len(cand[n]))]
            lp_first[n] = max(range(len(w_)), key=lambda k: w_[k])
        if '--no-reduce' in argv or '--local' in argv:  # every candidate kept, started from the base (fixing the
            vals = {}                  # relaxation's whole nets left a program SCIP ended far above the base: newblue4 486)
            print('no reduction: the integer program keeps every candidate and starts from the base', flush=True)
        whole, split = self.reduce_candidates(multi, vid, vals)
        moved = sum(1 for n in multi if len(cand[n]) == 1 and cand[n][0][2] != 0)
        print(f'relaxation: {whole} nets whole on one route ({moved} of them not the base\'s), {split} split', flush=True)
        if '--local' in argv:
            chosen, pred = self.local_search(lp_first)
        else:
            chosen, pred = self.integer_choice()
        self.write_route(chosen, pred)


def main():
    """Reads the design and runs the joint selection."""
    args, opt = parse_options(sys.argv[1:])
    gr, out, files = args[0], args[1], args[2:]
    Mix(read_gr(gr), out, files, opt, sys.argv).run()


if __name__ == '__main__':
    main()
