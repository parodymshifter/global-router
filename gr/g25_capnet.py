#!/usr/bin/env python3
"""g25_capnet.py -- write an ISPD 2025 design's .cap and .net from a (re)placed DEF (HISTORY_COST_SWEEP.md Part 276).

Why: a placer in the loop (Part 276) changes the placement, and our router reads only the contest's .cap / .net, so
both must be regenerated from each new DEF exactly as the contest made them.

How the contest made them (found on 2026-12-16 by reproducing ariane's files; every rule below is checked there):
- .cap: the contest's OpenROAD fork itself. `global_route -capacity_file F` runs FastRouteCore::saveCapacity
  (src/grt/src/fastroute/src/utility.cpp), which writes every GCell capacity; the fork never routes (findRouting
  is commented out) and crashes after the write (signal 11, rc 139), which is harmless once the file is complete.
  It writes a space after every number; the contest's files are stripped of them. Its cost line stops after the 10 overflow weights; the contest's files carry four more design weights after
  them (ariane: -10 -100 300 0.0000003), which do not depend on placement: --weights-from copies the whole line.
- .net: the fork's saveNet is a stub, so the pins are computed here from an OpenROAD dump, with the global
  router's own rule (GlobalRouter::findPins, no detailed-router access points): on the pin's lowest routing layer,
  each box's middle (integer) maps to a GCell; the GCell with the most boxes wins (strict >, first on ties); then
  pinOverlapsWithSingleTrack (float32 arithmetic, the last box's GCell, the layer's preferred-direction tracks)
  can move it. Nets: signal nets with two or more pins whose name does not contain "clk", sorted by name -- a
  name rule, not a timing one: STA's clock-source nets and STA's clock network both disagree with the contest's
  selection, the name rule matches it exactly on ariane, bsg_chip and NV_NVDLA_partition_c; pins: the driver first, then the rest in database order. Slack: STA's raw vertex slack (max,
  the smaller of a pin's vertices) after `estimate_parasitics -placement`, in seconds, %g -- get_property
  rounds to 6 decimals in ns, which loses digits (unconstrained: 1e+30).

Checked (2026-12-16, the contest's own DEF in, --expect-cap / --expect-net against the contest's files): ariane and
NV_NVDLA_partition_c identical byte for byte (.cap and .net); bsg_chip .cap identical, .net identical except 4 pins'
slack in the 6th significant digit (5.71728e-10 vs 5.71729e-10: floating-point noise between STA builds/platforms).

Usage: python3 gr/g25_capnet.py --def D.def --sdc D.sdc --weights-from REF.cap --cap OUT.cap --net OUT.net
       [--work DIR] [--eval-dir DIR] [--openroad BIN] [--expect-cap REF.cap --expect-net REF.net]
"""
import argparse
import collections
import math
import os
import struct
import subprocess
import sys
import tempfile

EVAL_DIR = os.path.expanduser('~/Code/GlobalRouterRuns/ispd25eval')
OPENROAD = os.path.expanduser('~/Code/OpenROAD_ISPD25/build/src/openroad')
if os.access(OPENROAD + '.pinned', os.X_OK):  # the binary with its own copies of its Homebrew libraries
    OPENROAD += '.pinned'
HERE = os.path.dirname(os.path.abspath(__file__))

def f32(x):
    """x rounded to a 32-bit float."""
    return struct.unpack('f', struct.pack('f', x))[0]

XF = {'R0': lambda w, h, x, y: (x, y), 'R180': lambda w, h, x, y: (w - x, h - y), 'MY': lambda w, h, x, y: (w - x, y),
      'MX': lambda w, h, x, y: (x, h - y), 'R90': lambda w, h, x, y: (h - y, x), 'R270': lambda w, h, x, y: (y, w - x),
      'MXR90': lambda w, h, x, y: (y, x), 'MYR90': lambda w, h, x, y: (h - y, w - x)}

DUMP_TCL = r'''
load_design $LIB_FILES $LEF_FILES $::env(G25_DEF) $::env(G25_SDC)
source "./NanGate45/setRC.tcl"
estimate_parasitics -placement
set blk [ord::get_db_block]
set out [open $::env(G25_DUMP) w]
proc rawslack {pin} {
  set best ""
  foreach v [$pin vertices] { if {$v == "NULL"} { continue }; set sl [$v slack max]; if {$best == "" || $sl < $best} { set best $sl } }
  return $best
}
puts $out "D [[$blk getDieArea] xMin] [[$blk getDieArea] yMin] [[$blk getDieArea] xMax] [[$blk getDieArea] yMax]"
foreach tg [$blk getTrackGrids] {
  set l [$tg getTechLayer]
  if {[$l getRoutingLevel] > 0} {
    puts $out "T [$l getRoutingLevel] [$l getDirection] [$tg getGridX] | [$tg getGridY]"
  }
}
set seen [dict create]
foreach net [$blk getNets] {
  set st [$net getSigType]
  if {$st == "POWER" || $st == "GROUND"} { continue }
  set nm [$net getName]
  puts $out "N $nm [expr {[llength [$net getITerms]] + [llength [$net getBTerms]]}]"
  foreach it [$net getITerms] {
    set inst [$it getInst]; set mt [$it getMTerm]; set m [$inst getMaster]
    set pn "[$inst getName]/[$mt getName]"
    set loc [$inst getLocation]
    puts $out "I $pn [rawslack [get_pins $pn]] [lindex $loc 0] [lindex $loc 1] [$inst getOrient] [$m getName] [$mt getName] [$m getWidth] [$m getHeight] [$it isOutputSignal]"
    set key "[$m getName]/[$mt getName]"
    if {![dict exists $seen $key]} {
      dict set seen $key 1
      foreach mp [$mt getMPins] { foreach g [$mp getGeometry] { set l [[$g getTechLayer] getRoutingLevel]; if {$l > 0} { puts $out "M $key $l [$g xMin] [$g yMin] [$g xMax] [$g yMax]" } } }
    }
  }
  foreach bt [$net getBTerms] {
    set pn [$bt getName]
    puts $out "B $pn [rawslack [sta::get_port_pin [get_ports $pn]]] [expr {[$bt getIoType] == "INPUT"}]"
    foreach bp [$bt getBPins] { foreach b [$bp getBoxes] { set l [[$b getTechLayer] getRoutingLevel]; if {$l > 0} { puts $out "R $l [$b xMin] [$b yMin] [$b xMax] [$b yMax]" } } }
  }
}
close $out
puts "G25 dump done"
global_route -capacity_file $::env(G25_CAP)
puts "G25 cap done"
exit
'''


def tcl_script():
    """The contest's design load (timing_slack.tcl's lines), the pin dump, then global_route -capacity_file."""
    src = open(os.path.join(HERE, 'timing_slack.tcl')).read().split('\n')
    a = next(i for i, ln in enumerate(src) if ln.startswith('proc load_design'))
    b = next(i for i, ln in enumerate(src) if ln.startswith('set sta_report_default_digits'))
    return '\n'.join(src[a:b + 1]) + DUMP_TCL

def read_dump(path):
    """Reads the pin dump: the die, each layer's tracks, the pin shapes and the nets with their pins."""
    die = None
    tracks = {}
    shapes = collections.defaultdict(list)
    nets = []
    pin = None
    for line in open(path):
        t = line.split()
        if t[0] == 'D':
            die = tuple(map(int, t[1:5]))
        elif t[0] == 'T':
            lvl, d = int(t[1]), t[2]
            gx, gy = line.split(None, 3)[3].split('|')
            tracks[lvl] = d, list(map(int, gx.split())), list(map(int, gy.split()))
        elif t[0] == 'N':
            nets.append([t[1], int(t[2]), 'clk' in t[1], []])
        elif t[0] == 'M':
            shapes[t[1]].append(tuple(map(int, t[2:7])))
        elif t[0] == 'I':
            pin = ['I', t[1], t[2], t[3:10], int(t[10])]
            nets[-1][3].append(pin)
        elif t[0] == 'B':
            pin = ['B', t[1], t[2], [], int(t[3])]
            nets[-1][3].append(pin)
        elif t[0] == 'R':
            pin[3].append(tuple(map(int, t[1:6])))
    return die, tracks, shapes, nets

def parse_args():
    """The command line."""
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--def', dest='deff', required=True)
    ap.add_argument('--sdc', required=True)
    ap.add_argument('--weights-from', required=True)
    ap.add_argument('--cap', required=True)
    ap.add_argument('--net', required=True)
    ap.add_argument('--work')
    ap.add_argument('--eval-dir', default=EVAL_DIR)
    ap.add_argument('--openroad', default=OPENROAD)
    ap.add_argument('--expect-cap', help='check: the .cap must equal this file byte for byte (the contest\'s, on its own DEF)')
    ap.add_argument('--expect-net', help='check: the .net must equal this file byte for byte')
    return ap.parse_args()


def run_openroad(a):
    """Runs OpenROAD on the DEF in the work folder; returns (work, pin dump path, raw .cap path, return code)."""
    problems = [f'{w}: {p} not found' for w, p in (('--def', a.deff), ('--sdc', a.sdc), ('--weights-from', a.weights_from),
                ('--eval-dir', a.eval_dir), ('--openroad', a.openroad)) if not os.path.exists(p)]
    if problems:
        sys.exit('g25_capnet: ' + '; '.join(problems))
    work = a.work or tempfile.mkdtemp(prefix='g25_capnet_')
    if ' ' in work:
        sys.exit('g25_capnet: --work must not contain spaces (OpenROAD source)')
    os.makedirs(work, exist_ok=True)
    tcl = os.path.join(work, 'g25_capnet.tcl')
    open(tcl, 'w').write(tcl_script())
    dump = os.path.join(work, 'pins.txt')
    rawcap = os.path.join(work, 'raw.cap')
    env = dict(os.environ, G25_DEF=os.path.abspath(a.deff), G25_SDC=os.path.abspath(a.sdc), G25_DUMP=dump, G25_CAP=rawcap)
    with open(os.path.join(work, 'openroad.log'), 'w') as log:
        rc = subprocess.run([a.openroad, '-exit', tcl], cwd=a.eval_dir, env=env, stdout=log, stderr=subprocess.STDOUT).returncode
    logtext = open(os.path.join(work, 'openroad.log')).read()
    if 'G25 dump done' not in logtext:
        sys.exit(f'g25_capnet: OpenROAD stopped before the pin dump finished (rc {rc}); see {work}/openroad.log')
    return work, dump, rawcap, rc


def write_cap(a, rawcap, work, rc):
    """.cap: the fork's file, complete (4 header lines + nLayers x (1 + ySize)), with the reference's cost line.
    Returns the file's lines and (layers, x size, y size)."""
    raw = open(rawcap).read().split('\n')
    L, X, Y = map(int, raw[0].split())
    need = 2 + L * (1 + Y)
    if len([ln for ln in raw[2:] if ln.strip()]) < need:
        sys.exit(f'g25_capnet: the fork wrote an incomplete .cap (rc {rc}); see {work}/openroad.log')
    ref = open(a.weights_from).read().split('\n', 2)
    rL, rX, rY = map(int, ref[0].split())
    if (rL, rX, rY) != (L, X, Y):
        sys.exit(f'g25_capnet: --weights-from has dimensions {rL} {rX} {rY}, the new .cap {L} {X} {Y}')
    if not ref[1].split()[:2 + L] == raw[1].split()[:2 + L]:
        sys.exit(f'g25_capnet: --weights-from cost line {ref[1]!r} does not start with the fork\'s {raw[1]!r}')
    raw[1] = ref[1]
    # the contest's files have no trailing spaces (the fork writes one after every number)
    open(a.cap, 'w').write('\n'.join(ln.rstrip() for ln in raw).rstrip('\n') + '\n')
    return raw, (L, X, Y)


def gcell_center(die, tile, size, x, y):
    """The centre of the GCell holding the point (x, y), in float32 arithmetic as the global router does."""
    XG, YG = size
    gx = math.floor(f32((x - die[0]) // tile))
    gy = math.floor(f32((y - die[1]) // tile))
    if gx >= XG: gx -= 1
    if gy >= YG: gy -= 1
    return gx * tile + tile // 2 + die[0], gy * tile + tile // 2 + die[1]


def single_track(tracks, boxes, lvl, tp):
    """pinOverlapsWithSingleTrack: the position a pin moves to when its boxes span one track, or None."""
    d, gx, gy = tracks[lvl]
    h = d == 'HORIZONTAL'
    grid_ = gy if h else gx            # [origin, count, step]
    loc, pitch = grid_[0], (grid_[1] - grid_[0]) if len(grid_) > 1 else 1
    mn = min(b[1] if h else b[0] for b in boxes)
    mx = max(b[3] if h else b[2] for b in boxes)
    if f32(f32(mx - mn) / pitch) <= 3:
        q = f32(f32(mx - loc) / pitch)
        nt = math.floor(q) * pitch + loc
        nt2 = math.floor(f32(q - 1)) * pitch + loc
        if mn <= nt <= mx and mn <= nt2 <= mx: return None
        if mn < nt < mx: return (tp[0], nt) if h else (nt, tp[1])
        if mn < nt2 < mx: return (tp[0], nt2) if h else (nt2, tp[1])
    return None


def pin_rects(pin, shapes):
    """The layer rectangles of one pin, in die coordinates: a cell pin's master shapes placed, or a port's own."""
    kind, pn, sl, data, _ = pin
    if kind != 'I':
        return data
    lx, ly, o, mname, mt, w, h = data[:7]
    lx, ly, w, h = int(lx), int(ly), int(w), int(h)
    rects = []
    for ln, x0, y0, x1, y1 in shapes[mname + '/' + mt]:
        p0 = XF[o](w, h, x0, y0)
        p1 = XF[o](w, h, x1, y1)
        rects.append((ln, min(p0[0], p1[0]) + lx, min(p0[1], p1[1]) + ly, max(p0[0], p1[0]) + lx, max(p0[1], p1[1]) + ly))
    return rects


def pin_gcell(rects, tracks, cell):
    """The GCell of a pin: on its lowest layer, the one with the most box centres (first on ties), moved by the
    single-track rule. cell(x, y) maps a point to a GCell centre. Returns (centre, lowest layer)."""
    low = min(r[0] for r in rects)
    boxes = [r[1:] for r in rects if r[0] == low]
    pos = [cell((b[0] + b[2]) // 2, (b[1] + b[3]) // 2) for b in boxes]
    best, votes = None, -1
    for p in pos:
        c = pos.count(p)
        if c > votes: best, votes = p, c
    tp = single_track(tracks, boxes, low, pos[-1])
    if tp is not None:
        g = cell(*tp)
        h = tracks[low][0] == 'HORIZONTAL'
        if g != best and ((h and g[1] != best[1]) or (not h and g[0] != best[0])): best = g
    return best, low


def net_lines(nets, tracks, shapes, die, tile, size):
    """The .net's lines: signal nets with two or more pins, by name, the driver first."""
    def cell(x, y):
        """The cell center of a tile."""
        return gcell_center(die, tile, size, x, y)
    out = []
    for name, npins, isclock, pins in sorted(nets, key=lambda n: n[0]):
        if npins < 2 or isclock:
            continue
        drv = [p for p in pins if p[4]]
        order = drv[:1] + [p for p in pins if p is not (drv[0] if drv else None)]
        out.append(name)
        out.append('( ')
        for pin in order:
            best, low = pin_gcell(pin_rects(pin, shapes), tracks, cell)
            gx = (best[0] - die[0]) // tile
            gy = (best[1] - die[1]) // tile
            s = float(pin[2])  # seconds, STA's raw value (unconstrained: 1e+30)
            out.append(f'{pin[1]}, {s:g}, [({low - 1}, {gx}, {gy})]')
        out.append(') ')
    return out


def compare_expected(a):
    """Compares each file written with its --expect file; returns how many differ."""
    bad = 0
    for mine, want in ((a.cap, a.expect_cap), (a.net, a.expect_net)):
        if not want:
            continue
        x = open(mine).read().split('\n')
        y = open(want).read().split('\n')
        diff = [i for i in range(max(len(x), len(y))) if (x[i] if i < len(x) else None) != (y[i] if i < len(y) else None)]
        if diff:
            bad += 1
            i = diff[0]
            print(f'g25_capnet: {mine} differs from {want} on {len(diff)} lines; first, line {i + 1}:\n  mine: '
                  f'{x[i] if i < len(x) else "<end>"}\n  want: {y[i] if i < len(y) else "<end>"}')
        else:
            print(f'g25_capnet: {mine} equals {want} byte for byte')
    return bad


def main():
    """Runs OpenROAD, writes the .cap and the .net, and checks them against the expected files when given."""
    a = parse_args()
    work, dump, rawcap, rc = run_openroad(a)
    raw, (L, X, Y) = write_cap(a, rawcap, work, rc)
    # .net
    die, tracks, shapes, nets = read_dump(dump)
    tile = int(raw[2].split()[0])
    out = net_lines(nets, tracks, shapes, die, tile, (X, Y))
    open(a.net, 'w').write('\n'.join(out) + '\n')
    bad = compare_expected(a)
    print(f'g25_capnet: wrote {a.cap} ({L} x {X} x {Y}) and {a.net} ({sum(1 for ln in out if ln == "( ")} nets); work {work}')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
