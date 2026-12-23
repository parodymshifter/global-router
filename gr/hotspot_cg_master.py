"""hotspot_cg_master.py -- the master program of gr/hotspot_cg.py: the linear or integer program over the candidate routes,
written in LP format and solved by HiGHS.

Split out of hotspot_cg.py (HISTORY_COST_SWEEP.md Part 286); its methods are mixed into class Hotspot."""

import os
import re
import subprocess
from collections import defaultdict

from hotspot_cg_columns import EPS



def read_solution(sol, hot):
    """HiGHS's solution file: the edge prices (the duals), the column values, the objective and the margin units."""
    pi, x = defaultdict(float), {}
    obj = None
    section = 0
    margin = 0.0
    if not os.path.exists(sol):
        return pi, x, obj, margin
    for line in open(sol):
        if line.startswith('# Dual solution'):
            section = 2
        elif line.startswith('# Primal solution'):
            section = 1
        elif line.startswith('# Basis'):
            break
        a = line.split()
        if len(a) == 2 and a[0] == 'Objective' and section == 1:
            obj = float(a[1])
        elif len(a) == 2 and a[0][0] in 'xchqm' and a[0][1:2].isdigit():
            try:
                v = float(a[1])
            except ValueError:
                continue
            if section == 1 and a[0][0] == 'x':
                x[a[0]] = v
            elif section == 1 and a[0][0] == 'q':
                margin += v
            elif section == 2 and a[0][0] == 'm' or section == 2 and a[0][0] == 'c':
                pi[hot[int(a[0][1:])]] += min(1.0, abs(v))
            elif section == 2 and a[0][0] == 'h':
                pi[hot[int(a[0][1:])]] += 0.5 * min(1.0, abs(v))
    return pi, x, obj, margin

class Master:
    """The master program of column generation; the state it reads is Hotspot's."""

    def program(self, free, choice, integer, tag, limit=None):
        """Minimise the exact 2D overflow over the nets in `free` (name -> list of allowed column indices); every
        other net sits on choice.get(net, 0). The relaxation (integer False: interior point with crossover; returns
        the edge prices) or the integer program (HiGHS's branch and bound). Returns (overflow of the whole design in
        this model, prices, {net: {column: weight}}, status, rows, columns)."""
        load, hot, eid, const = self.program_loads(free, choice)
        lp, sol = f'{self.prefix}.{tag}.lp', f'{self.prefix}.{tag}.sol'
        names = self.write_lp(lp, free, eid, load, integer)
        if os.path.exists(sol):
            os.remove(sol)
        status = self.run_highs(lp, sol, integer, limit)
        pi, x, obj, margin = read_solution(sol, hot)
        os.remove(lp)
        weights = defaultdict(dict)
        tie = 0.0  # the wirelength tie-break's share of the objective: not overflow
        for (n, k), v in names.items():
            weights[n][k] = x.get(v, 0.0)
            tie += EPS * self.cols[n][k][1] * weights[n][k]
        self.program_margin = margin  # units of the mix inside the margin (reported, not part of the overflow)
        return (None if obj is None or not x else obj + const - tie - self.spare_w * margin), dict(pi), weights, status, len(hot), len(names)

    def most_demand(self, n, ks):
        """The most that net n can add to each edge over its columns ks."""
        most = {}
        for k in ks:
            for e, a in self.cols[n][k][0].items():
                most[e] = max(a, most.get(e, 0))
        return most

    def program_loads(self, free, choice):
        """The demand of the nets that do not move, the edges the free nets could overflow (hot) with their index, and
        the constant part of the objective."""
        load = defaultdict(int)   # demand of the nets that do not move
        worst = defaultdict(int)  # the most the free nets could add
        for n in self.nets:
            total, add = (worst, self.most_demand(n, free[n])) if n in free else (load, self.cols[n][choice.get(n, 0)][0])
            for e, a in add.items():
                total[e] += a
        hot = sorted(e for e, a in worst.items() if load[e] + a > self.edge_info(e)[0] - self.spare)
        eid = {e: i for i, e in enumerate(hot)}
        const = float(self.of_out) + sum(self.edge_info(e)[2] for e in self.fix_edges)
        const += sum(self.cost_e(e, u) for e, u in load.items() if e not in eid)
        return load, hot, eid, const

    def write_lp(self, lp, free, eid, load, integer):
        """Writes the program in LP format; returns {(net, column): variable name}."""
        rows = defaultdict(list)
        names = {}
        with open(lp, 'w') as f:
            self.lp_objective(f, free, eid, names, rows)
            self.lp_constraints(f, free, eid, load, rows)
            f.write('Bounds\n')
            for i in eid.values():
                f.write(f' o{i} >= 0\n')
                if self.spare:
                    f.write(f' q{i} >= 0\n')
            if integer:
                f.write('Binary\n')
                for v in names.values():
                    f.write(f' {v}\n')
            f.write('End\n')
        return names

    def lp_objective(self, f, free, eid, names, rows):
        """The objective: the overflow variables (and the margin units), then each column's wirelength tie-break; fills
        names and rows."""
        f.write('Minimize\n obj:')
        for i in eid.values():
            f.write(f' + o{i}')
            if self.spare:
                f.write(f' + {self.spare_w} q{i}')
        for ni, n in enumerate(sorted(free)):
            for k in free[n]:
                c = self.cols[n][k]
                v = names[(n, k)] = f'x{ni}_{k}'
                for e in [e for e in c[0] if e in eid]:
                    rows[eid[e]].append((c[0][e], v))
                f.write(f' + {EPS * c[1]:.6f} {v}')
            f.write('\n')

    def lp_constraints(self, f, free, eid, load, rows):
        """The constraints: per edge the overflow from the load and the chosen columns (with the half-cost and margin
        rows), and per net one column."""
        spare = self.spare
        f.write('Subject To\n')
        for e, i in eid.items():
            T, M, _ = self.edge_info(e)
            f.write(f' c{i}: o{i}' + ''.join(f' - {a} {v}' for a, v in rows[i]) + f' >= {load[e] - T - M}\n')
            if M > 0:
                f.write(f' h{i}: o{i}' + ''.join(f' - {0.5 * a} {v}' for a, v in rows[i]) + f' >= {0.5 * (load[e] - T)}\n')
            if spare:  # q: the units used inside the margin (the last `spare` units below capacity, and beyond)
                f.write(f' m{i}: q{i}' + ''.join(f' - {a} {v}' for a, v in rows[i]) + f' >= {load[e] - T + spare}\n')
        for ni, n in enumerate(sorted(free)):
            f.write(f' s{ni}:' + ''.join(f' + x{ni}_{k}' for k in free[n]) + ' = 1\n')

    def run_highs(self, lp, sol, integer, limit):
        """Runs HiGHS on the program (the relaxation by interior point, or the integer program); returns its status."""
        cmd = ['highs', '--time_limit', str(limit or self.opt['--time']), '--solution_file', sol]
        r = subprocess.run(cmd + ([] if integer else ['--solver', 'ipm']) + [lp], capture_output=True, text=True)
        out_ = r.stdout.splitlines()
        return next((' '.join(ln.split()) for ln in out_ if 'Model status' in ln), None) or \
            ' | '.join(' '.join(ln.split()) for ln in out_ if re.search(r'^\s*(Status|Primal bound|Dual bound)', ln)) or 'no status'

