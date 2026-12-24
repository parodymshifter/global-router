// g24_convert.h
//
// The second half of the ISPD 2024 / 2025 format code (split from g24_io.h so no file is over the 750-line limit):
// access-point checks and choice, the mapping into the router's gr_io::Design (toDesign), the .gr writer, and the
// solution writers and converter. Include g24_io.h (it includes this file); the types and readers it uses are there.

#pragma once

#include "g24_io.h"

namespace g24 {

// Every access point inside the grid (the evaluator indexes without checks).
inline bool checkAccessPointsNet(const Resources &r, const Net &n, std::string &err) {
  for (const std::vector<Access> &p : n.pins) {
    for (const Access &a : p) {
      if (a.x < 0 || a.x >= r.xSize || a.y < 0 || a.y >= r.ySize || a.z < 0 || a.z >= r.nLayers) {
        err = "net " + n.name + ": access point outside the grid";
        return false;
      }
    }
  }
  return true;
}
inline bool checkAccessPoints(const Resources &r, const std::vector<Net> &nets, std::string &err) {
  for (const Net &n : nets) {
    if (!checkAccessPointsNet(r, n, err)) {
      return false;
    }
  }
  return true;
}

/// The center of the box around all of a net's access points.
struct AccessCenter {
  int cx2, cy2; ///< twice the center's x and y (cx2, cy2)

  /// The center of net n, which has a pin.
  explicit AccessCenter(const Net &n) {
    int x0 = n.pins[0][0].x, x1 = x0, y0 = n.pins[0][0].y, y1 = y0;
    for (const auto &p : n.pins) {
      for (const Access &a : p) {
        x0 = std::min(x0, a.x);
        x1 = std::max(x1, a.x);
        y0 = std::min(y0, a.y);
        y1 = std::max(y1, a.y);
      }
    }
    cx2 = x0 + x1;
    cy2 = y0 + y1;
  }
  /// Twice the distance (dist) of an access point to the center.
  int dist(const Access &a) const { return std::abs(2 * a.x - cx2) + std::abs(2 * a.y - cy2); }
};

/// The cost of one combination idx of access points: the pin pairs that differ in x plus those that differ in y, then the
/// summed distance to the center.
inline std::pair<long long, long long> combinationCost(const Net &n, const std::vector<size_t> &idx, const AccessCenter &center) {
  std::pair<long long, long long> cost{0, 0};
  for (size_t i = 0; i < idx.size(); ++i) {
    const Access &ai = n.pins[i][idx[i]];
    cost.second += center.dist(ai);
    for (size_t j = 0; j < i; ++j) {
      const Access &aj = n.pins[j][idx[j]];
      cost.first += (ai.x != aj.x) + (ai.y != aj.y);
    }
  }
  return cost;
}

/// Steps idx to the next combination, the last pin fastest, as a nested loop would; false after the last one.
inline bool nextCombination(const Net &n, std::vector<size_t> &idx) {
  for (size_t i = idx.size(); i-- > 0;) {
    if (++idx[i] < n.pins[i].size()) {
      return true;
    }
    idx[i] = 0;
  }
  return false;
}

/// The best combination of access points over all of them; the first found wins ties.
inline std::vector<size_t> bestCombination(const Net &n, const AccessCenter &center) {
  std::vector<size_t> idx(n.pins.size(), 0), best = idx;
  std::pair<long long, long long> bestCost = combinationCost(n, idx, center);
  while (nextCombination(n, idx)) {
    const std::pair<long long, long long> cost = combinationCost(n, idx, center);
    if (cost < bestCost) {
      bestCost = cost;
      best = idx;
    }
  }
  return best;
}

/// Each pin's access point nearest the center; the first of equals.
inline std::vector<size_t> nearestToCenter(const Net &n, const AccessCenter &center) {
  std::vector<size_t> pick(n.pins.size(), 0);
  for (size_t i = 0; i < n.pins.size(); ++i) {
    for (size_t j = 1; j < n.pins[i].size(); ++j) {
      if (center.dist(n.pins[i][j]) < center.dist(n.pins[i][pick[i]])) {
        pick[i] = j;
      }
    }
  }
  return pick;
}

// Access-point choice (Part 105): returns the nets with each pin's chosen
// access point moved to the front (toDesign and convertSolution route to
// and fix at the first one; any access point still counts as covered).
// The rule is InstantGR's (ISPD 2024 contest winner; cuhk-eda/InstantGR,
// database.hpp net::init), with its box and center over every access point
// of the net:
//   up to 4 pins: every combination; fewest pin pairs that differ in x plus
//     pairs that differ in y (aligned pins -> straight wires, fewer bends),
//     then the smallest summed distance to the center; first found wins ties;
//   more pins: each pin's access point nearest the center (first wins ties).
inline void chooseAccessPointsNet(Net &n) {
  if (n.pins.empty()) {
    return;
  }
  const AccessCenter center(n);
  const std::vector<size_t> pick = n.pins.size() <= 4 ? bestCombination(n, center) : nearestToCenter(n, center);
  for (size_t i = 0; i < pick.size(); ++i) {
    std::swap(n.pins[i][0], n.pins[i][pick[i]]);
  }
}
inline std::vector<Net> chooseAccessPoints(const std::vector<Net> &nets) {
  std::vector<Net> out = nets;
  for (Net &n : out) {
    chooseAccessPointsNet(n);
  }
  return out;
}

inline int halfTracks(double tracks) { return tracks <= 0 ? 0 : static_cast<int>(2.0 * tracks + 1e-9); }

// One net into a Design, as net `id`, routed to each pin's first access
// point. keepName false leaves the name empty (the streaming path, which
// writes the solution from the netlist itself, never needs it).
inline void appendDesignNet(gr_io::Design &d, const Net &net, size_t id, bool keepName = true) {
  gr_io::Net n;
  if (keepName) {
    n.name = net.name;
  }
  n.id = static_cast<long long>(id);
  n.minWidth = 1;
  n.pins.reserve(net.pins.size());
  for (const std::vector<Access> &p : net.pins) {
    n.pins.push_back(gr_io::Pin{p[0].x, p[0].y, p[0].z});
  }
  d.nets.push_back(std::move(n));
}

/// Per layer 1 to reserveLayers: the pins below it in each GCell; empty for the other layers.
inline std::vector<std::vector<int>> countPinsBelow(const Resources &r, const std::vector<Net> &nets, int reserveLayers) {
  std::vector<std::vector<int>> below(r.nLayers);
  for (int z = 1; z <= reserveLayers && z < r.nLayers; ++z) {
    below[z].assign(static_cast<size_t>(r.xSize) * r.ySize, 0);
  }
  for (const Net &n : nets) {
    for (const std::vector<Access> &p : n.pins) {
      for (int z = std::max(1, p[0].z + 1); z <= reserveLayers && z < r.nLayers; ++z) {
        ++below[z][static_cast<size_t>(p[0].y) * r.xSize + p[0].x];
      }
    }
  }
  return below;
}

/// Calls f(x, y) for each edge of layer z, by its lower-left GCell, row by row.
template <class F> void forLayerEdges(const Resources &r, int z, const F &f) {
  const bool h = r.layers[z].dir == 0;
  for (int y = 0; y < (h ? r.ySize : r.ySize - 1); ++y) {
    for (int x = 0; x < (h ? r.xSize - 1 : r.xSize); ++x) {
      f(x, y);
    }
  }
}

/// The capacity most edges have, of those above 0; the least of equals, 0 when there is none. count: edges per capacity.
inline int commonestCapacity(const std::map<int, long long> &count) {
  long long best = -1;
  int def = 0;
  for (const auto &kv : count) {
    if (kv.first > 0 && kv.second > best) {
      best = kv.second;
      def = kv.first;
    }
  }
  return def;
}

/// A design's grid for the resources r, its layers' values set and its capacities still 0.
inline gr_io::RoutingGrid emptyGrid(const Resources &r) {
  gr_io::RoutingGrid g;
  g.nx = r.xSize;
  g.ny = r.ySize;
  g.nLayers = r.nLayers;
  g.llx = g.lly = 0;
  g.tileW = g.tileH = 10;
  g.minWidth.assign(r.nLayers, 1);
  g.minSpacing.assign(r.nLayers, 1);
  g.viaSpacing.assign(r.nLayers, 0);
  g.hCapLayer.assign(r.nLayers, 0);
  g.vCapLayer.assign(r.nLayers, 0);
  return g;
}

// The router's Design for a 2024 design (see the header for the mapping).
inline gr_io::Design toDesign(const Resources &r, const std::vector<Net> &nets, int reserve = 0,
                              int reserveLayers = 1) {
  gr_io::Design d;
  gr_io::RoutingGrid &g = d.grid;
  g = emptyGrid(r);
  const std::vector<std::vector<int>> pinsBelow = countPinsBelow(r, nets, reserve > 0 ? reserveLayers : 0);
  auto edgeCap = [&](int z, int x, int y) {
    int c = halfTracks(r.capacity(z, x, y));
    if (pinsBelow[z].empty()) {
      return c;
    }
    bool h = r.layers[z].dir == 0;
    int pins = pinsBelow[z][static_cast<size_t>(y) * r.xSize + x] +
               pinsBelow[z][static_cast<size_t>(h ? y : y + 1) * r.xSize + (h ? x + 1 : x)];
    return std::max(0, c - reserve * pins);
  };
  for (int z = 1; z < r.nLayers; ++z) {
    std::map<int, long long> count;
    forLayerEdges(r, z, [&](int x, int y) { ++count[edgeCap(z, x, y)]; });
    (r.layers[z].dir == 0 ? g.hCapLayer : g.vCapLayer)[z] = commonestCapacity(count);
  }
  g.allocate();
  for (int z = 1; z < r.nLayers; ++z) {
    const bool h = r.layers[z].dir == 0;
    forLayerEdges(r, z, [&](int x, int y) { (h ? g.hcap[g.hIndex(x, y, z)] : g.vcap[g.vIndex(x, y, z)]) = edgeCap(z, x, y); });
  }
  d.nets.reserve(nets.size());
  for (size_t i = 0; i < nets.size(); ++i) {
    appendDesignNet(d, nets[i], i);
  }
  return d;
}

// The Design's grid alone (no nets), for a caller that streams the nets in
// with appendDesignNet (Part 111). The same as toDesign's grid with no
// reservation.
inline gr_io::Design designGrid(const Resources &r) { return toDesign(r, {}); }

/// Writes the adjustments' count, then one adjustment per edge that differs from its layer's nominal capacity.
inline void writeAdjustments(const gr_io::RoutingGrid &g, std::ostream &o) {
  std::ostringstream adj;
  long long count = 0;
  auto adjust = [&](int x, int y, int x2, int y2, int l, int cap, int nominal) {
    if (cap != nominal) {
      adj << x << " " << y << " " << l + 1 << " " << x2 << " " << y2 << " " << l + 1 << " " << cap << "\n";
      ++count;
    }
  };
  for (int l = 0; l < g.nLayers; ++l) {
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x + 1 < g.nx; ++x) {
        adjust(x, y, x + 1, y, l, g.hcap[g.hIndex(x, y, l)], g.hCapLayer[l]);
      }
    }
    for (int y = 0; y + 1 < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        adjust(x, y, x, y + 1, l, g.vcap[g.vIndex(x, y, l)], g.vCapLayer[l]);
      }
    }
  }
  o << count << "\n" << adj.str();
}

// A Design as .gr text: nominal capacities from hCapLayer / vCapLayer, an
// adjustment for every edge that differs (layer by layer, horizontal edges
// then vertical, row by row), pins at tile centres.
inline void writeGr(const gr_io::Design &d, std::ostream &o) {
  const gr_io::RoutingGrid &g = d.grid;
  auto row = [&](const char *label, const std::vector<int> &v) {
    o << label;
    for (int x : v) {
      o << " " << x;
    }
    o << "\n";
  };
  o << "grid " << g.nx << " " << g.ny << " " << g.nLayers << "\n";
  row("vertical capacity", g.vCapLayer);
  row("horizontal capacity", g.hCapLayer);
  row("minimum width", g.minWidth);
  row("minimum spacing", g.minSpacing);
  row("via spacing", g.viaSpacing);
  o << g.llx << " " << g.lly << " " << g.tileW << " " << g.tileH << "\nnum net " << d.nets.size() << "\n";
  for (const gr_io::Net &n : d.nets) {
    o << n.name << " " << n.id << " " << n.pins.size() << " " << n.minWidth << "\n";
    for (const gr_io::Pin &p : n.pins) {
      o << g.llx + p.x * g.tileW + g.tileW / 2 << " " << g.lly + p.y * g.tileH + g.tileH / 2 << " " << p.layer + 1
        << "\n";
    }
  }
  writeAdjustments(g, o);
}

/// A segment (seg) of a solution.
struct Seg {
  int xl, yl, zl, xh, yh, zh; ///< its low corner (xl, yl, zl) and high corner (xh, yh, zh)
};

/// What a converted solution holds (report).
struct SolutionReport {
  long long nets = 0, wires = 0, vias = 0, droppedZero = 0, pinFixes = 0, unroutedNets = 0; ///< counts: nets, wires, vias, pieces dropped (zero length, or not straight), pin fixes, and unrouted nets
  long long layer0Wires = 0; ///< ISPD 2025: wires on the bottom layer (the evaluator rejects them)
};

inline void appendInt(std::string &o, long long v);

// ISPD 2025 (Part 125): appends one segment (seg) in DEF units -- GCell centres, the
// .cap's layer names, a via one layer at a time (the evaluator takes a via
// only between adjacent layers).
inline void appendSeg25(const Resources &r, const Seg &g, std::string &o, SolutionReport &rep) {
  const long long P = r.gcellDbu, h = r.gcellDbu / 2;
  auto point = [&](int x, int y, int z) {
    appendInt(o, x * P + h);
    o.push_back(' ');
    appendInt(o, y * P + h);
    o.push_back(' ');
    o += r.layers[static_cast<size_t>(z)].name;
  };
  if (g.zl == g.zh) {
    point(g.xl, g.yl, g.zl);
    o.push_back(' ');
    point(g.xh, g.yh, g.zh);
    o.push_back('\n');
    ++rep.wires;
    if (g.zl == 0) {
      ++rep.layer0Wires;
    }
    return;
  }
  for (int z = g.zl; z < g.zh; ++z) {
    point(g.xl, g.yl, z);
    o.push_back(' ');
    point(g.xl, g.yl, z + 1);
    o.push_back('\n');
    ++rep.vias;
  }
}

// A router solution in .gr text (real coordinates on toDesign's 10 x 10
// tiles; net headers "name id", id = the net's index) as ISPD 2024 GCell
// segments: a wire keeps its layer and runs low to high; a via runs z low
// to z high; zero-length pieces are dropped. Then every pin must be covered
// at one of its access points (the evaluator reaches only access points the
// net covers): a pin whose chosen access point is not covered gets a via
// between its layer and the nearest layer the net covers at that GCell; a
// net with no segments (all pins in one GCell) gets a via stack over its
// pins' layers there, at least one layer pair.
// One net's ISPD 2024 segments from its route's pieces (tile coordinates,
// low to high), with the pin-coverage fixes -- see convertSolution.
/** The grid points (x, y, z) that a net's kept segments touch, kept in a set (the reference form). */
struct SetCoverage {
  std::set<std::tuple<int, int, int>> pts; ///< the points touched (pts)

  /** Covers a segment: marks every grid point a segment touches: a wire's points on its layer, a via's points on its column. */
  void cover(const Seg &g) {
    if (g.zl == g.zh) {
      for (int x = g.xl; x <= g.xh; ++x) {
        for (int y = g.yl; y <= g.yh; ++y) {
          pts.insert({x, y, g.zl});
        }
      }
    } else {
      for (int z = g.zl; z <= g.zh; ++z) {
        pts.insert({g.xl, g.yl, z});
      }
    }
  }

  /** Has (x, y, z): true if a segment touched the point. */
  bool has(int x, int y, int z) const {
    return pts.count({x, y, z}) != 0;
  }
};

/** Keeps a net's real segments (dropping zero-length and non-straight ones, which are counted) and covers them. */
template <class Cov>
void keepRealSegs(const std::vector<Seg> &netSegs, std::vector<Seg> &out, Cov &cov, SolutionReport &rep) {
  for (const Seg &g : netSegs) {
    bool via = g.xl == g.xh && g.yl == g.yh;
    if ((via && g.zl == g.zh) || (!via && g.zl != g.zh)) {
      ++rep.droppedZero; // zero-length, or not a straight piece
      continue;
    }
    out.push_back(g);
    cov.cover(g);
  }
}

/** Gives a net with no kept segment one via at its first pin's column, so the net is not empty. */
template <class Cov>
void addLoneVia(const Resources &r, const Net &n, std::vector<Seg> &out, Cov &cov) {
  const Access &a0 = n.pins[0][0];
  int zl = a0.z, zh = a0.z;
  for (const std::vector<Access> &p : n.pins) {
    if (p[0].x == a0.x && p[0].y == a0.y) {
      zl = std::min(zl, p[0].z);
      zh = std::max(zh, p[0].z);
    }
  }
  if (zh == zl) {
    if (zh + 1 < r.nLayers) {
      ++zh;
    } else {
      --zl;
    }
  }
  Seg v{a0.x, a0.y, zl, a0.x, a0.y, zh};
  out.push_back(v);
  cov.cover(v);
}

/** Adds a short via for every pin none of whose access points is covered, counting each fix. */
template <class Cov>
void fixUncoveredPins(const Resources &r, const Net &n, std::vector<Seg> &out, Cov &cov, SolutionReport &rep) {
  for (const std::vector<Access> &p : n.pins) {
    bool ok = false;
    for (const Access &a : p) {
      ok = ok || cov.has(a.x, a.y, a.z);
    }
    if (ok) {
      continue;
    }
    const Access &a = p[0];
    int best = -1;
    for (int z = 0; z < r.nLayers; ++z) {
      if (cov.has(a.x, a.y, z) && (best < 0 || std::abs(z - a.z) < std::abs(best - a.z))) {
        best = z;
      }
    }
    if (best < 0) {
      best = a.z + 1 < r.nLayers ? a.z + 1 : a.z - 1; // nothing here at all: a lone via (still open)
    }
    Seg v{a.x, a.y, std::min(a.z, best), a.x, a.y, std::max(a.z, best)};
    out.push_back(v);
    cov.cover(v);
    ++rep.pinFixes;
  }
}

/** Chooses a net's final segments: its real ones, a lone via if none, and a via for every uncovered pin. */
template <class Cov>
std::vector<Seg> chooseNetSegs(const Resources &r, const Net &n, const std::vector<Seg> &netSegs, Cov &cov,
                               SolutionReport &rep) {
  ++rep.nets;
  std::vector<Seg> out;
  out.reserve(netSegs.size() + n.pins.size());
  keepRealSegs(netSegs, out, cov, rep);
  if (out.empty()) {
    ++rep.unroutedNets;
    if (!n.pins.empty()) {
      addLoneVia(r, n, out, cov);
    }
  }
  fixUncoveredPins(r, n, out, cov, rep);
  return out;
}

/** Writes a net's segments between its name and the closing bracket, counting wires and vias. */
inline void writeNetSegs(const Resources &r, const Net &n, const std::vector<Seg> &out, std::ostream &o,
                         SolutionReport &rep) {
  o << n.name << "\n(\n";
  if (r.ppa) { // ISPD 2025
    std::string t;
    for (const Seg &g : out) {
      appendSeg25(r, g, t, rep);
    }
    o << t;
  } else {
    for (const Seg &g : out) {
      o << g.xl << " " << g.yl << " " << g.zl << " " << g.xh << " " << g.yh << " " << g.zh << "\n";
      if (g.zl == g.zh) {
        ++rep.wires;
      } else {
        ++rep.vias;
      }
    }
  }
  o << ")\n";
}

inline void emitNetSolution(const Resources &r, const Net &n, const std::vector<Seg> &netSegs, std::ostream &o,
                            SolutionReport &rep) {
  SetCoverage cov;
  const std::vector<Seg> out = chooseNetSegs(r, n, netSegs, cov, rep);
  writeNetSegs(r, n, out, o, rep);
}

// pd37route (Part 117): emitNetSolution's text appended to a string, the
// same characters and counts. Coverage is only ever asked at pin access
// points and pin GCells (every layer), so only those points are tracked --
// marked by every kept segment, then by each pin fix in order, as before.
inline void appendInt(std::string &o, long long v) {
  char b[24];
  int n = 0;
  bool neg = v < 0;
  unsigned long long u = neg ? 0ULL - static_cast<unsigned long long>(v) : static_cast<unsigned long long>(v);
  do {
    b[n++] = static_cast<char>('0' + u % 10);
    u /= 10;
  } while (u);
  if (neg) {
    o.push_back('-');
  }
  while (n) {
    o.push_back(b[--n]);
  }
}
/** Coverage tracked only at a net's query points (each pin's access points and its first access point's GCell on
 *  every layer), which is all the pin fixes ever ask about. */
struct QueryCoverage {
  std::vector<Access> q; ///< the query points (q)
  std::vector<uint64_t> qk; ///< the query points' keys (qk), sorted
  std::vector<char> cov; ///< whether each is covered (cov)

  /** Packs a grid point into one sortable key. */
  static uint64_t key(int x, int y, int z) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 40) ^
           (static_cast<uint64_t>(static_cast<uint32_t>(y)) << 16) ^ static_cast<uint64_t>(static_cast<uint32_t>(z));
  }

  /** Collects the query points of net `n` (nothing is covered yet). */
  QueryCoverage(const Resources &r, const Net &n) {
    for (const std::vector<Access> &p : n.pins) {
      for (const Access &a : p) {
        q.push_back(a);
      }
      for (int z = 0; z < r.nLayers; ++z) {
        q.push_back({p[0].x, p[0].y, z});
      }
    }
    qk.resize(q.size());
    for (size_t i = 0; i < q.size(); ++i) {
      qk[i] = key(q[i].x, q[i].y, q[i].z);
    }
    std::sort(qk.begin(), qk.end());
    qk.erase(std::unique(qk.begin(), qk.end()), qk.end());
    cov.assign(qk.size(), 0);
  }

  /** Index of a query point, or -1 if it is not one. */
  long long idxOf(int x, int y, int z) const {
    uint64_t k = key(x, y, z);
    auto it = std::lower_bound(qk.begin(), qk.end(), k);
    return it != qk.end() && *it == k ? static_cast<long long>(it - qk.begin()) : -1;
  }

  /** Marks every query point inside the segment (the same points SetCoverage::cover would insert). */
  void cover(const Seg &g) {
    for (size_t i = 0; i < q.size(); ++i) {
      const Access &a = q[i];
      bool in = g.zl == g.zh ? (a.z == g.zl && a.x >= g.xl && a.x <= g.xh && a.y >= g.yl && a.y <= g.yh)
                             : (a.x == g.xl && a.y == g.yl && a.z >= g.zl && a.z <= g.zh);
      if (in) {
        cov[static_cast<size_t>(idxOf(a.x, a.y, a.z))] = 1;
      }
    }
  }

  /** Has (x, y, z): true if a segment covered the point. */
  bool has(int x, int y, int z) const {
    long long i = idxOf(x, y, z);
    return i >= 0 && cov[static_cast<size_t>(i)];
  }
};

/** Appends a net's segments to `o` as text, counting wires and vias. */
inline void appendNetSegs(const Resources &r, const Net &n, const std::vector<Seg> &out, std::string &o,
                          SolutionReport &rep) {
  o += n.name;
  o += "\n(\n";
  if (r.ppa) { // ISPD 2025
    for (const Seg &g : out) {
      appendSeg25(r, g, o, rep);
    }
    o += ")\n";
    return;
  }
  for (const Seg &g : out) {
    appendInt(o, g.xl);
    o.push_back(' ');
    appendInt(o, g.yl);
    o.push_back(' ');
    appendInt(o, g.zl);
    o.push_back(' ');
    appendInt(o, g.xh);
    o.push_back(' ');
    appendInt(o, g.yh);
    o.push_back(' ');
    appendInt(o, g.zh);
    o.push_back('\n');
    if (g.zl == g.zh) {
      ++rep.wires;
    } else {
      ++rep.vias;
    }
  }
  o += ")\n";
}

inline void emitNetSolutionFast(const Resources &r, const Net &n, const std::vector<Seg> &netSegs, std::string &o,
                                SolutionReport &rep) {
  QueryCoverage cov(r, n);
  const std::vector<Seg> out = chooseNetSegs(r, n, netSegs, cov, rep);
  appendNetSegs(r, n, out, o, rep);
}

/// Reads a route's segment line, "(x,y,layer)-(x,y,layer)" in real coordinates, into seg, low corner first; false on another text.
inline bool parseRouteSegment(const std::string &s, Seg &seg) {
  long long x1, y1, l1, x2, y2, l2;
  if (std::sscanf(s.c_str(), "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6) {
    return false;
  }
  auto tile = [](long long v) { return static_cast<int>(v / 10); };
  const int ax = tile(x1), ay = tile(y1), az = static_cast<int>(l1) - 1, bx = tile(x2), by = tile(y2),
            bz = static_cast<int>(l2) - 1;
  seg = {std::min(ax, bx), std::min(ay, by), std::min(az, bz), std::max(ax, bx), std::max(ay, by), std::max(az, bz)};
  return true;
}

/// The net of a route's net header, "name id ..."; stops the program when the netlist has no such net there.
inline long long netOfHeader(const std::string &s, const std::vector<Net> &nets) {
  std::istringstream hs(s);
  std::string name;
  long long id = -1;
  hs >> name >> id;
  if (id < 0 || id >= static_cast<long long>(nets.size()) || nets[static_cast<size_t>(id)].name != name) {
    gr_io::fail("solution net header '" + s + "' does not match the netlist");
  }
  return id;
}

inline SolutionReport convertSolution(const Resources &r, const std::vector<Net> &nets, std::istream &sol,
                                      std::ostream &o) {
  SolutionReport rep;
  std::vector<std::vector<Seg>> segs(nets.size());
  std::string line;
  long long cur = -1;
  while (std::getline(sol, line)) {
    line = trimEnd(line);
    size_t b = line.find_first_not_of(" \t");
    if (b == std::string::npos) {
      continue;
    }
    std::string s = line.substr(b);
    if (s == "!") {
      cur = -1;
    } else if (s[0] != '(') {
      cur = netOfHeader(s, nets);
    } else if (Seg seg; cur >= 0 && parseRouteSegment(s, seg)) {
      segs[static_cast<size_t>(cur)].push_back(seg);
    }
  }
  for (size_t ni = 0; ni < nets.size(); ++ni) {
    emitNetSolution(r, nets[ni], segs[ni], o, rep);
  }
  return rep;
}

} // namespace g24
