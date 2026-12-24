// grdiag.cpp -- diagnostics over an ISPD 2008 route file (IDEAS_TEST_PLAN.md
// phase 1). An analysis tool, not a router; nothing here changes a route.
//
//   grdiag <benchmark.gr> <solution.route> [merge_radius]
//   gunzip -c x.route.gz | grdiag <benchmark.gr> /dev/stdin
//   grdiag --selftest
//
// D1, residue anatomy (ideas 2 and 3): the real (per-layer) overflow,
// charged exactly as gr_verify / eval2008.pl do (minWidth + minSpacing per
// net per edge occurrence); the same usage collapsed to 2D (per tile edge,
// summed over layers against summed capacity -- what the router's 2D stage
// negotiates against), so the residue splits into what 2D routing left and
// what layer assignment added; and the overflowed edges clustered into
// hotspots (tiles joined when within merge_radius tiles, default 3, in both
// x and y), each with its overflow, bounding box and the number of routed
// nets with wire inside the box grown by 5 (the region stage's expand),
// against the same count for one box around everything.
//
// D2, wirelength anatomy (ideas 4 and 5): scored wirelength = wire tile
// edges + vias; vias split as in HISTORY_COST_SWEEP.md Part 69 (at a tile
// that is a 2D corner of the net, else at a pin tile, else "straight");
// per net, 2D wire against the rectilinear MST of its distinct pin tiles --
// the excess over the MST is detour (plus Steiner savings, which make it
// negative), reported separately for nets touching a hotspot box.
//
// D3, hotspot neighborhoods (HISTORY_COST_SWEEP.md Part 91: why virtual
// capacity moved newblue1's residue but not newblue4's): for the largest
// hotspots, the 2D capacity of their overflowed edges (against which a
// virtual-capacity reduction of k units is a share), and, in rings of tiles
// at Chebyshev distance 0, 1-2, 3-5, 6-10 and 11-20 from the hotspot's tile
// box, per direction: edges, 2D capacity and usage summed, free units
// (sum of max(0, cap - use)), and edges with room for one more default net
// (cap - use >= 1 + layer-1 spacing). An edge's distance is its nearer
// tile's.

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "gr_io.h"
#include "prim_length.h"

using gr_io::Design;
using gr_io::fail;
using gr_io::Net;
using gr_io::RoutingGrid;

/// The diagnostics (diag).
namespace diag {

/// A segment of a route.
struct Segment {
  int x1, y1, l1, x2, y2, l2; ///< its two ends, (x1, y1, l1) and (x2, y2, l2)
};
/// A net's route (route net).
struct RouteNet {
  std::string name; ///< its name
  std::vector<Segment> segs; ///< its segments (segs)
};

/// Reads a segment line; one that is malformed or leaves the grid stops the run.
Segment readSegment(const std::string &s, const RoutingGrid &g) {
  long long x1, y1, l1, x2, y2, l2;
  if (std::sscanf(s.c_str(), "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6) {
    fail("malformed route line: " + s);
  }
  const Segment seg{g.colOf(x1), g.rowOf(y1), static_cast<int>(l1) - 1, g.colOf(x2), g.rowOf(y2), static_cast<int>(l2) - 1};
  if (!g.inBounds(seg.x1, seg.y1, seg.l1) || !g.inBounds(seg.x2, seg.y2, seg.l2)) {
    fail("route line outside the grid: " + s);
  }
  return seg;
}

/// Ends the current net, if one is open: it joins the list.
void closeNet(bool &open, RouteNet &cur, std::vector<RouteNet> &out) {
  if (open) {
    out.push_back(std::move(cur));
  }
  cur = RouteNet();
  open = false;
}

std::vector<RouteNet> readSolution(std::istream &in, const RoutingGrid &g) {
  std::vector<RouteNet> out;
  std::string line;
  bool open = false;
  RouteNet cur;
  while (std::getline(in, line)) {
    size_t b = line.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) {
      continue;
    }
    std::string s = line.substr(b, line.find_last_not_of(" \t\r\n") - b + 1);
    if (s[0] == '(') {
      if (!open) {
        fail("malformed route line: " + s);
      }
      cur.segs.push_back(readSegment(s, g));
      continue;
    }
    closeNet(open, cur, out);
    if (s != "!") {
      std::istringstream hs(s);
      hs >> cur.name;
      open = true;
    }
  }
  closeNet(open, cur, out);
  return out;
}

/// A box of tiles.
struct Box {
  int x0, y0, x1, y1; ///< its corners, (x0, y0) and (x1, y1)
  /// Whether the box has tile (x, y).
  bool has(int x, int y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};

/// A ring of edges around a hotspot.
struct Ring {
  long long edges = 0, cap = 0, use = 0, freeUnits = 0, roomy = 0; ///< its edges, capacity (cap), use, free units, and edges roomy enough for one more net
};
constexpr int kRings = 5;
constexpr int kRingLo[kRings] = {0, 1, 3, 6, 11}, kRingHi[kRings] = {0, 2, 5, 10, 20};

/// A cluster of overflowed edges: a hotspot.
struct Cluster {
  long long overflow = 0, edges = 0, nets = 0; ///< its overflow, the nets touching it, and edges (never filled in)
  Box box{INT_MAX, INT_MAX, INT_MIN, INT_MIN}; ///< its box
  /// D3, the neighbourhood of the hotspot (hood; filled for the largest hotspots only).
  bool hood = false;
  std::vector<long long> ovCaps; ///< capacities under overflow (ovCaps): the 2D capacity of each overflowed 2D edge with a tile in the box
  Ring h[kRings], v[kRings]; ///< the rings around it, horizontal (h) and vertical (v) edges apart
};

/// A net's wirelength (net wl) and where its vias are.
struct NetWl {
  long long wire = 0, vias = 0, mst = 0, hpwl = 0; ///< its wire, vias, spanning tree length (mst) and half-perimeter (hpwl)
  long long viaCorner = 0, viaPin = 0, viaStraight = 0, corners = 0; ///< vias at corners, at pins and on straight runs, and the number of corners
  bool inHotspot = false; ///< whether it touches a hotspot (in hotspot)
};

/// The result of the diagnosis.
struct Result {
  long long overflow3D = 0, overflow2D = 0, overflowOnClean2D = 0, overflowedEdges = 0; ///< overflow in 3D and in 2D, 3D overflow on edges with none in 2D (on clean 2D), and overflowed edges
  std::vector<Cluster> clusters; ///< clusters, largest overflow first
  long long oneBoxNets = 0; ///< nets touching the one box around all hotspots (one box nets)
  Box oneBox{0, 0, -1, -1}; ///< that one box
  long long wire = 0, vias = 0, mst = 0, hpwl = 0, viaCorner = 0, viaPin = 0, viaStraight = 0, corners = 0; ///< totals over the nets, as in NetWl: wire, vias, mst, hpwl, vias by place, corners
  long long detourPos = 0, detourNeg = 0, hotNets = 0, hotWire = 0, hotMst = 0, hotVias = 0; ///< detour summed over nets longer (pos) and shorter (neg) than their spanning tree; and the hot nets, those in a hotspot, with their wire, mst and vias
  long long netsScored = 0; ///< nets scored
};

// Rectilinear MST length over distinct points (Prim, O(k^2)).
long long rmst(const std::vector<std::pair<int, int>> &p) {
  return primLength(p.size(), [&](size_t i, size_t j) {
    return std::abs(p[i].first - p[j].first) + std::abs(p[i].second - p[j].second);
  });
}

using NameIndex = std::unordered_map<std::string, const Net *>;

/** Per-edge usage of a routed solution: the h and v arrays, charged width plus the layer's spacing per wire edge. */
struct Usage {
  std::vector<int> hu, vu; ///< use of each horizontal (hu) and vertical (vu) edge
};

/** Charges every same-layer wire edge of every routed net to the usage arrays. */
/// Charges a wire segment's edges; one that is neither horizontal nor vertical, or a point, charges nothing.
void chargeWire(const RoutingGrid &g, const Segment &s, int amount, Usage &u) {
  if (s.y1 == s.y2) {
    for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
      u.hu[g.hIndex(x, s.y1, s.l1)] += amount;
    }
  } else if (s.x1 == s.x2) {
    for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
      u.vu[g.vIndex(s.x1, y, s.l1)] += amount;
    }
  }
}

Usage chargeUsage(const RoutingGrid &g, const std::vector<RouteNet> &sol, const NameIndex &byName) {
  Usage u{std::vector<int>(g.hCount(), 0), std::vector<int>(g.vCount(), 0)};
  for (const RouteNet &rn : sol) {
    auto it = byName.find(rn.name);
    int width = it == byName.end() ? 1 : it->second->minWidth;
    for (const Segment &s : rn.segs) {
      if (s.l1 == s.l2) {
        chargeWire(g, s, width + g.minSpacing[s.l1], u);
      }
    }
  }
  return u;
}

/** Use and capacity of one 2D edge (summed over layers) and its 3D overflow and overflowed-layer-edge count. */
struct EdgeSums {
  long long use = 0, cap = 0, ov3 = 0, nOver = 0; ///< use, capacity (cap), 3D overflow (ov3), and the layer edges over capacity (n over)
};

/** Sums one 2D edge over the layers; `index(l)` gives the layer-l edge's index. */
template <class Index>
EdgeSums sumEdge(int nLayers, const std::vector<int> &use, const std::vector<int> &cap, Index index) {
  EdgeSums s;
  for (int l = 0; l < nLayers; ++l) {
    size_t i = index(l);
    s.use += use[i];
    s.cap += cap[i];
    if (use[i] > cap[i]) {
      s.ov3 += use[i] - cap[i];
      ++s.nOver;
    }
  }
  return s;
}

/** Adds one edge's overflow to the result's totals. */
void tallyEdge(const EdgeSums &s, Result &r) {
  long long ov2 = std::max(0LL, s.use - s.cap);
  r.overflowedEdges += s.nOver;
  r.overflow3D += s.ov3;
  r.overflow2D += ov2;
  if (ov2 == 0) {
    r.overflowOnClean2D += s.ov3;
  }
}

/** Tiles touched by an overflowed edge and the overflow charged to each. */
struct TileMarks {
  std::vector<char> mark; ///< mark: whether an overflowed edge touches the tile
  std::vector<long long> tileOv; ///< overflow charged to each tile (tile ov)
};

/** D1: the real overflow, collapsed to 2D, and the tiles around overflowed edges. */
TileMarks scanOverflow(const RoutingGrid &g, const Usage &u, Result &r) {
  TileMarks m{std::vector<char>(static_cast<size_t>(g.nx) * g.ny, 0),
              std::vector<long long>(static_cast<size_t>(g.nx) * g.ny, 0)};
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      EdgeSums s = sumEdge(g.nLayers, u.hu, g.hcap, [&](int l) { return g.hIndex(x, y, l); });
      tallyEdge(s, r);
      if (s.ov3 > 0) {
        m.mark[static_cast<size_t>(y) * g.nx + x] = 1;
        m.tileOv[static_cast<size_t>(y) * g.nx + x] += s.ov3; // the edge's overflow is charged to its left tile
        m.mark[static_cast<size_t>(y) * g.nx + x + 1] = 1;
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      EdgeSums s = sumEdge(g.nLayers, u.vu, g.vcap, [&](int l) { return g.vIndex(x, y, l); });
      tallyEdge(s, r);
      if (s.ov3 > 0) {
        m.mark[static_cast<size_t>(y) * g.nx + x] = 1;
        m.tileOv[static_cast<size_t>(y) * g.nx + x] += s.ov3;
        m.mark[static_cast<size_t>(y + 1) * g.nx + x] = 1;
      }
    }
  }
  return m;
}

/** Joins the neighbours: marks the unvisited marked tiles within `radius` of tile (x, y) as part of cluster `id` and pushes them. */
void joinNeighbours(const RoutingGrid &g, const std::vector<char> &mark, std::vector<int> &comp, int id, int radius,
                    int x, int y, std::vector<size_t> &stack) {
  for (int dy = -radius; dy <= radius; ++dy) {
    for (int dx = -radius; dx <= radius; ++dx) {
      int nx = x + dx, ny = y + dy;
      if (nx < 0 || ny < 0 || nx >= g.nx || ny >= g.ny) {
        continue;
      }
      size_t n = static_cast<size_t>(ny) * g.nx + nx;
      if (mark[n] && comp[n] < 0) {
        comp[n] = id;
        stack.push_back(n);
      }
    }
  }
}

/** Clusters the marked tiles: BFS joining marked tiles within `radius` in x and y. */
void clusterTiles(const RoutingGrid &g, const TileMarks &m, int radius, Result &r) {
  std::vector<int> comp(m.mark.size(), -1);
  for (size_t start = 0; start < m.mark.size(); ++start) {
    if (!m.mark[start] || comp[start] >= 0) {
      continue;
    }
    Cluster c;
    int id = static_cast<int>(r.clusters.size());
    std::vector<size_t> stack{start};
    comp[start] = id;
    while (!stack.empty()) {
      size_t t = stack.back();
      stack.pop_back();
      int x = static_cast<int>(t % g.nx), y = static_cast<int>(t / g.nx);
      c.overflow += m.tileOv[t];
      c.box.x0 = std::min(c.box.x0, x);
      c.box.y0 = std::min(c.box.y0, y);
      c.box.x1 = std::max(c.box.x1, x);
      c.box.y1 = std::max(c.box.y1, y);
      joinNeighbours(g, m.mark, comp, id, radius, x, y, stack);
    }
    r.clusters.push_back(c);
  }
}

/** The box grown by `e` tiles on every side, kept inside the grid. */
Box growBox(const RoutingGrid &g, Box b, int e) {
  return Box{std::max(0, b.x0 - e), std::max(0, b.y0 - e), std::min(g.nx - 1, b.x1 + e), std::min(g.ny - 1, b.y1 + e)};
}

/** The grown box of every cluster; also sets `r.oneBox`, the grown box around all of them. */
std::vector<Box> clusterBoxes(const RoutingGrid &g, Result &r) {
  std::vector<Box> boxes;
  for (const Cluster &c : r.clusters) {
    boxes.push_back(growBox(g, c.box, 5));
  }
  if (!r.clusters.empty()) {
    Box all{INT_MAX, INT_MAX, INT_MIN, INT_MIN};
    for (const Cluster &c : r.clusters) {
      all.x0 = std::min(all.x0, c.box.x0);
      all.y0 = std::min(all.y0, c.box.y0);
      all.x1 = std::max(all.x1, c.box.x1);
      all.y1 = std::max(all.y1, c.box.y1);
    }
    r.oneBox = growBox(g, all, 5);
  }
  return boxes;
}

/** What walking one net's segments finds: its tile orientations, its vias by tile, and the hotspot boxes it touches. */
struct NetWalk {
  NetWl w; ///< the net's lengths and vias (w)
  std::unordered_map<long long, int> orient; ///< orientation of the wire in each tile, as bits: 1 horizontal, 2 vertical
  std::map<std::pair<int, int>, long long> viaAt; ///< the vias at each tile
  std::vector<char> touches; ///< which hotspot boxes the net touches
  bool touchesOne = false; ///< whether it touches the one box
};

/** Notes that the net uses tile (x, y), in every hotspot box that holds it and in the one-box. */
void touchTile(const std::vector<Box> &boxes, const Result &r, NetWalk &nw, int x, int y) {
  for (size_t b = 0; b < boxes.size(); ++b) {
    if (!nw.touches[b] && boxes[b].has(x, y)) {
      nw.touches[b] = 1;
    }
  }
  if (r.oneBox.has(x, y)) {
    nw.touchesOne = true;
  }
}

/** Walks one net's segments: counts wire and vias, records each tile's orientation and the boxes touched. */
NetWalk walkNet(const RoutingGrid &g, const RouteNet &rn, const std::vector<Box> &boxes, const Result &r) {
  NetWalk nw;
  nw.touches.assign(boxes.size(), 0);
  for (const Segment &s : rn.segs) {
    if (s.l1 != s.l2) {
      nw.viaAt[{s.x1, s.y1}] += std::abs(s.l2 - s.l1);
      nw.w.vias += std::abs(s.l2 - s.l1);
      continue;
    }
    if (s.y1 == s.y2 && s.x1 != s.x2) {
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        ++nw.w.wire;
        nw.orient[static_cast<long long>(s.y1) * g.nx + x] |= 1;
        nw.orient[static_cast<long long>(s.y1) * g.nx + x + 1] |= 1;
        touchTile(boxes, r, nw, x, s.y1);
        touchTile(boxes, r, nw, x + 1, s.y1);
      }
    } else if (s.x1 == s.x2 && s.y1 != s.y2) {
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        ++nw.w.wire;
        nw.orient[static_cast<long long>(y) * g.nx + s.x1] |= 2;
        nw.orient[static_cast<long long>(y + 1) * g.nx + s.x1] |= 2;
        touchTile(boxes, r, nw, s.x1, y);
        touchTile(boxes, r, nw, s.x1, y + 1);
      }
    }
  }
  return nw;
}

/** Measures the net's pins: HPWL and rectilinear MST over its distinct pin tiles; returns the pin tile set. */
std::unordered_set<long long> measurePins(const RoutingGrid &g, const Net &n, NetWl &w) {
  std::unordered_set<long long> pinTiles;
  std::vector<std::pair<int, int>> pts;
  int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
  for (const gr_io::Pin &p : n.pins) {
    if (pinTiles.insert(static_cast<long long>(p.y) * g.nx + p.x).second) {
      pts.push_back({p.x, p.y});
      x0 = std::min(x0, p.x);
      y0 = std::min(y0, p.y);
      x1 = std::max(x1, p.x);
      y1 = std::max(y1, p.y);
    }
  }
  if (pts.size() >= 2) {
    w.hpwl = (x1 - x0) + (y1 - y0);
    w.mst = pts.size() <= 1000 ? rmst(pts) : w.hpwl;
  }
  return pinTiles;
}

/** Counts the net's corners and sorts its vias into corner, pin and straight-run vias. */
void classifyVias(const RoutingGrid &g, const NetWalk &nw, const std::unordered_set<long long> &pinTiles, NetWl &w) {
  for (const auto &[t, b] : nw.orient) {
    w.corners += b == 3;
  }
  for (const auto &[xy, cnt] : nw.viaAt) {
    long long t = static_cast<long long>(xy.second) * g.nx + xy.first;
    auto o = nw.orient.find(t);
    if (o != nw.orient.end() && o->second == 3) {
      w.viaCorner += cnt;
    } else if (pinTiles.count(t)) {
      w.viaPin += cnt;
    } else {
      w.viaStraight += cnt;
    }
  }
}

/** Adds one scored net to the result's totals. */
void addNetTotals(const NetWl &w, Result &r) {
  ++r.netsScored;
  r.wire += w.wire;
  r.vias += w.vias;
  r.mst += w.mst;
  r.hpwl += w.hpwl;
  r.corners += w.corners;
  r.viaCorner += w.viaCorner;
  r.viaPin += w.viaPin;
  r.viaStraight += w.viaStraight;
  long long det = w.wire - w.mst;
  (det >= 0 ? r.detourPos : r.detourNeg) += det;
  if (w.inHotspot) {
    ++r.hotNets;
    r.hotWire += w.wire;
    r.hotMst += w.mst;
    r.hotVias += w.vias;
  }
}

/** D2: wire, vias, detour and corners per net, and the net counts per hotspot box. */
void scoreNets(const RoutingGrid &g, const std::vector<RouteNet> &sol, const NameIndex &byName,
               const std::vector<Box> &boxes, Result &r) {
  for (const RouteNet &rn : sol) {
    auto it = byName.find(rn.name);
    if (it == byName.end()) {
      continue;
    }
    NetWalk nw = walkNet(g, rn, boxes, r);
    NetWl &w = nw.w;
    std::unordered_set<long long> pinTiles = measurePins(g, *it->second, w);
    classifyVias(g, nw, pinTiles, w);
    for (size_t b = 0; b < boxes.size(); ++b) {
      r.clusters[b].nets += nw.touches[b];
    }
    r.oneBoxNets += nw.touchesOne;
    w.inHotspot = std::any_of(nw.touches.begin(), nw.touches.end(), [](char c) { return c != 0; });
    addNetTotals(w, r);
  }
}

/** The ring (distance band) a distance from a cluster falls into, or -1 outside every ring. */
int ringOf(int dd) {
  for (int q = 0; q < kRings; ++q) {
    if (dd >= kRingLo[q] && dd <= kRingHi[q]) {
      return q;
    }
  }
  return -1;
}

/** Adds one edge's use and capacity to a ring. */
void addToRing(Ring &rg, long long u2, long long c2, int amount) {
  ++rg.edges;
  rg.cap += c2;
  rg.use += u2;
  rg.freeUnits += std::max(0LL, c2 - u2);
  rg.roomy += (c2 - u2 >= amount);
}

/** Chebyshev distance from tile (x, y) to the cluster's box (0 inside). */
int distToBox(const Cluster &c, int x, int y) {
  int dx = std::max({0, c.box.x0 - x, x - c.box.x1}), dy = std::max({0, c.box.y0 - y, y - c.box.y1});
  return std::max(dx, dy);
}

/** D3: fills one hotspot's rings of horizontal and vertical edges, on 2D-collapsed usage. */
void fillHood(const RoutingGrid &g, const Usage &u, Cluster &c, int amount) {
  c.hood = true;
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      int dd = std::min(distToBox(c, x, y), distToBox(c, x + 1, y)), q = ringOf(dd);
      if (q < 0) {
        continue;
      }
      EdgeSums s = sumEdge(g.nLayers, u.hu, g.hcap, [&](int l) { return g.hIndex(x, y, l); });
      addToRing(c.h[q], s.use, s.cap, amount);
      if (dd == 0 && s.use > s.cap) {
        c.ovCaps.push_back(s.cap);
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      int dd = std::min(distToBox(c, x, y), distToBox(c, x, y + 1)), q = ringOf(dd);
      if (q < 0) {
        continue;
      }
      EdgeSums s = sumEdge(g.nLayers, u.vu, g.vcap, [&](int l) { return g.vIndex(x, y, l); });
      addToRing(c.v[q], s.use, s.cap, amount);
      if (dd == 0 && s.use > s.cap) {
        c.ovCaps.push_back(s.cap);
      }
    }
  }
  std::sort(c.ovCaps.begin(), c.ovCaps.end());
}

Result analyze(const Design &d, const std::vector<RouteNet> &sol, int radius) {
  const RoutingGrid &g = d.grid;
  Result r;
  NameIndex byName;
  for (const Net &n : d.nets) {
    byName[n.name] = &n;
  }
  const Usage u = chargeUsage(g, sol, byName);
  const TileMarks marks = scanOverflow(g, u, r);
  clusterTiles(g, marks, radius, r);
  const std::vector<Box> boxes = clusterBoxes(g, r);
  scoreNets(g, sol, byName, boxes, r);
  std::sort(r.clusters.begin(), r.clusters.end(),
            [](const Cluster &a, const Cluster &b) { return a.overflow > b.overflow; });
  const int amount = 1 + g.minSpacing[0];
  for (size_t k = 0; k < r.clusters.size() && k < 4; ++k) {
    fillHood(g, u, r.clusters[k], amount);
  }
  return r;
}

/// Prints the residue: the overflow and its hotspots.
void printResidue(const Result &r) {
  std::printf("D1 residue anatomy\n");
  std::printf("  real overflow %lld on %lld edges; 2D-collapsed overflow %lld; real overflow on edges "
              "whose 2D collapse is within capacity (layer assignment's share) %lld\n",
              r.overflow3D, r.overflowedEdges, r.overflow2D, r.overflowOnClean2D);
  std::printf("  hotspots %zu; one box around all: x %d-%d y %d-%d, %lld nets touch it\n", r.clusters.size(),
              r.oneBox.x0, r.oneBox.x1, r.oneBox.y0, r.oneBox.y1, r.oneBoxNets);
  long long sumNets = 0;
  for (const Cluster &c : r.clusters) {
    sumNets += c.nets;
  }
  std::printf("  nets touching the per-hotspot boxes, summed: %lld\n", sumNets);
  size_t shown = 0;
  for (const Cluster &c : r.clusters) {
    if (++shown > 12) {
      break;
    }
    std::printf("    overflow %6lld  box x %d-%d y %d-%d (%d x %d)  nets %lld\n", c.overflow, c.box.x0, c.box.x1,
                c.box.y0, c.box.y1, c.box.x1 - c.box.x0 + 1, c.box.y1 - c.box.y0 + 1, c.nets);
  }
}

/// Prints the neighborhood of each hotspot, ring by ring.
void printNeighborhoods(const Result &r) {
  std::printf("D3 hotspot neighborhoods (2D; free = sum max(0, cap - use); room = edges with space for one more net)\n");
  for (const Cluster &c : r.clusters) {
    if (!c.hood) {
      continue;
    }
    std::printf("  hotspot overflow %lld, box x %d-%d y %d-%d: %zu overflowed edges, 2D capacity min %lld median "
                "%lld max %lld\n",
                c.overflow, c.box.x0, c.box.x1, c.box.y0, c.box.y1, c.ovCaps.size(),
                c.ovCaps.empty() ? 0 : c.ovCaps.front(), c.ovCaps.empty() ? 0 : c.ovCaps[c.ovCaps.size() / 2],
                c.ovCaps.empty() ? 0 : c.ovCaps.back());
    for (int q = 0; q < kRings; ++q) {
      const Ring &h = c.h[q], &v = c.v[q];
      std::printf("    ring %2d-%-2d  H: %5lld edges, use/cap %5.1f%%, free %6lld, room %5lld   V: %5lld edges, use/cap "
                  "%5.1f%%, free %6lld, room %5lld\n",
                  kRingLo[q], kRingHi[q], h.edges, 100.0 * h.use / std::max(1LL, h.cap), h.freeUnits, h.roomy,
                  v.edges, 100.0 * v.use / std::max(1LL, v.cap), v.freeUnits, v.roomy);
    }
  }
}

/// Prints the wirelength: wire, vias and detours.
void printWirelength(const Result &r) {
  std::printf("D2 wirelength anatomy (%lld routed nets)\n", r.netsScored);
  std::printf("  scored %lld = wire %lld + vias %lld (vias %.1f%%)\n", r.wire + r.vias, r.wire, r.vias,
              100.0 * r.vias / std::max(1LL, r.wire + r.vias));
  std::printf("  vias at corners %lld, at pin tiles %lld, straight %lld; 2D corners %lld (vias per corner %.2f)\n",
              r.viaCorner, r.viaPin, r.viaStraight, r.corners, double(r.viaCorner) / std::max(1LL, r.corners));
  std::printf("  wire vs pin-tile MST: MST %lld, HPWL %lld; wire - MST: +%lld over nets above their MST, %lld "
              "below (Steiner savings) -> net %+.2f%%\n",
              r.mst, r.hpwl, r.detourPos, r.detourNeg, 100.0 * (r.wire - r.mst) / std::max(1LL, r.mst));
  std::printf("  nets touching a hotspot box: %lld, wire %lld vs MST %lld (%+.2f%%), vias %lld\n", r.hotNets,
              r.hotWire, r.hotMst, 100.0 * (r.hotWire - r.hotMst) / std::max(1LL, r.hotMst), r.hotVias);
}

void print(const Result &r) {
  printResidue(r);
  printNeighborhoods(r);
  printWirelength(r);
}

} // namespace diag

/// The selftest namespace: the checks --selftest runs.
namespace selftest {
#include "selftest_check.h"

/// The self-test's design.
Design testDesign() {
  // 10 x 3 tiles, 2 layers (layer 1 horizontal cap 2, layer 2 vertical cap
  // 2), width 1 spacing 1: one net per edge fits. Tiles 10 x 10.
  const char *gr = "grid 10 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 3\n"
                   "a 0 2 1\n5 5 1\n35 5 1\n"
                   "b 1 2 1\n5 5 1\n35 5 1\n"
                   "c 2 3 1\n85 5 1\n95 5 1\n95 25 1\n0\n";
  const char *tmp = "grdiag_selftest.gr";
  {
    std::ofstream f(tmp);
    f << gr;
  }
  Design d = gr_io::readGr(tmp);
  std::remove(tmp);
  return d;
}

/// Checks the first hotspot's innermost ring (D3).
void checkInnerRing(const diag::Result &r) {
  // D3, ring 0 (tiles x 0-3 of row 0): horizontal edges x 0, 1, 2 (usage
  // 4, cap 2 each) and x 3 (unused, cap 2): 4 edges, cap 8, use 12, free 2,
  // one with room for a net (amount 2); the 3 overflowed edges have 2D
  // capacity 2. Vertical edges touching the box: (x 0-3, y 0-1), unused,
  // vertical capacity 2 each: 4 edges, cap 8, free 8, all roomy.
  const diag::Cluster &h0 = r.clusters[0];
  check(h0.hood && h0.h[0].edges == 4 && h0.h[0].cap == 8 && h0.h[0].use == 12 && h0.h[0].freeUnits == 2 &&
            h0.h[0].roomy == 1,
        "D3 ring 0, horizontal: 4 edges, cap 8, use 12, free 2, room 1");
  check(h0.v[0].edges == 4 && h0.v[0].cap == 8 && h0.v[0].freeUnits == 8 && h0.v[0].roomy == 4,
        "D3 ring 0, vertical: 4 edges, cap 8, free 8, room 4");
  check(h0.ovCaps.size() == 3 && h0.ovCaps.front() == 2 && h0.ovCaps.back() == 2,
        "D3: the 3 overflowed edges have 2D capacity 2");
}

/// Two hotspots apart: checks at which merge radius they join.
void checkMergeRadius(const Design &d) {
  // Overflowed runs on tiles x 0-2 and x 6-8 (4 tiles apart): radius 3
  // keeps them apart, radius 4 joins them.
  std::istringstream sol2("a 0\n(5,5,1)-(25,5,1)\n(65,5,1)-(85,5,1)\n!\nb 1\n(5,5,1)-(25,5,1)\n(65,5,1)-"
                          "(85,5,1)\n!\n");
  std::vector<diag::RouteNet> n2 = diag::readSolution(sol2, d.grid);
  diag::Result r3 = diag::analyze(d, n2, 3), r4 = diag::analyze(d, n2, 4);
  check(r3.clusters.size() == 2 && r4.clusters.size() == 1,
        "hotspots 4 tiles apart: two at merge radius 3, one at radius 4 (" + std::to_string(r3.clusters.size()) +
            ", " + std::to_string(r4.clusters.size()) + ")");
}

int run() {
  std::cout << "grdiag self test\n";
  const Design d = testDesign();
  // a and b both along row 0, x 0 -> 3 on layer 1: 3 edges each 2 over
  // (usage 4, cap 2) -> real overflow 6, 2D overflow 6 (layer 2 has no
  // horizontal capacity). c: pin tiles (8,0), (9,0), (9,2): row 0 x 8 -> 9 on
  // layer 1, via 1-2 at (9,0) (a corner), column 9 y 0 -> 2 on layer 2, and
  // a detour: MST = 1 + 2 = 3, wire 3. Its via is at a corner tile.
  std::istringstream sol("a 0\n(5,5,1)-(35,5,1)\n!\n"
                         "b 1\n(5,5,1)-(35,5,1)\n!\n"
                         "c 2\n(85,5,1)-(95,5,1)\n(95,5,1)-(95,5,2)\n(95,5,2)-(95,25,2)\n!\n");
  std::vector<diag::RouteNet> nets = diag::readSolution(sol, d.grid);
  diag::Result r = diag::analyze(d, nets, 3);
  check(nets.size() == 3 && nets[2].segs.size() == 3, "route file read: 3 nets, c has 3 segments");
  check(r.overflow3D == 6 && r.overflowedEdges == 3 && r.overflow2D == 6 && r.overflowOnClean2D == 0,
        "real overflow 6 on 3 edges, all of it 2D (" + std::to_string(r.overflow3D) + ", " +
            std::to_string(r.overflow2D) + ")");
  check(r.clusters.size() == 1 && r.clusters[0].overflow == 6 && r.clusters[0].box.x0 == 0 &&
            r.clusters[0].box.x1 == 3,
        "one hotspot, tiles x 0-3 of row 0, overflow 6");
  // Box grown by 5: x 0-8, y 0-2 -> a, b, and c (its wire starts at x 8).
  check(r.clusters[0].nets == 3 && r.oneBoxNets == 3, "nets touching the grown box: 3");
  check(r.wire == 9 && r.vias == 1 && r.viaCorner == 1 && r.corners == 1, "wire 3+3+3, one via at c's corner");
  check(r.mst == 3 + 3 + 3 && r.detourPos == 0 && r.detourNeg == 0, "each net's wire equals its pin-tile MST");
  check(diag::rmst({{0, 0}, {4, 0}, {4, 3}, {0, 3}}) == 10, "RMST of a 4 x 3 rectangle's corners is 10");
  checkInnerRing(r);
  checkMergeRadius(d);
  std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
  return failures == 0 ? 0 : 1;
}
} // namespace selftest

/// The main program: diagnoses one route, or runs the self-test.
int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    return selftest::run();
  }
  if (argc < 3 || argc > 4) {
    std::cerr << "usage: " << argv[0] << " <benchmark.gr> <solution.route> [merge_radius]\n";
    return 2;
  }
  int radius = argc == 4 ? std::atoi(argv[3]) : 3;
  Design d = gr_io::readGr(argv[1]);
  std::ifstream in(argv[2]);
  if (!in) {
    fail(std::string("cannot open ") + argv[2]);
  }
  std::vector<diag::RouteNet> sol = diag::readSolution(in, d.grid);
  diag::print(diag::analyze(d, sol, radius));
  return 0;
}
