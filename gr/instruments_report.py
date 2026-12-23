#!/usr/bin/env python3
"""instruments_report.py -- turn an Apple Instruments trace of a router run into a per-stage report
(HISTORY_COST_SWEEP.md Part 126).

Reads the Time Profiler samples and the router's stage markers (gr/signpost.h, GR_SIGNPOSTS=1) through
`xctrace export`, assigns every sample to the stage it fell in, and prints, as Markdown:
  - per stage: wall time, CPU time, average busy threads (CPU / wall), the share on performance cores,
    and the rounds seen (slow tier, region stage);
  - per stage and for the whole run: the functions with the most self time (where the CPU actually
    was), and the router functions with the most inclusive time (what they and their callees cost).

  python3 gr/instruments_report.py run.trace [--top N] [--process NAME] > run.report.md

Samples are 1 ms Time Profiler ticks per running thread, so CPU time is the count of running samples
times their weight; "busy threads" is that CPU time over the stage's wall time.
"""
import argparse
import bisect
import collections
import re
import subprocess
import sys
import xml.etree.ElementTree as ET


def export(trace, schema):
    """Exports one table of the trace as XML."""
    xp = f'/trace-toc/run[@number="1"]/data/table[@schema="{schema}"]'
    out = subprocess.run(['xcrun', 'xctrace', 'export', '--input', trace, '--xpath', xp],
                         capture_output=True, check=True)
    return out.stdout


BY_ID: dict[str, ET.Element] = {}


def rows(xml_bytes):
    """Yield each <row> as a list of resolved child elements (xctrace writes a value once with an id
    and later as ref="id"; nested elements such as backtrace frames do the same)."""
    BY_ID.clear()
    root = ET.fromstring(xml_bytes)

    def index(e):
        """Notes an element and all below it by their id."""
        i = e.get('id')
        if i is not None:
            BY_ID[i] = e
        for c in e:
            index(c)

    for node in root.iter('node'):
        for row in node.iter('row'):
            index(row)
            yield [resolve(c) for c in row]


def resolve(e):
    """The element itself, or the one it refers to."""
    r = e.get('ref')
    return BY_ID[r] if r is not None else e


def closing_paren(name, i):
    """The index of the ')' that closes the '(' at i; the end of the name if there is none."""
    depth = 0
    for j in range(i, len(name)):
        if name[j] == '(':
            depth += 1
        elif name[j] == ')':
            depth -= 1
            if depth == 0:
                return j
    return len(name)


def short(name):
    """A readable C++ name: no std::__1::, no ABI tags, argument lists shown as (...)."""
    name = name.replace('std::__1::', 'std::')
    name = re.sub(r'\[abi:[^\]]*\]', '', name)
    out, depth_angle, i = [], 0, 0
    while i < len(name):
        c = name[i]
        if c == '<':
            depth_angle += 1
        elif c == '>':
            depth_angle = max(0, depth_angle - 1)
        if c == '(' and depth_angle == 0 and not name.startswith('()', i) and not name.startswith('(anonymous', i):
            j = closing_paren(name, i)
            out.append('(...)' if j > i + 1 else '()')
            i = j + 1
            continue
        out.append(c)
        i += 1
    s = ''.join(out)
    return s if len(s) <= 100 else s[:97] + '...'


def text_int(e):
    """The element's text as an integer, 0 if it has none."""
    try:
        return int(e.text)
    except (TypeError, ValueError):
        return 0


BINARIES: dict[str | None, tuple[str | None, str | None]] = {}  # name -> (path, load address), from the frames' binary elements


def frames(bt):
    """The function names of a backtrace, innermost first; notes each binary seen."""
    out = []
    for f in bt:
        f = resolve(f)
        if f.tag != 'frame':
            continue
        name = f.get('name') or f.get('addr') or '?'
        b = f.find('binary')
        if b is not None:
            b = resolve(b)
            if b.get('name') and b.get('path') and b.get('load-addr'):
                BINARIES.setdefault(b.get('name'), (b.get('path'), b.get('load-addr')))
        out.append((name, b.get('name') if b is not None and b.get('name') else '', f.get('addr') or ''))
    return out


def line_profile(samples, binary, substr, top):
    """Self time by source line inside functions whose name contains `substr` (the leaf frame's
    address, symbolicated with atos; needs a binary built with -g and its .dSYM beside it)."""
    if binary not in BINARIES:
        return None
    path, load = BINARIES[binary]
    weights = collections.Counter()
    for _t, _thread, _pcore, w, fr, _ in samples:
        name, b, addr = fr[0]
        if b == binary and substr in name and addr:
            weights[addr] += w
    if not weights:
        return []
    addrs = list(weights)
    lines = collections.Counter()
    for i in range(0, len(addrs), 500):
        chunk = addrs[i:i + 500]
        out = subprocess.run(['atos', '-o', path, '-l', load] + chunk, capture_output=True, text=True).stdout
        for addr, sym in zip(chunk, out.splitlines()):
            m = re.search(r'\(([^()]+:\d+)\)\s*$', sym)
            lines[m.group(1) if m else '(no line info)'] += weights[addr]
    return lines.most_common(top)


def parse_args():
    """The command line."""
    ap = argparse.ArgumentParser()
    ap.add_argument('trace')
    ap.add_argument('--top', type=int, default=8)
    ap.add_argument('--process', default='', help='process name prefix (default: the busiest process)')
    ap.add_argument('--lines', default='', help='also break down self time by source line inside functions '
                    'whose name contains this text (build with -g and run dsymutil)')
    return ap.parse_args()


def read_samples(trace):
    """The Time Profiler's running samples: (time ns, thread, P core?, weight ns, frames leaf first, process), and the
    CPU time per process."""
    samples = []
    procs = collections.Counter()
    for r in rows(export(trace, 'time-profile')):
        t = text_int(r[0])
        thread = r[1].get('fmt', '')
        proc = r[2].get('fmt', '')
        core = r[3].get('fmt', '')
        state = r[4].get('fmt', '')
        w = text_int(r[5])
        bt = r[6] if len(r) > 6 else None
        if state != 'Running' or bt is None:
            continue
        fr = frames(bt)
        if not fr:  # no backtrace recorded for this tick
            fr = [('(no backtrace)', '', '')]
        samples.append((t, thread, 'P Core' in core, w, fr, proc))
        procs[proc] += w
    return samples, procs


def read_marks(trace):
    """Yields each marker once: (time, identifier, kind, name, message); the export lists each more than once."""
    seen = set()
    for r in rows(export(trace, 'os-signpost')):
        cols = {c.tag: c for c in r}
        name = cols.get('signpost-name')
        if name is None:
            continue
        mark = (text_int(cols['event-time']),
                cols['os-signpost-identifier'].get('fmt', '') if 'os-signpost-identifier' in cols else '',
                cols['event-type'].get('fmt', ''), name.get('fmt'),
                cols['os-log-metadata'].get('fmt', '') if 'os-log-metadata' in cols else '')
        if mark not in seen:
            seen.add(mark)
            yield mark


def read_stages(trace, t0, t1):
    """Stage intervals [begin, end, name] from the markers (Begin/End pairs by identifier; the End carries the name),
    and the round events (time, text). Without markers the whole run is one stage."""
    begins, stages, events = {}, [], []
    try:
        for t, ident, kind, name, msg in read_marks(trace):
            if name == 'stage' and kind == 'Begin':
                begins[ident] = t
            elif name == 'stage' and kind == 'End':
                stages.append([begins.pop(ident, None), t, msg])
            elif name == 'round':
                events.append((t, msg.rsplit(' ', 1)[0] if ' ' in msg else msg))
    except subprocess.CalledProcessError:
        pass
    stages.sort(key=lambda s: s[1])
    prev = t0
    for s in stages:
        if s[0] is None:  # began before the recording caught markers: from the previous end
            s[0] = prev
        prev = s[1]
    if not stages:
        stages = [[t0, t1, '(whole run; no stage markers -- set GR_SIGNPOSTS=1)']]
    elif t1 > stages[-1][1]:
        stages.append([stages[-1][1], t1, '(after the last marker)'])
    return stages, events


def assign_samples(samples, stages, binary):
    """Per stage and for the whole run ('__all__'): CPU time, P-core time, threads, self time and inclusive time."""
    ends = [s[1] for s in stages]
    per = collections.defaultdict(lambda: {'cpu': 0, 'p': 0, 'self': collections.Counter(),
                                          'incl': collections.Counter(), 'threads': set()})
    total = per['__all__']
    for t, thread, pcore, w, fr, _ in samples:
        leaf, lb, _ = fr[0]
        self_name = short(leaf) if lb == binary else f'{short(leaf)}  [{lb}]'
        inclusive = dict.fromkeys(short(name) for name, b, _ in fr if b == binary)  # each name once, in order
        k = min(bisect.bisect_left(ends, t), len(stages) - 1)
        for d in (per[k], total):
            d['cpu'] += w
            d['p'] += w if pcore else 0
            d['threads'].add(thread)
            d['self'][self_name] += w
            for n in inclusive:
                d['incl'][n] += w
    return per


def read_topdown(trace, proc, ends, nstages):
    """CPU Counters template: Apple's top-down split of cycles per 1 ms slice -- useful (retiring), processing (back-end
    stalls, where memory waits show), delivery (front-end), discarded (bad speculation). Absent from Time Profiler traces."""
    topdown = collections.defaultdict(collections.Counter)
    try:
        for r in rows(export(trace, 'MetricAggregationForProcess')):
            # columns by position: start time, duration, process, int value, decimal value, metric name
            if len(r) < 6 or r[2].get('fmt') != proc:
                continue
            name = r[5].get('fmt', '')
            if name not in ('useful', 'processing', 'delivery', 'discarded'):
                continue
            try:
                v = float(r[4].text)
            except (TypeError, ValueError):
                continue
            t = text_int(r[0])
            topdown[min(bisect.bisect_left(ends, t), nstages - 1)][name] += v
            topdown['__all__'][name] += v
    except subprocess.CalledProcessError:
        pass
    return topdown


def ms(ns):
    """Nanoseconds as seconds (the report's unit)."""
    return ns / 1e9


def print_stage_table(trace_name, proc, samples, stages, per, rounds, t0, t1):
    """The report's heading and the per-stage table with its total row."""
    total = per['__all__']
    print(f'# Instruments report: {trace_name}\n')
    print(f'Process `{proc}`, {len(samples)} running samples, {ms(t1 - t0):.1f} s sampled.\n')
    print('| stage | wall s | CPU s | busy threads | P-core share | threads seen | rounds |')
    print('|---|---|---|---|---|---|---|')
    for k, (b, e, name) in enumerate(stages):
        d = per[k]
        wall = max(e - b, 1)
        rd = ', '.join(f'{n} {w}' for w, n in rounds[k].items()) or '-'
        share = f'{100 * d["p"] / d["cpu"]:.0f}%' if d['cpu'] else '-'
        print(f'| {name} | {ms(wall):.2f} | {ms(d["cpu"]):.2f} | {d["cpu"] / wall:.2f} | {share} | '
              f'{len(d["threads"])} | {rd} |')
    allwall = max(t1 - t0, 1)
    print(f'| **total** | {ms(allwall):.2f} | {ms(total["cpu"]):.2f} | {total["cpu"] / allwall:.2f} | '
          f'{100 * total["p"] / max(total["cpu"], 1):.0f}% | {len(total["threads"])} | |\n')


def print_table(title, counter, cpu, top):
    """One table of the functions with the most time."""
    print(f'**{title}**\n')
    print('| function | s | share |')
    print('|---|---|---|')
    for name, w in counter.most_common(top):
        print(f'| `{name}` | {ms(w):.2f} | {100 * w / max(cpu, 1):.1f}% |')
    print()


def print_topdown(topdown, stages):
    """Where the cycles went, per stage and in total."""
    if not topdown:
        return
    print('**Where the cycles went** (CPU Counters, top-down; "processing" is back-end stalls,')
    print('where waiting on memory shows up)\n')
    print('| stage | useful | processing (back end) | delivery (front end) | discarded |')
    print('|---|---|---|---|---|')
    keys = [(k, stages[k][2]) for k in range(len(stages))] + [('__all__', '**total**')]
    for k, name in keys:
        c = topdown.get(k)
        tot = sum(c.values()) if c else 0
        if not tot:
            continue
        print(f'| {name} | ' + ' | '.join(f'{100 * c[m] / tot:.0f}%' for m in
                                         ('useful', 'processing', 'delivery', 'discarded')) + ' |')
    print()


def print_line_profile(a, samples, binary):
    """Self time by source line inside the functions matching --lines."""
    lp = line_profile(samples, binary, a.lines, max(a.top, 25))
    print(f'## Self time by source line in functions matching `{a.lines}`\n')
    if lp is None:
        print('(binary not found in the trace)\n')
        return
    tot = sum(w for _, w in lp) or 1
    print('| line | s | share of these |')
    print('|---|---|---|')
    for ln, w in lp:
        print(f'| {ln} | {ms(w):.2f} | {100 * w / tot:.1f}% |')
    print()


def print_stages(stages, per, top):
    """Prints the tables of every stage that took at least 2% of the CPU time."""
    print('## By stage\n')
    for k, (b, e, name) in enumerate(stages):
        d = per[k]
        if d['cpu'] < 0.02 * per['__all__']['cpu']:
            continue
        print(f'### {name} ({ms(e - b):.2f} s wall, {ms(d["cpu"]):.2f} s CPU)\n')
        print_table('Self time', d['self'], d['cpu'], top)
        print_table('Inclusive, router functions', d['incl'], d['cpu'], top)


def main():
    """Reads the trace and prints the per-stage report, the whole-run tables and each stage's tables."""
    a = parse_args()
    samples, procs = read_samples(a.trace)  # (time ns, thread, P core?, weight ns, frames leaf first, process)
    if not samples:
        sys.exit('no running samples in ' + a.trace)
    proc = next((p for p in procs if p.startswith(a.process)), None) if a.process else procs.most_common(1)[0][0]
    samples = [s for s in samples if s[5] == proc]
    samples.sort()
    binary = proc.split(' (')[0]
    t0, t1 = samples[0][0], samples[-1][0]
    stages, events = read_stages(a.trace, t0, t1)
    ends = [s[1] for s in stages]
    per = assign_samples(samples, stages, binary)
    total = per['__all__']
    topdown = read_topdown(a.trace, proc, ends, len(stages))
    rounds = collections.defaultdict(collections.Counter)
    for t, what in events:
        rounds[min(bisect.bisect_left(ends, t), len(stages) - 1)][what] += 1
    print_stage_table(a.trace, proc, samples, stages, per, rounds, t0, t1)
    print_topdown(topdown, stages)
    print('## Whole run\n')
    print_table('Self time (where the CPU was)', total['self'], total['cpu'], a.top)
    print_table('Inclusive time, router functions', total['incl'], total['cpu'], a.top)
    if a.lines:
        print_line_profile(a, samples, binary)
    print_stages(stages, per, a.top)


if __name__ == '__main__':
    main()
