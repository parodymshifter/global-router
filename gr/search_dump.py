"""search_dump.py -- reads one search dumped by pd39route (PD39ROUTE_SEARCH_DUMP); shared by the search simulators
(Part 290)."""
import struct


def read_dump(path):
    """Returns (x0, y0, w, h, sources, sinks, h costs, v costs, found cost, pops, heuristic scale)."""
    b = open(path, 'rb').read()
    x0, y0, w, h, ns, nk = struct.unpack_from('6i', b, 0)
    o = 24
    src = [struct.unpack_from('2i', b, o + 8 * i) for i in range(ns)]
    o += 8 * ns
    snk = [struct.unpack_from('2i', b, o + 8 * i) for i in range(nk)]
    o += 8 * nk
    nh, nv = (w - 1) * h, w * (h - 1)
    hc = struct.unpack_from(f'{nh}d', b, o)
    o += 8 * nh
    vc = struct.unpack_from(f'{nv}d', b, o)
    o += 8 * nv
    cost, pops, scale = struct.unpack_from('3d', b, o)
    return x0, y0, w, h, src, snk, hc, vc, cost, pops, scale
