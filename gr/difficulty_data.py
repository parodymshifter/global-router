#!/usr/bin/env python3
"""difficulty_data.py -- join the routability predictors (routability.cpp, one line per design) with the
routing outcomes recorded for each design, into one JSON file for the difficulty explorer page
(HISTORY_COST_SWEEP.md Part 130). Standard library only.

  python3 gr/difficulty_data.py FEATURES.txt ROUTE25.txt OUT.json [NETTIMES.txt] [--floors FLOORS.txt]

Outcomes, per design (None where a set has no such measure):
  detour        routed 2D wire length (GCell steps) / total Steiner tree length of every net -- comparable
                across the three contests
  runtime_knet  router wall time per 1000 nets, seconds (each contest's own standard settings)
  runtime_mstep router wall time per million GCell steps of Steiner tree length (all nets), seconds
  over_share    ISPD 2008: overflowed edges / all 2D edges; ISPD 2024: GCells over capacity / all GCells
  overflow      ISPD 2008 total overflow (the contest's first ranking key)
  of_share      ISPD 2024 / 2025: the overflow term's share of the contest score (falls as wire length grows, so
                it tracks density as much as congestion)
  of_knet       ISPD 2024 / 2025: the overflow term per 1000 nets -- the cleaner congestion outcome
  score_knet    ISPD 2024 / 2025: contest score per 1000 nets
  nt_*          (with NETTIMES.txt, Part 131) per-net routing time: mean, coefficient of variation, percentiles,
                slowest 1%'s share, time per Steiner step (mean, CV), log time-length correlation, stage shares
                (CPU time per thread since Part 133; Part 131's elapsed-time numbers were wrong)
  cpu_knet, cpu_mstep  (Part 133) CPU time per 1000 nets / per million Steiner steps -- unlike wall time it
                does not count time asleep or waiting for a core
  of_gcell      (Part 133) ISPD 2024 / 2025: the overflow term per GCell (per-net normalization made dense
                designs, with many short nets, look uncongested)
  wns, tns_ep, power  (Part 133) ISPD 2025: timing and power of the unbiased route (the contest's OpenROAD),
                TNS per contest endpoint (registers + outputs)
  loop_gain     ISPD 2025: the timing loop's score improvement over the unbiased route -- since Atlas v7 the
                current flow's (Part 188's `--refine 2` loops, Part 189's for mempool_cluster); Part 134's before
  of_floor_share  (Atlas v7, Part 189) ISPD 2024 / 2025: the idle-GCell floor (the overflow cost an empty
                solution pays, `p189/g24_floor` on the .cap; FLOORS.txt lines set= design= floor=) over the
                unbiased route's overflow cost -- the part of the overflow term no route can remove
  of_excess_gcell (Atlas v7) the overflow cost above that floor, per GCell: the changeable congestion
Sources: ISPD 2008 -- Part 133's re-measurement runs (pd39route, the 2008 standard @fast08, routes
byte-identical to Part 124's); ISPD 2024 -- Part 123's pd39route runs; ISPD 2025 -- ROUTE25.txt (pd39route,
the 2024 standard, scored by the contest evaluator), Part 133's OpenROAD scores, Part 188's timing loops;
the two 2025 mempool_cluster designs (Atlas v7) -- Part 189's loops: the unbiased route (base.route.xz, pd39route.p186,
the same 2024 settings), its evaluator output and 2D wire length (`p189/atlas7/<set>.eval`, `.steps_dbu`), its
OpenROAD scores and the loop's gain (`p189/results.<set>/loop.tsv`); no per-net times.
"""
import json
import os
import re
import sys

RUNS = os.path.expanduser('~/Code/GlobalRouterRuns/runs')
BENCH = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bench')


def kv(line):
    """The key=value words of a line as a dictionary, numbers as floats."""
    out = {}
    for tok in line.split():
        if '=' in tok:
            k, v = tok.split('=', 1)
            try:
                out[k] = float(v)
            except ValueError:
                out[k] = v
    return out


def read_text(path):
    """The file's text, or an empty string if it cannot be read."""
    try:
        return open(path, errors='replace').read()
    except OSError:
        return ''


def num(pattern, text):
    """The number the pattern's first group finds in the text, or None."""
    m = re.search(pattern, text, re.MULTILINE)
    return float(m.group(1)) if m else None


def routed_steps(path, dbu_per_step=None):
    """Wire length of a 2024 / 2025 solution in GCell steps: every segment whose two ends share a layer
    (2024: GCell coordinates; 2025: DEF units, divided by the GCell size)."""
    import subprocess
    if not os.path.exists(path):
        return None
    cat = ['xz', '-dc', path] if path.endswith('.xz') else ['cat', path]
    awk = 'NF==6 && $3==$6 {w += ($4>$1?$4-$1:$1-$4) + ($5>$2?$5-$2:$2-$5)} END {printf "%.0f", w}'
    p1 = subprocess.Popen(cat, stdout=subprocess.PIPE)
    out = subprocess.run(['awk', awk], stdin=p1.stdout, capture_output=True, text=True).stdout
    p1.wait()
    w = float(out or 0)
    return w / dbu_per_step if dbu_per_step else w


def cpu_of(path):
    """user + system seconds from a /usr/bin/time -l (.time) or time -p (.err) output."""
    t = read_text(path)
    m = re.search(r'([\d.]+) real\s+([\d.]+) user\s+([\d.]+) sys', t)
    if m:
        return float(m.group(2)) + float(m.group(3))
    u, sy = num(r'^user ([\d.]+)$', t), num(r'^sys ([\d.]+)$', t)
    return u + sy if u is not None and sy is not None else None


P133 = os.path.expanduser('~/Code/GlobalRouterRuns/p133')
P134 = os.path.expanduser('~/Code/GlobalRouterRuns/p134')
P188 = os.path.expanduser('~/Code/GlobalRouterRuns/p188')
P189 = os.path.expanduser('~/Code/GlobalRouterRuns/p189')


def cluster25(which):
    """Atlas v7: the 2025 mempool_cluster designs, from Part 189's loops (see the header)."""
    ev = read_text(os.path.join(P189, 'atlas7', f'{which}.eval'))
    loop = read_text(os.path.join(P189, f'results.{which}', 'loop.tsv'))
    base = next((ln.split('\t') for ln in loop.splitlines() if ln.startswith('base\t')), None)
    ep = num(r'endpoints (\d+)', loop)
    gain = num(r'^# best \S+ delta ([-+\d.]+)', loop)
    steps = num(r'^(\d+)$', read_text(os.path.join(P189, 'atlas7', f'{which}.steps_dbu')))
    rec = dict(opens=num(r'open nets : (\d+)', ev), wl_cost=num(r'^wirelength cost ([\d.]+)', ev),
               via_cost=num(r'^via cost ([\d.]+)', ev), of_cost=num(r'^overflow cost ([\d.]+)', ev),
               cost=num(r'^total cost ([\d.]+)', ev))
    sta = dict(wns=float(base[3]) if base else None, tns_ep=float(base[4]) / ep if base and ep else None,
               power=float(base[5]) if base else None, loop_gain=-gain if gain is not None else None)
    return rec, sta, steps, os.path.join(P189, f'results.{which}', 'base.err')


def sta_of(s, n):
    """The unbiased route's OpenROAD scores (Part 133) and the contest endpoint count (Part 134's loop)."""
    which = s.replace('ispd25', '')
    cands = [os.path.join(P133, 's25', f'{which}.{n}.base.sta')] + (
        [os.path.join(P133, 'd3', 'base.sta' if n == 'ariane' else f'{n}.base.sta')] if which == 'visible' else [])
    t = next((read_text(c) for c in cands if os.path.exists(c)), '')
    loop = read_text(os.path.join(P134, f'bt.{which}.{n}', 'loop.tsv')) or read_text(os.path.join(P134, f'{which}.{n}', 'loop.tsv'))
    ep = num(r'endpoints (\d+)', loop)
    gain = num(r'^# best \S+ delta ([-+\d.]+)', read_text(os.path.join(P188, f'rf.{which}.{n}', 'refine.tsv')))
    if gain is None:  # before Part 188's loops
        gain = num(r'^# best \S+ delta ([-+\d.]+)', loop)
    wns, tns = num(r'^wns (\S+)', t), num(r'^tns (\S+)', t)
    pw = re.search(r'^Total\s+\S+\s+\S+\s+\S+\s+(\S+)', t, re.MULTILINE)
    return dict(wns=wns, tns_ep=tns / ep if tns is not None and ep else None, power=float(pw.group(1)) if pw else None,
                loop_gain=-gain if gain is not None else None)


def cap_header(cap):
    """From a .cap header: the unit length cost and the median pitch."""
    with open(cap) as f:
        f.readline()
        unit_len = float(f.readline().split()[0])
        pitches = [int(x) for x in f.readline().split()]
    pitches.sort()
    return unit_len, pitches[len(pitches) // 2]


def set_cpu(o, cpu, r):
    """CPU time per 1000 nets and per million Steiner steps."""
    o['cpu_knet'] = cpu / r['nets_all'] * 1000 if cpu else None
    o['cpu_mstep'] = cpu / r['rsmt_total'] * 1e6 if cpu and r['rsmt_total'] else None


def set_runtime(o, t, r):
    """Wall time per 1000 nets and per million Steiner steps."""
    o['runtime_knet'] = t / r['nets_all'] * 1000 if t else None
    o['runtime_mstep'] = t / r['rsmt_total'] * 1e6 if t and r['rsmt_total'] else None


def outcome_ispd08(o, r):
    """ISPD 2008: the recorded verify, summary and time files of the p133nt run."""
    rsmt_total = r['rsmt_total']
    base = os.path.join(RUNS, 'p133nt', f'p133nt_{r["design"]}')
    v, summ = read_text(base + '.verify'), read_text(base + '.summary')
    set_cpu(o, cpu_of(base + '.time'), r)
    wl = num(r'^\s*wirelength\s+(\d+)', v)
    edges = (num(r'^\s*h edges\s+(\d+)', v) or 0) + (num(r'^\s*v edges\s+(\d+)', v) or 0)
    o['detour'] = wl / rsmt_total if wl and rsmt_total else None
    o['overflow'] = num(r'^\s*total overflow\s+(\d+)', v)
    oe = num(r'^\s*overflowed edges\s+(\d+)', v)
    o['over_share'] = oe / edges if oe is not None and edges else None
    set_runtime(o, num(r'real_s=([\d.]+)', summ), r)
    o['source'] = os.path.basename(base)


def outcome_ispd24(o, r, floors):
    """ISPD 2024: the recorded summary, g24 verify and time files of the p123 run."""
    s, n, rsmt_total = r['set'], r['design'], r['rsmt_total']
    base = os.path.join(RUNS, 'p123', f'p123_pd39_{n}')
    summ, ver = read_text(base + '.summary'), read_text(base + '.g24verify')
    steps = routed_steps(base + '.g24sol.xz')
    o['detour'] = steps / rsmt_total if steps and rsmt_total else None
    over = num(r'(\d+) GCells over capacity', ver)
    o['over_share'] = over / r['tiles'] if over is not None else None
    cost, of = num(r' cost=([\d.]+)', summ), num(r'of_cost=([\d.]+)', summ)
    o['of_share'] = of / cost if cost and of is not None else None
    o['of_knet'] = of / r['nets_all'] * 1000 if of is not None else None
    o['of_gcell'] = of / r['tiles'] if of is not None else None
    fl = floors.get((s, n))
    o['of_floor_share'] = fl / of if fl is not None and of else None
    o['of_excess_gcell'] = (of - fl) / r['tiles'] if fl is not None and of is not None else None
    o['score_knet'] = cost / r['nets_all'] * 1000 if cost else None
    set_cpu(o, cpu_of(base + '.time'), r)
    set_runtime(o, num(r'real_s=([\d.]+)', summ), r)
    o['source'] = os.path.basename(base)


def outcome_cluster25(o, r, floors):
    """ISPD 2025 mempool_cluster (Atlas v7): the Part 189 loop's base route."""
    s, n, rsmt_total = r['set'], r['design'], r['rsmt_total']
    which = s.replace('ispd25', '')
    d, st, steps_dbu, err = cluster25(which)
    unit_len, pitch = cap_header(os.path.join(BENCH, 'ispd25', 'ISPD2025_benchmarks', which, n, n + '.cap'))
    o['detour'] = steps_dbu / pitch / rsmt_total if steps_dbu and rsmt_total else None
    if d['cost']:
        o['of_share'] = d['of_cost'] / d['cost']
        o['of_knet'] = d['of_cost'] / r['nets_all'] * 1000
        o['of_gcell'] = d['of_cost'] / r['tiles']
        o['score_knet'] = d['cost'] / r['nets_all'] * 1000
        fl = floors.get((s, n))
        o['of_floor_share'] = fl / d['of_cost'] if fl is not None else None
        o['of_excess_gcell'] = (d['of_cost'] - fl) / r['tiles'] if fl is not None else None
    set_cpu(o, cpu_of(err), r)
    o.update(st)
    set_runtime(o, num(r'([\d.]+) real', read_text(err)), r)
    o['opens'] = d['opens']
    o['source'] = 'p189 loop base'


def outcome_route25(o, r, d, floors):
    """ISPD 2025 (Part 130's route25 run): the contest's own score fields and the recorded route."""
    s, n, rsmt_total = r['set'], r['design'], r['rsmt_total']
    which = s.replace('ispd25', '')
    unit_len, pitch = cap_header(os.path.join(BENCH, 'ispd25', 'ISPD2025_benchmarks', which, n, n + '.cap'))
    rp = os.path.expanduser(f'~/Code/GlobalRouterRuns/p130/{which}.{n}.route')
    steps = routed_steps(rp if os.path.exists(rp) else rp + '.xz', pitch)  # archive_compact.py xz's them
    o['detour'] = steps / rsmt_total if steps and rsmt_total else None
    o['of_share'] = d['of_cost'] / d['cost'] if d.get('cost') else None
    o['of_knet'] = d['of_cost'] / r['nets_all'] * 1000 if d.get('of_cost') is not None else None
    o['of_gcell'] = d['of_cost'] / r['tiles'] if d.get('of_cost') is not None else None
    fl = floors.get((s, n))
    o['of_floor_share'] = fl / d['of_cost'] if fl is not None and d.get('of_cost') else None
    o['of_excess_gcell'] = (d['of_cost'] - fl) / r['tiles'] if fl is not None and d.get('of_cost') is not None else None
    err = os.path.expanduser(f'~/Code/GlobalRouterRuns/p130/{which}.{n}.err')
    set_cpu(o, cpu_of(err), r)
    o.update(sta_of(s, n))
    o['score_knet'] = d['cost'] / r['nets_all'] * 1000 if d.get('cost') else None
    set_runtime(o, num(r'^real ([\d.]+)$', read_text(err)), r)
    o['opens'] = d.get('opens')
    o['source'] = 'p130 route25'


def read_floors(args):
    """Removes --floors FILE from args; returns {(set, design): floor} from it (empty without the option)."""
    floors = {}
    if '--floors' in args:
        i = args.index('--floors')
        for line in open(args[i + 1]):
            if line.startswith('set='):
                d = kv(line)
                floors[(d['set'], d['design'])] = d['floor']
        del args[i:i + 2]
    return floors


def read_records(path, join_lines=False):
    """The set= records of a file keyed by (set, design); a record may span lines (join_lines)."""
    recs = {}
    if join_lines:
        for rec in re.split(r'(?=set=)', open(path).read()):
            if rec.startswith('set='):
                d = kv(rec.replace('\n', ' '))
                recs[(d['set'], d['design'])] = d
    else:
        for line in open(path):
            if line.startswith('set='):
                d = kv(line)
                recs[(d['set'], d['design'])] = d
    return recs


def outcome_of(r, r25, floors):
    """The outcome record of one design, by its contest."""
    s, n = r['set'], r['design']
    o = dict(detour=None, runtime_knet=None, runtime_mstep=None, over_share=None, overflow=None, of_share=None, of_knet=None,
             score_knet=None, cpu_knet=None, cpu_mstep=None, of_gcell=None, wns=None, tns_ep=None, power=None, loop_gain=None,
             of_floor_share=None, of_excess_gcell=None)
    if s == 'ispd08':
        outcome_ispd08(o, r)
    elif s == 'ispd24':
        outcome_ispd24(o, r, floors)
    elif n == 'mempool_cluster':  # ISPD 2025, Atlas v7
        outcome_cluster25(o, r, floors)
    elif r25.get((s, n)):
        outcome_route25(o, r, r25[(s, n)], floors)
    return o


def main():
    """Joins the features with each design's recorded outcomes and writes the JSON for the explorer page."""
    args = sys.argv[1:]
    floors = read_floors(args)
    sys.argv = sys.argv[:1] + args
    feats, route25 = sys.argv[1], sys.argv[2]
    rows = []
    for line in open(feats):
        if not line.startswith('set=') or 'skipped=' in line:
            continue
        rows.append(kv(line))
    r25 = read_records(route25, join_lines=True)
    nt = read_records(sys.argv[4]) if len(sys.argv) > 4 and os.path.exists(sys.argv[4]) else {}
    for r in rows:
        o = outcome_of(r, r25, floors)
        if (r['set'], r['design']) in nt:
            o.update({k: v for k, v in nt[(r['set'], r['design'])].items() if k.startswith('nt_')})
        r['outcome'] = o
    json.dump(rows, open(sys.argv[3], 'w'), indent=1)
    print(f'{len(rows)} designs -> {sys.argv[3]}')


if __name__ == '__main__':
    main()
