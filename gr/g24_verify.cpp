// g24_verify.cpp -- verifier and scorer for the ISPD 2024 global routing
// format (.cap resources, .net netlist, GCell-coordinate solution), roadmap
// step 3. Built before any router reads the format, as gr_verify.cpp was for
// ISPD 2008 (CLAUDE.md, build order 1).
//
//   g24_verify <design.cap> <design.net> <solution>   score + legality
//   g24_verify --selftest
//   g24_verify <design.cap> <design.net> <solution> --demand out.txt
//     also writes each GCell's demand in tracks ((2 x wire + via) / 2, half tracks halved), laid out as the
//     .cap's capacity rows: layer by layer, ySize rows of xSize values (Part 278: a .cap with a set of nets'
//     demand taken off, so the other nets can be routed around them exactly).
//   g24_verify <design.cap> <design.net> <solution> --grid out.grid [max_side [max|mean]]
//     also writes a per-GCell congestion grid for the 3D viewer
//     (gpu/grview.mm; grmap.cpp's GRMAP1 format): each GCell's worst
//     routing layer by demand / capacity, classed as grmap does (violet
//     <= 50%, blue 50-75%, green 75-90%, yellow 90-<100%, orange exactly
//     full, red over; a layer with no capacity but demand is red; a GCell
//     with no capacity on any layer is blocked). With max_side, blocks of
//     ceil(max(x, y) / max_side) GCells are pooled: "max" (default) keeps
//     the worst class, then highest ratio, so a single hot GCell survives;
//     "mean" averages the GCells' ratios (each capped at 3; blocked ones
//     left out) and classes the average, so a block reads red only when it
//     is over capacity on average -- at 4x4 and up, max-pooling turns most
//     of a congested design red.
//
// The scoring rules replicate the contest evaluator (ISPD24 contest,
// evaluator.cpp as distributed with cuhk-eda/InstantGR, run/evaluator.cpp),
// read line by line; ISPD24_FORMAT.md at the repo root records them. In
// short:
//   .cap  line 1: nLayers xSize ySize
//         line 2: unitLengthCost unitViaCost overflowCost[0..nLayers-1]
//         xSize-1 horizontal GCell pitches, then ySize-1 vertical ones
//         per layer: "name direction minLength", then ySize rows of xSize
//         capacities (tracks, may be fractional). Layer 0 is not routable.
//   .net  a net name line, "(", one "[(z, x, y), (z, x, y), ...]" line per
//         pin listing its access points, ")".
//   solution: a net name line, "(", "xl yl zl xh yh zh" segments (a wire
//         on one layer along its direction with xl < xh or yl < yh, or a
//         via with equal x, y and zl < zh), ")".
//   Scoring: wire demand 1 track on GCells [lo, hi) of the run; a via
//   between z and z+1 at (x, y) that the net does not already cover on
//   layer z adds half a track to each of the two layer-z GCells beside it
//   along that layer's direction (a full track to the one inside at the
//   grid edge). Per routing-layer GCell: exp(0.5 * (demand - capacity)) when
//   capacity > 0.001, exp(0.75 * 2 * demand) when capacity is 0 and demand
//   > 0 -- every GCell counts, used or not. Costs: unitLength * sum of wire
//   pitch lengths + unitVia * vias (each layer crossing) + sum over layers
//   of overflowCost[z] * that layer's GCell sum.
//
// Beyond the official evaluator (which asserts or exits on them), every
// structural problem is reported, not crashed on: out-of-range or reversed
// coordinates, wires on layer 0 or against a layer's direction, diagonal
// segments, unknown or repeated nets, unconnected pins, nets missing from
// the solution. A solution with any of these is ILLEGAL; its costs are
// still printed for diagnosis.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "g24_io.h"

namespace g24 {

// The format types and readers (Layer, Resources, Access, Net,
// readResources, readNets) live in g24_io.h, shared with the bridge and
// the native routers.

/// The report: a solution's score and problems.
struct Report {
  double wlCost = 0, viaCost = 0, overflowCost = 0, total = 0; ///< the costs of wire length (wl), vias and overflow, and their total
  long long wireLength = 0, vias = 0; ///< wire length, and the number of vias
  long long opens = 0, missing = 0, structural = 0; ///< open nets, missing nets, and structural problems
  double maxOverflowTracks = 0;  ///< max over GCells of demand - capacity (tracks)
  long long overflowedGcells = 0; ///< GCells with demand > capacity
  /// Per layer (diagnostic, not part of the score): the weighted overflow
  /// cost, the part of it on GCells over capacity, the part a zero-via-demand
  /// solution would pay (wire demand only), and the floor (no demand at all).
  struct LayerDetail {
    double loss = 0, lossOver = 0, lossWireOnly = 0, floor = 0; ///< loss, overflow cost: in all, on GCells over capacity, from wire only, and with no demand at all (floor)
    long long over = 0; ///< GCells over capacity
  };
  std::vector<LayerDetail> layers; ///< the details per layer
  std::vector<std::string> problems; ///< problems found: first few structural messages
  /// Whether the solution is legal.
  bool legal() const { return opens == 0 && missing == 0 && structural == 0; }
};

/// The scorer: the contest's evaluation of a solution.
class Scorer {
public:
  /// A scorer for the resources r.
  explicit Scorer(const Resources &r) : r_(r) {
    size_t n = static_cast<size_t>(r.nLayers) * r.xSize * r.ySize;
    flag_.assign(n, -1);
    wire_.assign(n, 0);
    viaDemand_.assign(n, 0);
  }

  /// Scores the solution `sol` of these nets.
  Report score(const std::vector<Net> &nets, std::istream &sol) {
    Scan sc(nets, r_.nLayers);
    scanSolution(nets, sol, sc);
    // Costs, in the evaluator's order (z, then x, then y).
    for (int z = 0; z < r_.nLayers; ++z) {
      costLayer(z, sc.viasPerLayer, sc.rep);
    }
    sc.rep.total = sc.rep.overflowCost + sc.rep.viaCost + sc.rep.wlCost;
    return std::move(sc.rep);
  }

  /// Part 278, after score(): the demand rows described in the file header.
  std::string demandText() const {
    std::string o;
    char buf[32];
    for (int z = 0; z < r_.nLayers; ++z) {
      for (int y = 0; y < r_.ySize; ++y) {
        for (int x = 0; x < r_.xSize; ++x) {
          size_t i = idx(z, x, y);
          std::snprintf(buf, sizeof buf, x ? " %g" : "%g", (2.0 * wire_[i] + viaDemand_[i]) / 2.0);
          o += buf;
        }
        o += '\n';
      }
    }
    return o;
  }

  /// After score(): the per-GCell grid described in the file header.
  struct Grid {
    int nx = 0, ny = 0; ///< its size in blocks, nx and ny
    std::vector<float> ratio;   ///< ratio per GCell, row-major, y * nx + x
    std::vector<uint8_t> cls; ///< class (cls) of each block: 0 to 4 by use, 5 over capacity, 6 blocked
  };
  /// The congestion grid with at most maxSide blocks a side (0: one per GCell); mean: averaged, not the worst GCell.
  Grid congestionGrid(int maxSide, bool mean = false) const {
    int bs = 1;
    if (maxSide > 0) {
      bs = std::max(1, (std::max(r_.xSize, r_.ySize) + maxSide - 1) / maxSide);
    }
    Grid gr;
    gr.nx = (r_.xSize + bs - 1) / bs;
    gr.ny = (r_.ySize + bs - 1) / bs;
    gr.ratio.assign(static_cast<size_t>(gr.nx) * gr.ny, 0.0f);
    gr.cls.assign(static_cast<size_t>(gr.nx) * gr.ny, 6);
    if (mean) {
      poolMean(gr, bs);
    } else {
      poolWorst(gr, bs);
    }
    return gr;
  }

private:
  const Resources &r_;

  /** How congested one GCell is. */
  struct Use {
    int cls = 6;     ///< its class (cls): 0 to 4 by use, 5 over capacity, 6 blocked
    float ratio = 0; ///< its ratio of demand to capacity

    /** Whether this use is worse than b; blocked is the least informative. */
    bool worseThan(const Use &b) const {
      const int rank = cls == 6 ? -1 : cls, rankB = b.cls == 6 ? -1 : b.cls;
      return rank > rankB || (cls == b.cls && ratio > b.ratio);
    }
  };

  /** The use of GCell (x, y) on layer z. */
  Use layerUse(int z, int x, int y) const {
    const size_t i = idx(z, x, y);
    const double d = (2.0 * wire_[i] + viaDemand_[i]) / 2.0, c = r_.capacity(z, x, y);
    if (c > 0.001) {
      const float q = static_cast<float>(d / c);
      return {d > c + 1e-9 ? 5 : d > c - 1e-9 ? 4 : q >= 0.9f ? 3 : q > 0.75f ? 2 : q > 0.5f ? 1 : 0, q};
    }
    return d > 0 ? Use{5, 3.0f} : Use{};
  }

  /** The worst use of GCell (x, y) over the routable layers. */
  Use worstUse(int x, int y) const {
    Use worst;
    for (int z = 1; z < r_.nLayers; ++z) {
      const Use u = layerUse(z, x, y);
      if (u.worseThan(worst)) {
        worst = u;
      }
    }
    return worst;
  }

  /** Fills the grid with the worst use in each block of bs x bs GCells. */
  void poolWorst(Grid &gr, int bs) const {
    for (int x = 0; x < r_.xSize; ++x) {
      for (int y = 0; y < r_.ySize; ++y) {
        const size_t o = static_cast<size_t>(y / bs) * gr.nx + x / bs;
        const Use u = worstUse(x, y);
        if (u.worseThan({gr.cls[o], gr.ratio[o]})) {
          gr.cls[o] = static_cast<uint8_t>(u.cls);
          gr.ratio[o] = u.ratio;
        }
      }
    }
  }

  /** Fills the grid with the mean use in each block of bs x bs GCells; a block with only blocked GCells stays blocked. */
  void poolMean(Grid &gr, int bs) const {
    std::vector<double> sum(gr.ratio.size(), 0.0);
    std::vector<int> cnt(gr.ratio.size(), 0);
    for (int x = 0; x < r_.xSize; ++x) {
      for (int y = 0; y < r_.ySize; ++y) {
        const size_t o = static_cast<size_t>(y / bs) * gr.nx + x / bs;
        const Use u = worstUse(x, y);
        if (u.cls != 6) {
          sum[o] += std::min(3.0f, u.ratio);
          ++cnt[o];
        }
      }
    }
    for (size_t o = 0; o < gr.ratio.size(); ++o) {
      if (cnt[o] == 0) {
        continue; // blocked
      }
      double q = sum[o] / cnt[o];
      gr.ratio[o] = static_cast<float>(q);
      gr.cls[o] = q > 1 + 1e-9 ? 5 : q > 1 - 1e-9 ? 4 : q >= 0.9 ? 3 : q > 0.75 ? 2 : q > 0.5 ? 1 : 0;
    }
  }

  std::vector<int> flag_, wire_, viaDemand_;

  /** What one pass over a solution file carries from line to line, and the report it fills. */
  struct Scan {
    Report rep; ///< the report (rep) being filled
    std::unordered_map<std::string, int> byName; ///< each net's index, by name
    std::vector<char> seen; ///< whether each net was seen in the solution
    std::vector<long long> viasPerLayer; ///< vias per layer
    int cur = -1; ///< cur: the current net's index, -1 outside a net
    bool inBody = false, skipping = false, bad = false; ///< whether the scan is in a net's body, is skipping an unknown net, or met a bad line
    std::vector<std::array<int, 3>> viaLoc; ///< via locations: x, y, z (lower layer)

    /** Starts a scan: indexes the nets by name for a solution over `nLayers` layers. */
    Scan(const std::vector<Net> &nets, int nLayers) : seen(nets.size(), 0), viasPerLayer(nLayers, 0) {
      for (size_t i = 0; i < nets.size(); ++i) {
        byName[nets[i].name] = static_cast<int>(i);
      }
    }

    /** Counts a structural problem and keeps the first few messages. */
    void problem(const std::string &m) {
      ++rep.structural;
      if (rep.problems.size() < 20) {
        rep.problems.push_back(m);
      }
    }

    /** Counts a problem inside the current segment line and marks the net bad. */
    void badSegment(const std::string &m) {
      problem(m);
      bad = true;
    }
  };

  /** The six numbers of one segment line. */
  struct SegLine {
    int xl, yl, zl, xh, yh, zh; ///< its two ends, (xl, yl, zl) and (xh, yh, zh)
  };

  /** Handles a line outside any net: the name of the next net, or an unknown one to skip. */
  void startNet(const std::string &line, Scan &sc) {
    auto it = sc.byName.find(line);
    if (it == sc.byName.end()) {
      sc.problem("unknown net '" + line + "'");
      sc.skipping = true;
      sc.inBody = false;
      return;
    }
    sc.cur = it->second;
    if (sc.seen[sc.cur]) {
      sc.problem("net " + line + " appears twice");
    }
    sc.seen[sc.cur] = 1;
    sc.inBody = false;
    sc.bad = false;
    sc.viaLoc.clear();
  }

  /** Handles the closing bracket of a net: charges its vias and counts it open if bad or disconnected. */
  void endNet(const std::vector<Net> &nets, Scan &sc) {
    if (!sc.skipping) {
      finishNet(sc.cur, sc.viaLoc);
      if (sc.bad || !connected(nets[sc.cur], sc.cur, static_cast<int>(nets.size()))) {
        ++sc.rep.opens;
      }
    }
    sc.cur = -1;
    sc.skipping = false;
    sc.inBody = false;
  }

  /** Marks a checked straight wire's GCells: the owner flag on all of them, the wire count on all but the last. */
  void markWire(const SegLine &s, int net) {
    if (r_.layers[s.zl].dir == 0) {
      for (int x = s.xl; x < s.xh; ++x) {
        flag_[idx(s.zl, x, s.yl)] = net;
        ++wire_[idx(s.zl, x, s.yl)];
      }
      flag_[idx(s.zl, s.xh, s.yl)] = net;
    } else {
      for (int y = s.yl; y < s.yh; ++y) {
        flag_[idx(s.zl, s.xl, y)] = net;
        ++wire_[idx(s.zl, s.xl, y)];
      }
      flag_[idx(s.zl, s.xl, s.yh)] = net;
    }
  }

  /** True if the point is inside the grid. */
  bool inGrid(int x, int y, int z) const {
    return x >= 0 && x < r_.xSize && y >= 0 && y < r_.ySize && z >= 0 && z < r_.nLayers;
  }

  /** Handles a segment that changes layers: a via stack, or a problem. */
  static void scanVia(const Net &net, const SegLine &s, const std::string &line, Scan &sc) {
    if (s.xl != s.xh || s.yl != s.yh || s.zl > s.zh) {
      sc.badSegment("net " + net.name + ": malformed via '" + line + "'");
      return;
    }
    for (int z = s.zl; z < s.zh; ++z) {
      ++sc.viasPerLayer[z];
      sc.viaLoc.push_back({s.xl, s.yl, z});
    }
  }

  /** Handles one segment line of the current net: a via stack or a wire, or a problem. */
  void scanSegment(const Net &net, const std::string &line, Scan &sc) {
    std::istringstream ss(line);
    SegLine s;
    if (!(ss >> s.xl >> s.yl >> s.zl >> s.xh >> s.yh >> s.zh)) {
      sc.badSegment("net " + net.name + ": unreadable segment '" + line + "'");
      return;
    }
    if (!inGrid(s.xl, s.yl, s.zl) || !inGrid(s.xh, s.yh, s.zh)) {
      sc.badSegment("net " + net.name + ": segment outside the grid '" + line + "'");
      return;
    }
    if (s.zl != s.zh) {
      scanVia(net, s, line, sc);
      return;
    }
    if (s.zl == 0) {
      sc.badSegment("net " + net.name + ": wire on layer 0 '" + line + "'");
      return;
    }
    const bool horizontal = r_.layers[s.zl].dir == 0;
    const bool direct = horizontal ? (s.xh > s.xl && s.yh == s.yl) : (s.yh > s.yl && s.xh == s.xl);
    if (!direct) {
      sc.badSegment("net " + net.name + (horizontal ? ": not a left-to-right wire on horizontal layer "
                                                     : ": not a bottom-to-top wire on vertical layer ") +
                    std::to_string(s.zl) + " '" + line + "'");
      return;
    }
    markWire(s, sc.cur);
  }

  /** Reads a whole solution file, filling the wire, flag and via state and the structural counts. */
  void scanSolution(const std::vector<Net> &nets, std::istream &sol, Scan &sc) {
    std::string line;
    while (std::getline(sol, line)) {
      line = trimEnd(line);
      if (line.empty()) {
        continue;
      }
      if (sc.cur < 0 && !sc.skipping) {
        startNet(line, sc);
      } else if (line[0] == '(') {
        sc.inBody = true;
      } else if (line[0] == ')') {
        endNet(nets, sc);
      } else if (sc.skipping) {
        continue;
      } else if (!sc.inBody) {
        sc.problem("net " + nets[sc.cur].name + ": segment before '('");
      } else {
        scanSegment(nets[sc.cur], line, sc);
      }
    }
    if (sc.cur >= 0 || sc.skipping) {
      sc.problem("solution ends inside a net");
    }
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!sc.seen[i]) {
        ++sc.rep.missing;
      }
    }
  }

  /** The evaluator's overflow loss of one GCell for a demand (half tracks) and a capacity. */
  static double cellLoss(double demand, double c) {
    if (c > 0.001) {
      return std::exp(0.5 * ((demand - 2.0 * c) / 2.0));
    }
    if (c >= 0 && demand > 0) {
      return std::exp(0.5 * (1.5 * demand));
    }
    return 0.0;
  }

  /** Sums layer z's GCells: loss, overflowed GCells and wire length; returns the wire length. */
  unsigned long long sumLayer(int z, double &layerLoss, Report::LayerDetail &det, Report &rep) const {
    unsigned long long wl = 0;
    for (int x = 0; x < r_.xSize; ++x) {
      for (int y = 0; y < r_.ySize; ++y) {
        size_t i = idx(z, x, y);
        double demand = 2.0 * wire_[i] + viaDemand_[i]; // half tracks
        double c = r_.capacity(z, x, y);
        double l = cellLoss(demand, c);
        layerLoss += l;
        det.lossWireOnly += cellLoss(2.0 * wire_[i], c);
        det.floor += cellLoss(0, c);
        double over = demand / 2.0 - c;
        if (over > 1e-9) {
          ++rep.overflowedGcells;
          ++det.over;
          det.lossOver += l;
          rep.maxOverflowTracks = std::max(rep.maxOverflowTracks, over);
        }
        if (r_.layers[z].dir == 0 && x + 1 < r_.xSize) {
          wl += static_cast<unsigned long long>(wire_[i]) * r_.xPitch[x];
        } else if (r_.layers[z].dir == 1 && y + 1 < r_.ySize) {
          wl += static_cast<unsigned long long>(wire_[i]) * r_.yPitch[y];
        }
      }
    }
    return wl;
  }

  /** Adds layer z's via, wire and overflow costs to the report. */
  void costLayer(int z, const std::vector<long long> &viasPerLayer, Report &rep) const {
    rep.vias += viasPerLayer[z];
    if (z == 0) {
      rep.viaCost += static_cast<double>(viasPerLayer[z]) * r_.unitVia;
      return;
    }
    double layerLoss = 0;
    Report::LayerDetail det;
    const unsigned long long wl = sumLayer(z, layerLoss, det, rep);
    rep.wireLength += static_cast<long long>(wl);
    rep.overflowCost += layerLoss * r_.overflowCost[z];
    det.loss = layerLoss * r_.overflowCost[z];
    det.lossOver *= r_.overflowCost[z];
    det.lossWireOnly *= r_.overflowCost[z];
    det.floor *= r_.overflowCost[z];
    rep.layers.resize(z + 1);
    rep.layers[z] = det;
    rep.viaCost += static_cast<double>(viasPerLayer[z]) * r_.unitVia;
    rep.wlCost += static_cast<double>(wl) * r_.unitLength;
  }

  size_t idx(int z, int x, int y) const {
    return (static_cast<size_t>(z) * r_.xSize + x) * r_.ySize + y;
  }

  /** Adds a via's demand on layer z: half a track on each of its GCell's two edges along the layer, or both halves on the one it has. */
  void chargeVia(int x, int y, int z) {
    const bool h = r_.layers[z].dir == 0;
    const int at = h ? x : y, last = (h ? r_.xSize : r_.ySize) - 1;
    const bool before = at > 0, after = at < last; // whether it has an edge on either side
    if (before) {
      viaDemand_[h ? idx(z, x - 1, y) : idx(z, x, y - 1)] += after ? 1 : 2;
    }
    if (after) {
      viaDemand_[idx(z, x, y)] += before ? 1 : 2;
    }
  }

  // The evaluator's update_stacked_via_counter: a via at (x, y) from layer z
  // adds demand on layer z unless the net already covers (z, x, y); then
  // every via's two ends are marked as covered.
  void finishNet(int net, const std::vector<std::array<int, 3>> &viaLoc) {
    for (const auto &p : viaLoc) {
      int x = p[0], y = p[1], z = p[2];
      if (flag_[idx(z, x, y)] == net) {
        continue;
      }
      flag_[idx(z, x, y)] = net;
      if (z == 0) {
        continue; // layer 0 is not routable; its demand is never scored
      }
      chargeVia(x, y, z);
    }
    for (const auto &p : viaLoc) {
      flag_[idx(p[2], p[0], p[1])] = net;
      flag_[idx(p[2] + 1, p[0], p[1])] = net;
    }
  }

  /** Floods from GCell (x, y, z) over the GCells flagged `net`, each marked `traced`. */
  void flood(const Access &from, int net, int traced) {
    std::vector<std::array<int, 3>> stack;
    auto visit = [&](int x, int y, int z) {
      if (inGrid(x, y, z) && flag_[idx(z, x, y)] == net) {
        flag_[idx(z, x, y)] = traced;
        stack.push_back({x, y, z});
      }
    };
    visit(from.x, from.y, from.z);
    while (!stack.empty()) {
      auto [x, y, z] = stack.back();
      stack.pop_back();
      if (z > 0 && r_.layers[z].dir == 0) {
        visit(x - 1, y, z);
        visit(x + 1, y, z);
      } else if (z > 0) {
        visit(x, y - 1, z);
        visit(x, y + 1, z);
      }
      visit(x, y, z - 1);
      visit(x, y, z + 1);
    }
  }

  // Whether the net is connected: flood fill over this net's covered GCells from pin 0's access points;
  // every other pin must have a reached access point. Marks with net +
  // nNets as the evaluator does, so the next net's flags are unaffected.
  bool connected(const Net &n, int net, int nNets) {
    if (n.pins.empty()) {
      return true;
    }
    int traced = net + nNets;
    for (const Access &a : n.pins[0]) {
      flood(a, net, traced);
    }
    return std::all_of(n.pins.begin() + 1, n.pins.end(), [&](const std::vector<Access> &pin) {
      return std::any_of(pin.begin(), pin.end(), [&](const Access &a) { return inGrid(a.x, a.y, a.z) && flag_[idx(a.z, a.x, a.y)] == traced; });
    });
  }
};

bool writeGrid(const Scorer::Grid &gr, const std::string &path) {
  std::ofstream f(path, std::ios::binary);
  if (!f) {
    return false;
  }
  const char magic[8] = {'G', 'R', 'M', 'A', 'P', '1', 0, 0};
  f.write(magic, 8);
  int32_t dims[2] = {gr.nx, gr.ny};
  f.write(reinterpret_cast<const char *>(dims), sizeof dims);
  f.write(reinterpret_cast<const char *>(gr.ratio.data()), static_cast<std::streamsize>(gr.ratio.size() * sizeof(float)));
  f.write(reinterpret_cast<const char *>(gr.cls.data()), static_cast<std::streamsize>(gr.cls.size()));
  return static_cast<bool>(f);
}

void print(const Report &rep) {
  std::printf("wirelength %lld (cost %.4f)\n", rep.wireLength, rep.wlCost);
  std::printf("vias %lld (cost %.4f)\n", rep.vias, rep.viaCost);
  std::printf("overflow cost %.4f (%lld GCells over capacity, max %.2f tracks)\n", rep.overflowCost,
              rep.overflowedGcells, rep.maxOverflowTracks);
  for (size_t z = 1; z < rep.layers.size(); ++z) {
    const Report::LayerDetail &d = rep.layers[z];
    std::printf("  layer %zu overflow cost %.1f: %lld GCells over (%.1f of it), wire demand alone %.1f, floor %.1f\n",
                z, d.loss, d.over, d.lossOver, d.lossWireOnly, d.floor);
  }
  std::printf("total cost %.4f\n", rep.total);
  std::printf("open nets %lld, missing nets %lld, structural problems %lld\n", rep.opens, rep.missing,
              rep.structural);
  for (const std::string &p : rep.problems) {
    std::printf("  %s\n", p.c_str());
  }
  std::printf("%s\n", rep.legal() ? "LEGAL" : "ILLEGAL");
}

} // namespace g24

// ---------------------------------------------------------------------------
// Self test: a hand-computed fixture, then broken solutions that must each
// be caught.
// ---------------------------------------------------------------------------
namespace selftest {

using g24::Net;
using g24::Report;
using g24::Resources;
using g24::Scorer;
static int failures = 0;
static void check(bool c, const std::string &what) {
  std::cout << (c ? "  ok   " : "  FAIL ") << what << "\n";
  if (!c) {
    ++failures;
  }
}

// The self-test's .cap text (kCap): 3 layers (M1 unroutable, M2 horizontal, M3 vertical), 4 x 3 GCells,
// pitches x 5 6 7, y 8 9; unit length cost 1, via cost 4, overflow costs
// 10 20 30. M2 capacities: row 0 all 1, row 1 all 2, row 2 "0 1 1 1"; M3
// all 1.
const char *kCap = "3 4 3\n1 4 10 20 30\n5 6 7\n8 9\n"
                   "M1 0 0\n0 0 0 0\n0 0 0 0\n0 0 0 0\n"
                   "M2 0 1\n1 1 1 1\n2 2 2 2\n0 1 1 1\n"
                   "M3 1 1\n1 1 1 1\n1 1 1 1\n1 1 1 1\n";
// netA: pins at M1 (0,0) and M1 (3,0) or (3,1). netB: M1 (1,1) and M1 (1,2).
const char *kNet = "netA\n(\n[(0, 0, 0)]\n[(0, 3, 0), (0, 3, 1)]\n)\n"
                   "netB\n(\n[(0, 1, 1)]\n[(0, 1, 2)]\n)\n";
// The self-test's solution text (kSol): netA: up to M2 at (0,0), along row 0 to x 3, down to M1. netB: up to M3
// at (1,1) (two via layers), up column 1 to y 2, down to M1.
const char *kSol = "netA\n(\n0 0 0 0 0 1\n0 0 1 3 0 1\n3 0 0 3 0 1\n)\n"
                   "netB\n(\n1 1 0 1 1 2\n1 1 2 1 2 2\n1 2 0 1 2 2\n)\n";

Report run(const char *cap, const char *net, const std::string &sol) {
  Resources r;
  std::vector<Net> nets;
  std::string err;
  std::istringstream c(cap), n(net), s(sol);
  if (!readResources(c, r, err) || !readNets(n, nets, err)) {
    std::cout << "  fixture parse error: " << err << "\n";
    ++failures;
    return Report{};
  }
  Scorer sc(r);
  return sc.score(nets, s);
}

void testFixtureParses() {
  Resources r;
  std::vector<Net> nets;
  std::string err;
  std::istringstream c(kCap), n(kNet);
  check(readResources(c, r, err) && r.nLayers == 3 && r.xSize == 4 && r.ySize == 3 && r.unitVia == 4 &&
            r.overflowCost[2] == 30 && r.xPitch[2] == 7 && r.yPitch[1] == 9 && r.layers[2].dir == 1 &&
            r.capacity(1, 0, 2) == 0 && r.capacity(1, 3, 1) == 2,
        "resources parse exactly (header, costs, pitches, per-layer capacity rows)");
  check(readNets(n, nets, err) && nets.size() == 2 && nets[0].pins.size() == 2 && nets[0].pins[1].size() == 2 &&
            nets[0].pins[1][1].x == 3 && nets[0].pins[1][1].y == 1 && nets[0].pins[1][1].z == 0,
        "nets parse exactly (z, x, y order; a pin can list several access points)");
}

void testHandComputedFixture() {
  Report rep = run(kCap, kNet, kSol);
  // Hand computation (see ISPD24_FORMAT.md): vias 2 (netA, layer 0) + 2 + 2
  // (netB, layers 0 and 1) = 6, cost 24. Wire: M2 row 0 x 0-2 = 5+6+7 = 18;
  // M3 column 1, y 1 = 9; cost 27. netB's layer-1 vias at (1,1) and (1,2)
  // are not covered by its own M2 wire, so each adds half a track to M2
  // GCells x 0 and x 1 of its row. Layer sums: M2 = 3 + 3e^-.5 + 2e^-.75 +
  // 2e^-1 + e^.75 + e^-.25 = 9.395884766646896 (the e^.75 is GCell (0,2):
  // capacity 0, demand half a track); M3 = 1 + 11e^-.5 = 7.671837256838968.
  // Overflow cost 20 * 9.3958... + 30 * 7.6718... = 418.0728130381069.
  check(rep.vias == 6 && std::fabs(rep.viaCost - 24) < 1e-12, "vias 6, cost 24 (" + std::to_string(rep.viaCost) + ")");
  check(rep.wireLength == 27 && std::fabs(rep.wlCost - 27) < 1e-12,
        "wirelength 27 from the pitches of the GCells crossed (" + std::to_string(rep.wireLength) + ")");
  check(std::fabs(rep.overflowCost - 418.0728130381069) < 1e-9,
        "overflow cost 418.0728130381069, hand computed (got " + std::to_string(rep.overflowCost) + ")");
  check(std::fabs(rep.total - 469.0728130381069) < 1e-9 && rep.legal(), "total 469.0728..., legal");
  check(rep.overflowedGcells == 1 && std::fabs(rep.maxOverflowTracks - 0.5) < 1e-12,
        "one GCell over capacity -- the zero-capacity one -- by half a track");
}

void testDemandRows() {
  // Part 278: the demand rows. M2: netA's wire on x 0-2 of row 0 (x 3 is the run's end, [lo, hi)), netB's
  // uncovered layer-1 vias half a track on x 0 and 1 of rows 1 and 2. M3: netB's wire on column 1, y 1.
  Resources r2;
  std::vector<Net> n2;
  std::string err;
  std::istringstream c2(kCap), nn(kNet), s2(kSol);
  readResources(c2, r2, err);
  readNets(nn, n2, err);
  Scorer sc(r2);
  sc.score(n2, s2);
  check(sc.demandText() == "0 0 0 0\n0 0 0 0\n0 0 0 0\n"
                           "1 1 1 0\n0.5 0.5 0 0\n0.5 0.5 0 0\n"
                           "0 0 0 0\n0 1 0 0\n0 0 0 0\n",
        "demand rows in tracks, laid out as the .cap's capacity rows (got:\n" + sc.demandText() + ")");
}

void testBrokenSolutionsAreCaught() {
  // Missing the via down to netA's second pin: an open.
  Report a = run(kCap, kNet, "netA\n(\n0 0 0 0 0 1\n0 0 1 3 0 1\n)\nnetB\n(\n1 1 0 1 1 2\n1 1 2 1 2 2\n1 2 0 1 2 2\n)\n");
  check(a.opens == 1 && !a.legal(), "a net missing its last via is open");
  // The second pin's other access point, (3,1), reached instead: legal.
  Report b = run(kCap, kNet,
                 "netA\n(\n0 0 0 0 0 1\n0 0 1 3 0 1\n3 0 1 3 0 2\n3 0 2 3 1 2\n3 1 0 3 1 2\n)\nnetB\n(\n1 1 0 1 1 "
                 "2\n1 1 2 1 2 2\n1 2 0 1 2 2\n)\n");
  check(b.opens == 0 && b.legal(), "reaching any one access point of a pin connects it");
  Report c = run(kCap, kNet, "netA\n(\n0 0 0 0 0 1\n0 0 1 3 0 1\n3 0 0 3 0 1\n)\n");
  check(c.missing == 1 && !c.legal(), "a net left out of the solution is reported missing");
  Report d = run(kCap, kNet, std::string(kSol) + "netA\n(\n0 0 0 0 0 1\n)\n");
  check(d.structural >= 1 && !d.legal(), "a net routed twice is a structural problem");
  Report e = run(kCap, kNet, "netA\n(\n0 0 0 0 0 1\n0 0 1 3 1 1\n3 0 0 3 0 1\n)\nnetB\n(\n1 1 0 1 1 2\n1 1 2 1 2 "
                             "2\n1 2 0 1 2 2\n)\n");
  check(e.structural == 1 && e.opens == 1, "a diagonal wire is caught and its net counted open");
  Report f = run(kCap, kNet, "netA\n(\n0 0 0 0 0 1\n0 0 1 3 0 1\n3 0 0 3 0 1\n)\nnetB\n(\n1 1 0 1 1 1\n1 1 1 1 2 "
                             "1\n1 2 0 1 2 1\n)\n");
  check(f.structural == 1 && !f.legal(), "a vertical wire on the horizontal layer M2 is caught");
  Report g = run(kCap, kNet, "netA\n(\n0 0 0 3 0 0\n)\nnetB\n(\n1 1 0 1 1 2\n1 1 2 1 2 2\n1 2 0 1 2 2\n)\n");
  check(g.structural == 1 && !g.legal(), "a wire on layer 0 is caught");
  Report h = run(kCap, kNet, "netA\n(\n0 0 1 3 0 1\n9 0 0 9 0 1\n)\nnetB\n(\n1 1 0 1 1 2\n1 1 2 1 2 2\n1 2 0 1 2 "
                             "2\n)\n");
  check(h.structural >= 1 && !h.legal(), "a segment outside the grid is caught");
  Report i = run(kCap, kNet, "ghost\n(\n0 0 1 3 0 1\n)\n" + std::string(kSol));
  check(i.structural == 1 && i.missing == 0 && i.opens == 0, "an unknown net is reported and skipped");
  Report j = run(kCap, kNet, "netA\n(\n3 0 1 0 0 1\n)\nnetB\n(\n)\n");
  check(j.structural >= 1 && !j.legal(), "a right-to-left wire is caught (the format requires xl < xh)");
}

void testZeroCapacityAndViaEdgeRules() {
  // One net, a via 1 -> 2 at x = 0 (the grid edge) on horizontal M2 with no
  // M2 wire there: the evaluator puts a full track on GCell (0, y) of M2.
  const char *cap = "3 3 1\n1 1 1 1 1\n10 10\n\nM1 0 0\n0 0 0\nM2 0 1\n1 1 1\nM3 1 1\n0 0 0\n";
  const char *net = "nv\n(\n[(0, 0, 0)]\n[(0, 0, 0)]\n)\n";
  Resources r;
  std::vector<Net> nets;
  std::string err;
  std::istringstream c(cap), n(net);
  bool ok = readResources(c, r, err) && readNets(n, nets, err);
  check(ok && r.ySize == 1 && r.yPitch.empty(), "a one-row grid has no vertical pitches");
  Scorer s(r);
  std::istringstream sol("nv\n(\n0 0 0 0 0 2\n)\n");
  Report rep = s.score(nets, sol);
  // M2: GCell 0 demand 2 half-tracks = 1 track = capacity -> e^0; GCells 1, 2
  // e^-.5. M3: capacity 0 everywhere, demand 0 -> contributes nothing. Vias:
  // 2 layers crossed -> cost 2.
  double want = 1 * (1 + 2 * std::exp(-0.5));
  check(std::fabs(rep.overflowCost - want) < 1e-12 && rep.vias == 2 && rep.legal(),
        "via at the grid edge: a full track on the one GCell inside; zero-capacity idle GCells cost nothing");
  // A wire through zero capacity: M3 has capacity 0, a vertical wire is not
  // possible on a 1-row grid, so use M2 with capacity 0 instead.
  const char *cap0 = "2 3 1\n1 1 1 1\n10 10\n\nM1 0 0\n0 0 0\nM2 0 1\n0 0 0\n";
  const char *net0 = "nw\n(\n[(0, 0, 0)]\n[(0, 2, 0)]\n)\n";
  Resources r0;
  std::vector<Net> n0;
  std::istringstream c0(cap0), nn0(net0);
  ok = readResources(c0, r0, err) && readNets(nn0, n0, err);
  Scorer s0(r0);
  std::istringstream sol0("nw\n(\n0 0 0 0 0 1\n0 0 1 2 0 1\n2 0 0 2 0 1\n)\n");
  Report rep0 = s0.score(n0, sol0);
  // Wire on GCells 0, 1: demand 2 half-tracks each, capacity 0 -> e^(0.75*2)
  // each. GCell 2: vias at x = 0 and x = 2 are covered by the wire (flags at
  // 0..2), so no via demand; demand 0, capacity 0 -> nothing.
  check(ok && std::fabs(rep0.overflowCost - 2 * std::exp(1.5)) < 1e-9 && rep0.legal(),
        "wire through zero capacity: e^(0.75 * demand) per GCell; vias from layer 0 add no scored demand");
  check(rep0.wireLength == 20, "wirelength 10 + 10");
}

void testParserRejectsBadInput() {
  Resources r;
  std::vector<Net> nets;
  std::string err;
  std::istringstream a("1 4 3\n1 1 1\n");
  check(!readResources(a, r, err), "a one-layer .cap (no routing layer) is rejected");
  std::istringstream b("2 2 2\n1 1 1 1\n5\n5\nM1 0 0\n0 0\n0 0\nM2 2 1\n1 1\n1 1\n");
  check(!readResources(b, r, err), "a routing layer with direction 2 is rejected");
  std::istringstream c("2 2 2\n1 1 1 1\n5\n5\nM1 0 0\n0 0\n0 0\nM2 0 1\n1 1\n");
  check(!readResources(c, r, err), "a short capacity table is rejected");
  std::istringstream d("[(0, 1, 1)]\n");
  check(!readNets(d, nets, err), "a pin before any net name is rejected");
  std::istringstream e("n\n(\n[(0, 1, 1)]\n)\n");
  check(!readNets(e, nets, err), "a one-character name line is not a net (the evaluator's length > 1 rule)");
}

// The congestion grid on the hand fixture. M2 (horizontal): netA's wire
// fills row 0 x 0-2 exactly (demand 1, capacity 1); netB's M2 via at (1, 2)
// puts half a track on (0, 2), whose M2 capacity is 0, and on (1, 2)
// (capacity 1: 50%). M3 (vertical): netB's wire fills (1, 1) exactly.
void testCongestionGrid() {
  Resources r;
  std::vector<Net> nets;
  std::string err;
  std::istringstream c(kCap), n(kNet), s(kSol);
  readResources(c, r, err);
  readNets(n, nets, err);
  Scorer sc(r);
  sc.score(nets, s);
  Scorer::Grid gr = sc.congestionGrid(0);
  auto at = [&](int x, int y) { return static_cast<size_t>(y) * gr.nx + x; };
  check(gr.nx == 4 && gr.ny == 3, "grid: one tile per GCell");
  check(gr.cls[at(0, 0)] == 4 && gr.cls[at(2, 0)] == 4 && std::fabs(gr.ratio[at(0, 0)] - 1.0f) < 1e-6f,
        "grid: a GCell at exactly its capacity is full (orange)");
  check(gr.cls[at(0, 2)] == 5, "grid: demand on a zero-capacity layer is red");
  check(gr.cls[at(1, 2)] == 0 && std::fabs(gr.ratio[at(1, 2)] - 0.5f) < 1e-6f,
        "grid: half a via track on capacity 1 is 50% (violet)");
  check(gr.cls[at(1, 1)] == 4, "grid: the worst layer wins (M2 25%, M3 full)");
  check(gr.cls[at(3, 0)] == 0 && gr.ratio[at(3, 0)] == 0.0f, "grid: an unused GCell is 0%");
  Scorer::Grid p = sc.congestionGrid(2);
  check(p.nx == 2 && p.ny == 2 && p.cls[1 * 2 + 0] == 5 && p.cls[0 * 2 + 1] == 4,
        "grid, pooled 2x2: the worst GCell of each block survives");
  // mean: block (0, 0) = GCells (0..1, 0..1): (0, 0) and (1, 0) full (1.0),
  // (1, 1) M3 full (1.0), (0, 1) netB's M2 via -- half a track on capacity
  // 2 (0.25): (1 + 1 + 0.25 + 1) / 4 = 0.8125, green.
  Scorer::Grid m = sc.congestionGrid(2, true);
  check(m.nx == 2 && m.ny == 2 && std::fabs(m.ratio[0] - 0.8125f) < 1e-6f && m.cls[0] == 2,
        "grid, mean-pooled 2x2: a block's average ratio and its class (0.8125, green)");
}

int run() {
  std::cout << "g24_verify self test\n";
  testCongestionGrid();
  testFixtureParses();
  testHandComputedFixture();
  testDemandRows();
  testBrokenSolutionsAreCaught();
  testZeroCapacityAndViaEdgeRules();
  testParserRejectsBadInput();
  std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
  return failures == 0 ? 0 : 1;
}

} // namespace selftest

/// What the command line asks for.
struct Options {
  std::string gridPath;   ///< the congestion grid's file, or ""
  int maxSide = 0;        ///< the grid's most blocks a side (max side)
  bool meanPool = false;  ///< whether the grid is pooled by the mean
  std::string demandPath; ///< the demand rows' file, or "" (Part 278)
};

/// Reads the options after the three files; an exit status, or 0 to go on.
int parseOptions(int argc, char **argv, Options &o) {
  const std::string what = argc >= 6 ? argv[4] : "";
  if (what == "--demand" && argc == 6) {
    o.demandPath = argv[5];
    return 0;
  }
  if (what == "--grid" && argc <= 8) {
    o.gridPath = argv[5];
    o.maxSide = argc >= 7 ? std::atoi(argv[6]) : 0;
    const std::string pool = argc == 8 ? argv[7] : "max";
    if (pool != "max" && pool != "mean") {
      std::cerr << "pooling must be max or mean (got '" << pool << "')\n";
      return 2;
    }
    o.meanPool = pool == "mean";
    return 0;
  }
  if (argc != 4) {
    std::cerr << "usage: " << argv[0] << " <design.cap> <design.net> <solution> [--grid out.grid [max_side [max|mean]] | "
                 "--demand out.txt]\n       " << argv[0] << " --selftest\n";
    return 2;
  }
  return 0;
}

/// Writes the demand rows to a file; false when it cannot.
bool writeDemand(const g24::Scorer &sc, const std::string &path) {
  std::ofstream o(path);
  o << sc.demandText();
  if (!o) {
    std::cerr << "cannot write " << path << "\n";
    return false;
  }
  std::printf("demand rows written to %s\n", path.c_str());
  return true;
}

/// Writes the congestion grid to a file and prints its blocks per class; false when it cannot.
bool writeCongestion(const g24::Scorer &sc, const Options &o) {
  g24::Scorer::Grid gr = sc.congestionGrid(o.maxSide, o.meanPool);
  if (!g24::writeGrid(gr, o.gridPath)) {
    std::cerr << "cannot write " << o.gridPath << "\n";
    return false;
  }
  std::array<long long, 7> k{};
  for (uint8_t c : gr.cls) {
    ++k[c];
  }
  std::printf("grid %d x %d written to %s: violet %lld, blue %lld, green %lld, yellow %lld, full %lld, over %lld, "
              "blocked %lld\n", gr.nx, gr.ny, o.gridPath.c_str(), k[0], k[1], k[2], k[3], k[4], k[5], k[6]);
  return true;
}

/// The main program: verifies one solution, or runs the self-test.
int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    return selftest::run();
  }
  Options o;
  if (const int status = parseOptions(argc, argv, o); status != 0) {
    return status;
  }
  g24::Resources r;
  std::vector<g24::Net> nets;
  std::string err;
  std::ifstream cf(argv[1]), nf(argv[2]), sf(argv[3]);
  if (!cf || !nf || !sf) {
    std::cerr << "cannot open an input file\n";
    return 2;
  }
  if (!g24::readResources(cf, r, err) || !g24::readNets(nf, nets, err)) {
    std::cerr << "input error: " << err << "\n";
    return 2;
  }
  std::printf("%zu nets, grid %d x %d x %d\n", nets.size(), r.xSize, r.ySize, r.nLayers);
  g24::Scorer sc(r);
  g24::Report rep = sc.score(nets, sf);
  g24::print(rep);
  if ((!o.demandPath.empty() && !writeDemand(sc, o.demandPath)) || (!o.gridPath.empty() && !writeCongestion(sc, o))) {
    return 2;
  }
  return rep.legal() ? 0 : 1;
}
