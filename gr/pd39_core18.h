// pd39_core18.h -- part 18 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 15953-16779 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// The bend cost's count of a piece: tiles strictly inside it where a horizontal and a vertical edge meet.
inline int pieceCorners(const std::vector<UnitEdge> &ue, const Piece &piece) {
  std::map<long long, int> orient; // tile -> bit 1 = has H piece edge, bit 2 = has V
  for (int e : piece.edges) {
    const auto [a, b] = endKeys(ue[e]);
    orient[a] |= ue[e].h ? 1 : 2;
    orient[b] |= ue[e].h ? 1 : 2;
  }
  int corners = 0;
  for (const auto &[t, o] : orient) {
    corners += o == 3 && t != piece.endA && t != piece.endB;
  }
  return corners;
}

/// The unit edges of a path of neighbouring tiles.
inline std::vector<UnitEdge> pathEdges(const std::vector<Point> &p) {
  std::vector<UnitEdge> out;
  for (size_t k = 1; k < p.size(); ++k) {
    out.push_back(p[k].y == p[k - 1].y ? UnitEdge{true, std::min(p[k].x, p[k - 1].x), p[k].y}
                                       : UnitEdge{false, p[k].x, std::min(p[k].y, p[k - 1].y)});
  }
  return out;
}

/// The cheapest reconnection of the two parts a piece's removal leaves, over edges that `amount` more still fits on.
inline std::vector<Point> reconnectPiece(const RoutingGrid &g, const Usage &usage, const WlSettings &ws, int amount,
                                  PieceCut &cut, double &cost) {
  std::vector<Point> src, snk;
  int bx0 = g.nx, by0 = g.ny, bx1 = -1, by1 = -1;
  cut.eachTile([&](const Point &t, bool inA) {
    (inA ? src : snk).push_back(t);
    bx0 = std::min(bx0, t.x);
    bx1 = std::max(bx1, t.x);
    by0 = std::min(by0, t.y);
    by1 = std::max(by1, t.y);
  });
  auto usable = [&](bool hz, int x, int y) {
    size_t i = hz ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
    return hz ? usage.h[i] + amount <= usage.capH[i] : usage.v[i] + amount <= usage.capV[i];
  };
  return bendAwareSearch({std::max(0, bx0 - ws.margin), std::max(0, by0 - ws.margin), std::min(g.nx - 1, bx1 + ws.margin),
                         std::min(g.ny - 1, by1 + ws.margin)}, src, snk, ws.bend, usable, cost);
}

/// The wirelength recovery (Wl) of one net: every piece once, in the net's current state.
struct WlNetRecovery {
  const RoutingGrid &g;          ///< the grid
  Usage &usage;                  ///< the usage
  const WlSettings &ws;          ///< the recovery's settings (ws)
  const int amount;              ///< the net's amount of usage per edge
  std::vector<UnitEdge> ue = {}; ///< the net's unit edges (ue)
  std::set<long long> pins = {}; ///< the tiles of the net's pins
  std::set<std::pair<long long, long long>> tried = {}; ///< the pairs of ends tried
  int improved = 0;              ///< the pieces improved

  /// Adds edge u's usage, `sign` times.
  void add(const UnitEdge &u, int sign) {
    (u.h ? usage.h[g.hIndex(u.x, u.y, 0)] : usage.v[g.vIndex(u.x, u.y, 0)]) += sign * amount;
  }

  /// Runs the recovery on net rn.
  void run(RoutedNet &rn) {
    if (!netUnitEdges(rn, ue, pins)) {
      return;
    }
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(g, usage, c);
    }
    for (const UnitEdge &u : ue) {
      add(u, +1);
    }
    for (int guard = 0; guard < 100000 && !next(); ++guard) {
    }
    storeUnitEdges(rn, ue, amount);
  }

  /// Replaces the next untried piece if a cheaper one fits. True when no piece is left.
  bool next() {
    const Piece piece = PieceFinder(ue, pins).next(tried, [](const std::vector<int> &) { return true; });
    if (piece.edges.empty()) {
      return true;
    }
    tried.insert(std::minmax(piece.endA, piece.endB));
    const double oldCost = static_cast<double>(piece.edges.size()) + ws.bend * pieceCorners(ue, piece);
    PieceCut cut(ue, piece);
    if (cut.rootA == cut.rootB) {
      return false;
    }
    for (int e : piece.edges) {
      add(ue[e], -1);
    }
    double newCost = 0;
    const std::vector<Point> p = reconnectPiece(g, usage, ws, amount, cut, newCost);
    if (p.empty() || newCost >= oldCost - 1e-9) {
      for (int e : piece.edges) {
        add(ue[e], +1);
      }
      return false;
    }
    const std::vector<UnitEdge> fresh = pathEdges(p);
    for (const UnitEdge &u : fresh) {
      add(u, +1);
    }
    ue = cut.joined(ue, fresh);
    ++improved;
    return false;
  }
};

/// One net's recovery; returns how many pieces were replaced.
inline int wlRecoverNet(const RoutingGrid &g, Usage &usage, RoutedNet &rn, const WlSettings &ws) {
  WlNetRecovery r{g, usage, ws, rn.net->minWidth + g.minSpacing[0]};
  r.run(rn);
  return r.improved;
}

inline WlReport wlRecover2D(const Design &d, std::vector<RoutedNet> &nets, const WlSettings &ws, bool trace) {
  const RoutingGrid &g = d.grid;
  WlReport rep;
  Usage usage = usageFromCharges(g, nets);
  rep.wireBefore = total2DWire(nets);
  long long overflowBefore = totalOverflow(g, usage);
  for (int pass = 0; pass < ws.passes; ++pass) {
    int improved = 0;
    for (RoutedNet &rn : nets) {
      if (!rn.giant && rn.net->pins.size() >= 2) {
        improved += wlRecoverNet(g, usage, rn, ws);
      }
    }
    rep.piecesImproved += improved;
    if (trace) {
      std::cerr << "wl recovery pass " << pass << ": " << improved << " pieces improved, 2D wire "
                << total2DWire(nets) << ", 2D overflow " << totalOverflow(g, usage) << "\n";
    }
    if (improved == 0) {
      break;
    }
  }
  rep.wireAfter = total2DWire(nets);
  if (totalOverflow(g, usage) > overflowBefore) {
    fail("pd7route: wirelength recovery raised 2D overflow -- the capacity guard is broken");
  }
  return rep;
}

// ---------------------------------------------------------------------------
// pd8route's own mechanism: overflow-safe whole-net tree rebuild.
//
// Piece recovery (pd7route) improves each piece but never changes a net's
// topology; on adaptec1 the negotiated trees still carry 63% more 2D
// corners and 13% more wire than NTHU-Route's (Part 69). Here each net is
// taken out and regrown from its pin tiles alone, Prim-style: starting at
// one pin, the bend-aware search repeatedly connects the cheapest remaining
// pin to anywhere on the tree built so far, over only tile edges with room
// for this net. The new tree replaces the old one only if its shape cost --
// tile edges + bend * corner tiles (tiles where the net has both a
// horizontal and a vertical edge) -- is strictly lower; otherwise the old
// tree is restored exactly. Every tile edge the new tree uses has room, so
// overflow cannot rise.
// ---------------------------------------------------------------------------

/// The tree rebuild's settings.
struct RebuildSettings {
  bool enabled = true; ///< enabled by PD8ROUTE_REBUILD
  int margin = 16;     ///< PD8ROUTE_REBUILD_MARGIN: tiles around the pins' bbox (adaptec1: 8 -> 5991122, 16 -> 5958029)
  int maxPins = 32;    ///< PD8ROUTE_REBUILD_MAX_PINS: larger nets are left alone (cost)
};

inline std::set<UnitEdge> unitEdgesOf(const std::vector<Seg> &segs) {
  std::set<UnitEdge> out;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      continue;
    }
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        out.insert({true, x, s.y1});
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        out.insert({false, s.x1, y});
      }
    }
  }
  return out;
}

inline double shapeCost(const std::set<UnitEdge> &ue, double bend) {
  std::map<std::pair<int, int>, int> o;
  for (const UnitEdge &u : ue) {
    int b = u.h ? 1 : 2;
    o[{u.x, u.y}] |= b;
    o[u.h ? std::make_pair(u.x + 1, u.y) : std::make_pair(u.x, u.y + 1)] |= b;
  }
  int corners = 0;
  for (auto &[t, b] : o) {
    corners += b == 3;
  }
  return static_cast<double>(ue.size()) + bend * corners;
}

/// The rebuild of one net's tree from its pins, over edges with room only.
struct NetRebuild {
  const RoutingGrid &g;                    ///< the grid
  Usage &usage;                            ///< the usage
  RoutedNet &rn;                           ///< the net (rn)
  const double bend;                       ///< the cost of a corner (bend)
  const std::vector<Point> &pins;          ///< the net's pin tiles, each once
  const int amount = rn.net->minWidth + g.minSpacing[0]; ///< the net's amount of usage per edge
  std::set<UnitEdge> fresh = {};           ///< the new (fresh) tree's edges

  /// Adds edge u's usage, `sign` times.
  void add(const UnitEdge &u, int sign) {
    (u.h ? usage.h[g.hIndex(u.x, u.y, 0)] : usage.v[g.vIndex(u.x, u.y, 0)]) += sign * amount;
  }

  /// The box the searches may use: the pins' box and `margin` tiles around it.
  NetBox searchBox(int margin) const {
    NetBox b{pins[0].x, pins[0].y, pins[0].x, pins[0].y};
    for (const Point &p : pins) {
      b = {std::min(b.x0, p.x), std::min(b.y0, p.y), std::max(b.x1, p.x), std::max(b.y1, p.y)};
    }
    return {std::max(0, b.x0 - margin), std::max(0, b.y0 - margin), std::min(g.nx - 1, b.x1 + margin),
            std::min(g.ny - 1, b.y1 + margin)};
  }

  /// Grows the tree from the first pin, the cheapest remaining pin at a time; false when one cannot be reached.
  bool grow(const NetBox &box) {
    auto usable = [&](bool hz, int x, int y) {
      const size_t i = hz ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
      return hz ? usage.h[i] + amount <= usage.capH[i] : usage.v[i] + amount <= usage.capV[i];
    };
    std::set<std::pair<int, int>> treeTiles = {{pins[0].x, pins[0].y}};
    std::vector<Point> remaining(pins.begin() + 1, pins.end());
    while (!remaining.empty()) {
      std::vector<Point> src;
      for (const auto &[x, y] : treeTiles) {
        src.push_back({x, y});
      }
      double c = 0;
      const std::vector<Point> p = bendAwareSearch(box, src, remaining, bend, usable, c);
      if (p.empty()) {
        return false;
      }
      for (const UnitEdge &u : pathEdges(p)) {
        if (fresh.insert(u).second) {
          add(u, +1);
        }
      }
      for (const Point &q : p) {
        treeTiles.insert({q.x, q.y});
      }
      remaining.erase(std::remove_if(remaining.begin(), remaining.end(),
                                     [&](const Point &r) { return treeTiles.count({r.x, r.y}) > 0; }),
                      remaining.end());
    }
    return true;
  }

  /// Runs the rebuild; true if the net was replaced by a cheaper tree than `old`.
  bool run(const std::set<UnitEdge> &old, int margin) {
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(g, usage, c);
    }
    if (grow(searchBox(margin)) && shapeCost(fresh, bend) < shapeCost(old, bend) - 1e-9) {
      storeUnitEdges(rn, {fresh.begin(), fresh.end()}, amount);
      return true;
    }
    for (const UnitEdge &u : fresh) {
      add(u, -1);
    }
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, usage, c);
    }
    return false;
  }
};

/// Rebuilds one net; returns true if the net was replaced by a cheaper tree.
inline bool rebuildNet(const RoutingGrid &g, Usage &usage, RoutedNet &rn, double bend, const RebuildSettings &rs) {
  std::vector<Point> pins;
  std::set<std::pair<int, int>> seenPin;
  for (const Pin &p : rn.net->pins) {
    if (seenPin.insert({p.x, p.y}).second) {
      pins.push_back({p.x, p.y});
    }
  }
  if (pins.size() < 2 || static_cast<int>(pins.size()) > rs.maxPins) {
    return false;
  }
  const std::set<UnitEdge> old = unitEdgesOf(rn.segs);
  return !old.empty() && NetRebuild{g, usage, rn, bend, pins}.run(old, rs.margin);
}

/// What the tree rebuild did (its report).
struct RebuildReport {
  long long wireBefore = 0, wireAfter = 0; ///< wire before and after
  int rebuilt = 0; ///< nets rebuilt
};

inline RebuildReport rebuild2D(const Design &d, std::vector<RoutedNet> &nets, double bend, const RebuildSettings &rs,
                        bool trace) {
  const RoutingGrid &g = d.grid;
  RebuildReport rep;
  Usage usage = usageFromCharges(g, nets);
  long long overflowBefore = totalOverflow(g, usage);
  rep.wireBefore = total2DWire(nets);
  for (RoutedNet &rn : nets) {
    if (!rn.giant && rebuildNet(g, usage, rn, bend, rs)) {
      ++rep.rebuilt;
    }
  }
  rep.wireAfter = total2DWire(nets);
  if (trace) {
    std::cerr << "tree rebuild: " << rep.rebuilt << " nets rebuilt, 2D wire " << rep.wireBefore << " -> "
              << rep.wireAfter << ", 2D overflow " << totalOverflow(g, usage) << "\n";
  }
  if (totalOverflow(g, usage) > overflowBefore) {
    fail("pd8route: tree rebuild raised 2D overflow -- the capacity guard is broken");
  }
  return rep;
}

// NTHU's layer-assignment net order (Layerassignment.cpp, find_group /
// comp_temp_net_order): nets with the most pins per 2D tile edge used go
// first; ties go to the net with fewer pins. `tileEdges[i]` is net i's 2D
// wirelength in tile edges; a net with none is placed first (nothing to
// assign, no contention). Stable, so equal keys keep input order.
inline std::vector<size_t> laNetOrder(const std::vector<size_t> &pins, const std::vector<long long> &tileEdges) {
  std::vector<size_t> order(pins.size());
  for (size_t i = 0; i < order.size(); ++i) {
    order[i] = i;
  }
  auto avg = [&](size_t i) {
    return tileEdges[i] <= 0 ? std::numeric_limits<double>::infinity()
                             : static_cast<double>(pins[i]) / static_cast<double>(tileEdges[i]);
  };
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    double fa = avg(a), fb = avg(b);
    if (fa != fb) {
      return fa > fb;
    }
    return pins[a] < pins[b];
  });
  return order;
}

// pd39route (Part 279): PD39ROUTE_LA_FIRST=<file> -- the nets listed go first in layer assignment's order (round 0
// and the 3D passes share it), in the file's own order; every other net follows in NTHU's order. One net index (the
// .net's order) per line; '#' lines are comments. Empty: off, byte-identical.
std::vector<int32_t> gLaFirstRank; // per net id: its line's rank, or -1; empty: off
inline bool loadLaFirst(const std::string &path, size_t nNets, std::vector<int32_t> &rank, size_t &listed, std::string &err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  rank.assign(nNets, -1);
  listed = 0;
  std::string line;
  size_t lineNo = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    long long idx = -1;
    std::string rest;
    if (!(ls >> idx) || (ls >> rest) || idx < 0 || static_cast<size_t>(idx) >= nNets ||
        rank[static_cast<size_t>(idx)] >= 0) {
      err = path + ":" + std::to_string(lineNo) + ": expected one net index 0.." +
            std::to_string(static_cast<long long>(nNets) - 1) + ", each net once, got '" + line + "'";
      return false;
    }
    rank[static_cast<size_t>(idx)] = static_cast<int32_t>(listed++);
  }
  return true;
}
// Applies the first-nets list to layer assignment (LA). `order` holds positions, ids[position] the net's id. Listed nets move to the front by rank, the rest keep their
// order. Returns how many moved to the front.
inline size_t laApplyFirst(std::vector<size_t> &order, const std::vector<long long> &ids, const std::vector<int32_t> &rank) {
  auto rankOf = [&](size_t i) {
    const long long id = ids[i];
    const int32_t r = id >= 0 && static_cast<size_t>(id) < rank.size() ? rank[static_cast<size_t>(id)] : -1;
    return r < 0 ? std::numeric_limits<int32_t>::max() : r;
  };
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return rankOf(a) < rankOf(b); });
  size_t n = 0;
  while (n < order.size() && rankOf(order[n]) != std::numeric_limits<int32_t>::max()) {
    ++n;
  }
  return n;
}

/// pd35route: the joint 3D pattern reroute (PD35ROUTE_PATTERN3D=k passes;
/// ISPD 2024 score path only; see the file header). Per net: the route's
/// 2D wires form a tree (cycle edges dropped, non-pin leaves pruned); its
/// key nodes are pin GCells and branch/leaf GCells; a piece is the chain
/// between two key nodes. Each piece may keep its shape or take either L
/// (one straight run if its ends are aligned); its runs and every node's
/// via stack choose layers in one tree DP, everything priced at the exact
/// marginal score with the net ripped up: unitLength x pitch + w (loss(d+a)
/// - loss(d)) per wire GCell, unitVia per via, and the via-demand marginal
/// of every stack layer no wire at that GCell covers. The new route is kept
/// only if score (over every GCell either version touches) + wirelength +
/// vias is lower -- the exact change in the total.
struct Pattern3DSettings {
  int passes = 0; ///< passes, PD35ROUTE_PATTERN3D
  bool trace = false; ///< whether each pass prints a trace
  /// The mode for the ISPD 2008 cost (set on the .gr path): a wire GCell costs 1, plus
  /// kLaOverflowPenalty per unit it pushes over capacity; a via 1 per layer
  /// crossed; no via demand. A reroute is kept only if kLaOverflowPenalty x
  /// (overflow over the touched edges) + tiles + vias falls -- overflow
  /// first, then the scored wirelength, as the 2008 ranking orders them.
  bool mode2008 = false;
};
Pattern3DSettings gPattern3D;

/// One pass of the 3D pattern reroute (its stats).
struct Pattern3DStats {
  long long nets = 0, accepted = 0; ///< nets examined, and reroutes accepted
  double gain = 0; ///< what they gained, in score
  long long skipped = 0; ///< pd38route: PD38ROUTE_P3D_SKIP (counted in nets too)
};

/// pd38route: PD38ROUTE_P3D_SKIP=1. A net is reexamined only if something in
/// its box changed since it was last examined. Its choice depends only on
/// the usage inside its box (plus one GCell, already in netBoxOf) and on its
/// own route, so with neither changed it would keep its route again. Each
/// coarse cell holds the stamp of the last net accepted with that cell in its
/// box (2 * sequence + 1; an examination is 2 * sequence), so a net is
/// reexamined when one of its cells carries a stamp above its last
/// examination, its own acceptance included. Nets sharing a cell are ordered
/// by the dependency graph, so the stamps a net reads do not depend on the
/// thread count.
struct Pattern3DMemo {
  int pass = 0; ///< the pass, from 0
  std::vector<int64_t> cellStamp, lastExam; ///< the stamp per coarse cell, and each net's last examination (exam)
  CommutingDagPlan plan; ///< the plan kept by PD38ROUTE_P3D_REUSE: the first pass's graph
};
bool gP3dSkip = false;
bool gP3dReuse = false; // PD38ROUTE_P3D_REUSE
long long gP3dSkippedTotal = 0; ///< nets skipped in total, for the self-test
bool gP3dSkipTestAll = false;    // self-test control: skip every net after the first pass (wrong on purpose)

namespace p3d {

/// One alternative (alt) shape of a piece.
struct Alt {
  std::vector<Point> corners; ///< corners: u, bends..., v
};

inline long long key2(int x, int y) { return (static_cast<long long>(y) << 32) | static_cast<unsigned>(x); }

inline bool mode2008() { return gPattern3D.mode2008; }
inline double viaUnit() { return mode2008() ? 1.0 : gScore.unitVia; }

double wlEdge(bool h, int x, int y) {
  if (mode2008()) {
    return 1.0;
  }
  return gScore.unitLength * static_cast<double>(h ? gScore.xPitch[x] : gScore.yPitch[y]);
}

// The 2008 marginal: kLaOverflowPenalty per unit newly over capacity.
inline double overflowMarginal(long long cur, int amount, long long cap) {
  return kLaOverflowPenalty * static_cast<double>(std::max(0LL, cur + amount - cap) - std::max(0LL, cur - cap));
}

// Wire cost of a straight run a->b on layer l (one more net, of `width`,
// on each GCell).
double runCost(const RoutingGrid &g, const RealUsage &ru, Point a, Point b, int l, int width) {
  const int amount = width + g.minSpacing[l];
  double c = 0;
  if (a.y == b.y) {
    for (int x = std::min(a.x, b.x); x < std::max(a.x, b.x); ++x) {
      size_t idx = g.hIndex(x, a.y, l);
      c += wlEdge(true, x, a.y) + (mode2008() ? overflowMarginal(ru.h[idx], amount, g.hcap[idx])
                                              : scoreMarginal(g, true, idx, ru.h[idx], amount));
      if (tLayerBias && !mode2008()) { // Part 133
        c += layerBiasAt(l, ru.h[idx] + amount, gScore.capOf(true, idx)) * wlEdge(true, x, a.y);
      }
    }
  } else {
    for (int y = std::min(a.y, b.y); y < std::max(a.y, b.y); ++y) {
      size_t idx = g.vIndex(a.x, y, l);
      c += wlEdge(false, a.x, y) + (mode2008() ? overflowMarginal(ru.v[idx], amount, g.vcap[idx])
                                               : scoreMarginal(g, false, idx, ru.v[idx], amount));
      if (tLayerBias && !mode2008()) { // Part 133
        c += layerBiasAt(l, ru.v[idx] + amount, gScore.capOf(false, idx)) * wlEdge(false, a.x, y);
      }
    }
  }
  return c;
}

// The 2008 comparison term: kLaOverflowPenalty x overflow over every edge
// either charge touches, at the current usage.
double localOverflow2008(const RoutingGrid &g, const RealUsage &ru, const NetCharge &a, const NetCharge &b) {
  std::unordered_set<size_t> hs, vs;
  for (const NetCharge *c : {&a, &b}) {
    for (const ChargeEntry &e : c->ruH) {
      hs.insert(e.idx);
    }
    for (const ChargeEntry &e : c->ruV) {
      vs.insert(e.idx);
    }
  }
  long long over = 0;
  for (size_t idx : hs) {
    over += std::max(0LL, static_cast<long long>(ru.h[idx]) - g.hcap[idx]);
  }
  for (size_t idx : vs) {
    over += std::max(0LL, static_cast<long long>(ru.v[idx]) - g.vcap[idx]);
  }
  return kLaOverflowPenalty * static_cast<double>(over);
}

// Via-demand marginal of a via through layer z at (x, y).
double viaDemandCost(const RoutingGrid &g, const RealUsage &ru, int x, int y, int z) {
  if (mode2008()) {
    return 0.0;
  }
  double c = 0;
  forViaDemandEdges(g, x, y, z, [&](bool h, size_t idx, int amount) {
    c += scoreMarginal(g, h, idx, h ? ru.h[idx] : ru.v[idx], amount);
  });
  return c;
}

} // namespace p3d
using p3d::key2;
using p3d::localOverflow2008;
using p3d::mode2008;
using p3d::runCost;
using p3d::viaDemandCost;
using p3d::viaUnit;
using p3d::wlEdge;

/// Part 264 (trace only): PD39ROUTE_P3D_DUMP=prefix,every writes every `every`-th pattern3DNet call that reaches its
/// dynamic program as a binary instance (prefix.<n>.bin): the key nodes, pieces and alternative shapes, every run's
/// wire cost per layer and every corner's and key node's via-demand costs as this call priced them, the program's
/// result (the root's cost, each piece's best cost per first layer and the choice behind it), and the call's time in
/// three parts (tree build, dynamic program with its pricing, the rest) -- so a GPU version can be timed offline on
/// real problems (gr/gpu/p3d_metal_bench.mm). Never read by routing.
struct P3dDump {
  std::string prefix; ///< the prefix of the files written
  long long every = 0; ///< write every so many calls (0: none)
  std::atomic<long long> seen{0}, written{0}; ///< calls seen, and written
};
P3dDump gP3dDump;

// Reroutes one net; returns true (and the new charge) if the score fell.
using DumpClock = std::chrono::steady_clock; // Part 264 (trace only)

/// Working storage of the 3D pattern reroute of one net, kept between calls (scratch).
struct Pattern3DNetScratch {
  std::vector<std::tuple<int, int, int>> unit; ///< the route's unit edges
  std::vector<long long> nodeKey; ///< the tile key of each node
  std::vector<int> la, lb;                 ///< la and lb, the two ends of the links, in link order
  std::vector<int> adjStart, adjFill, adj; ///< adj: the adjacency in CSR form, neighbours in link order
  std::vector<int> parent, bfs, kidStart, kidFill, kid, nkids, keyIdx, keyNode, pinLo, pinHi; ///< the tree as arrays: parents, breadth-first order, children in CSR form and their number; the key nodes' numbers; the pin layers' range
  std::vector<char> dead; ///< dead: nodes cut off the tree, dangling ends without a pin
  std::vector<long long> keys; ///< the tiles' keys
  std::vector<int> pieceBegin, pieceEnd;     ///< per key: its child pieces
  std::vector<int> pieceParent, pieceChild;  ///< per piece: key indices
  std::vector<int> altBegin;                 ///< per piece: first alt (size pieces + 1)
  std::vector<int> cornerBegin;              ///< per alt: first corner (size alts + 1)
  std::vector<Point> corners, path, cur; ///< the corners of every alternative, and two working paths
  std::vector<int> parentPiece; ///< the piece above each key node (parent piece)
  std::vector<double> G, nodeCost, keyVd, cornerVd, rc, curD, nxtD, altH; ///< costs: pieces (G), nodes, via demand at key nodes and corners, runs, the DP's current and next row, and each alternative (altH)
  std::vector<int> gAlt, gLast, nodeLo, nodeHi, childOff, childLayer, ch, bestCh, from, layOff, altLay; ///< choices behind those costs: alternatives (alt), layers (lay) and ranges, per node and child, with the offsets into them (off)
  std::vector<std::pair<int, int>> todo; ///< key nodes still to do when the answer is read back
  int L = 0;                               ///< the number of layers (L)
  double kInf = 0;                         ///< infinity (kInf): the cost of what cannot be
  int K = 0;                               ///< the number of key nodes (K)
  size_t P = 0;                            ///< the number of pieces (P)
  const TimingTree::Entry *tte = nullptr;  ///< the net's timing entry (tte), or null
  std::vector<int> pieceLen;               ///< Part 227: per piece: its length in steps (its current shape)
  std::vector<double> keyRows, keyMax;     ///< per key node: the timing row of the piece above it, and the row's largest value (max)

  /// Whether node v holds a pin.
  bool isPin(int v) const { return pinLo[v] >= 0; }
  /// The x of tile key k.
  static int xOf(long long k) { return static_cast<int>(static_cast<unsigned>(k & 0xffffffffLL)); }
  /// The y of tile key k.
  static int yOf(long long k) { return static_cast<int>(k >> 32); }
  /// The number of alternatives (alts).
  int nAlts() const { return static_cast<int>(cornerBegin.size()) - 1; }
  /// The number of runs of alternative a.
  int runsOf(int a) const { return cornerBegin[a + 1] - cornerBegin[a] - 1; }
  /// The node with tile key k, or -1.
  int nodeOf(long long k) const {
    const auto it = std::lower_bound(nodeKey.begin(), nodeKey.end(), k);
    return it != nodeKey.end() && *it == k ? static_cast<int>(it - nodeKey.begin()) : -1;
  }
};

// pattern3DNet, part 1: the next statements of the test
template <class T0, class T1> void pattern3DNetPart1(T0 &rn, T1 &sc) {
  sc.unit.clear();
  for (const Seg &s : rn.segs) {
    if (s.l1 != s.l2) {
      continue;
    }
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        sc.unit.emplace_back(1, x, s.y1);
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        sc.unit.emplace_back(0, s.x1, y);
      }
    }
  }
  std::sort(sc.unit.begin(), sc.unit.end());
  sc.unit.erase(std::unique(sc.unit.begin(), sc.unit.end()), sc.unit.end());
}

// pattern3DNet, part 2: the next statements of the test
template <class T0> void pattern3DNetPart2(T0 &sc) {
  sc.nodeKey.clear();
  for (const auto &e : sc.unit) {
    int x = std::get<1>(e), y = std::get<2>(e);
    sc.nodeKey.push_back(key2(x, y));
    sc.nodeKey.push_back(std::get<0>(e) ? key2(x + 1, y) : key2(x, y + 1));
  }
  std::sort(sc.nodeKey.begin(), sc.nodeKey.end());
  sc.nodeKey.erase(std::unique(sc.nodeKey.begin(), sc.nodeKey.end()), sc.nodeKey.end());
}

// pattern3DNet, part 3: pin layer ranges per node; a pin off the wire tree: leave this net alone
inline void pattern3DNetPart3(Pattern3DNetScratch &sc, int N) {
  sc.la.clear();
  sc.lb.clear();
  for (const auto &e : sc.unit) {
    int x = std::get<1>(e), y = std::get<2>(e);
    sc.la.push_back(sc.nodeOf(key2(x, y)));
    sc.lb.push_back(sc.nodeOf(std::get<0>(e) ? key2(x + 1, y) : key2(x, y + 1)));
  }
  sc.adjStart.assign(N + 1, 0);
  for (size_t i = 0; i < sc.la.size(); ++i) {
    ++sc.adjStart[sc.la[i] + 1];
    ++sc.adjStart[sc.lb[i] + 1];
  }
  for (int v = 0; v < N; ++v) {
    sc.adjStart[v + 1] += sc.adjStart[v];
  }
  sc.adjFill.assign(sc.adjStart.begin(), sc.adjStart.end() - 1);
  sc.adj.resize(sc.adjStart[N]);
  for (size_t i = 0; i < sc.la.size(); ++i) { // link(a, b): adj[a] gets b, then adj[b] gets a
    sc.adj[sc.adjFill[sc.la[i]]++] = sc.lb[i];
    sc.adj[sc.adjFill[sc.lb[i]]++] = sc.la[i];
  }
  // pin layer ranges per node; a pin off the wire tree: leave this net alone
  sc.pinLo.assign(N, -1);
  sc.pinHi.assign(N, -1);
}

// pattern3DNet, part 4: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetPart4(T0 &sc, T1 &N, T2 &root) {
  sc.parent.assign(N, -1);
  sc.bfs.assign(1, root);
  sc.parent[root] = root;
  for (size_t i = 0; i < sc.bfs.size(); ++i) {
    for (int a = sc.adjStart[sc.bfs[i]]; a < sc.adjStart[sc.bfs[i] + 1]; ++a) {
      int nb = sc.adj[a];
      if (sc.parent[nb] < 0) {
        sc.parent[nb] = sc.bfs[i];
        sc.bfs.push_back(nb);
      }
    }
  }
}

// pattern3DNet, part 5: the next statements of the test
inline void pattern3DNetPart5(Pattern3DNetScratch &sc, int N, int root) {
  sc.kidStart.assign(N + 1, 0);
  for (int v : sc.bfs) {
    if (v != root) {
      ++sc.kidStart[sc.parent[v] + 1];
    }
  }
  for (int v = 0; v < N; ++v) {
    sc.kidStart[v + 1] += sc.kidStart[v];
  }
  sc.kidFill.assign(sc.kidStart.begin(), sc.kidStart.end() - 1);
  sc.kid.resize(sc.kidStart[N]);
  for (int v : sc.bfs) {
    if (v != root) {
      sc.kid[sc.kidFill[sc.parent[v]]++] = v;
    }
  }
  sc.nkids.assign(N, 0);
  for (int v : sc.bfs) {
    sc.nkids[v] = sc.kidStart[v + 1] - sc.kidStart[v];
  }
  sc.dead.assign(N, 0);
  for (auto it = sc.bfs.rbegin(); it != sc.bfs.rend(); ++it) {
    int v = *it;
    if (v != root && sc.nkids[v] == 0 && !sc.isPin(v)) {
      sc.dead[v] = 1;
      --sc.nkids[sc.parent[v]];
    }
  }
}

// pattern3DNet, part 6: the next statements of the test
template <class T0, class T1> void pattern3DNetPart6(T0 &sc, T1 &root) {
  sc.keys.assign(1, sc.nodeKey[root]);
}

// pattern3DNet, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart7(T0 &sc, T1 &N, T2 &root, T3 &keyNode) {
  keyNode.assign(1, root);
  sc.keyIdx.assign(N, -1);
  sc.keyIdx[root] = 0;
  sc.pieceBegin.clear();
  sc.pieceEnd.clear();
  sc.pieceParent.clear();
  sc.pieceChild.clear();
}

// pattern3DNet, part 8: the next statements of the test
template <class T0, class T1> void pattern3DNetPart8(T0 &sc, T1 &pieceLen) {
  pieceLen.clear();
  sc.altBegin.assign(1, 0);
  sc.cornerBegin.assign(1, 0);
  sc.corners.clear();
}

/// Follows the tree from node u by its child c to the next key node, listing the tiles in sc.path; returns that key node.
template <class XOf, class YOf, class IsKey>
int walkToKeyNode(Pattern3DNetScratch &sc, const XOf &xOf, const YOf &yOf, const IsKey &isKey, int u, int c) {
  sc.path.assign(1, Point{xOf(sc.nodeKey[u]), yOf(sc.nodeKey[u])});
  int w = c;
  while (true) {
    sc.path.push_back({xOf(sc.nodeKey[w]), yOf(sc.nodeKey[w])});
    if (isKey(w)) {
      return w;
    }
    int nxt = -1;
    for (int b = sc.kidStart[w]; b < sc.kidStart[w + 1]; ++b) {
      if (!sc.dead[sc.kid[b]]) {
        nxt = sc.kid[b];
      }
    }
    w = nxt;
  }
}

/// The key index of node w, given one if it has none yet.
inline int keyIndexOf(Pattern3DNetScratch &sc, int w) {
  if (sc.keyIdx[w] < 0) {
    sc.keyIdx[w] = static_cast<int>(sc.keys.size());
    sc.keys.push_back(sc.nodeKey[w]);
    sc.keyNode.push_back(w);
  }
  return sc.keyIdx[w];
}

/// The corners of sc.path, its two ends included, in sc.cur.
inline void cornersOfPath(Pattern3DNetScratch &sc) {
  sc.cur.assign(1, sc.path.front());
  for (size_t i = 1; i + 1 < sc.path.size(); ++i) {
    const bool hPrev = sc.path[i].y == sc.path[i - 1].y, hNext = sc.path[i + 1].y == sc.path[i].y;
    if (hPrev != hNext) {
      sc.cur.push_back(sc.path[i]);
    }
  }
  sc.cur.push_back(sc.path.back());
}

/// Offers the piece's other shapes: the straight run when its ends are aligned, else the L shapes it does not have already.
template <class PushAlt> void pushOtherShapes(const Pattern3DNetScratch &sc, const PushAlt &pushAlt) {
  const Point pa = sc.path.front(), pb = sc.path.back();
  if (pa.x == pb.x || pa.y == pb.y) {
    if (sc.cur.size() > 2) {
      const Point st[2] = {pa, pb}; // aligned ends, a bent route: the straight run
      pushAlt(st, 2);
    }
    return;
  }
  const Point l1[3] = {pa, {pb.x, pa.y}, pb}; // horizontal first
  const Point l2[3] = {pa, {pa.x, pb.y}, pb}; // vertical first
  for (const Point *al : {l1, l2}) {
    const bool same = sc.cur.size() == 3 && std::equal(al, al + 3, sc.cur.begin(), [](const Point &a, const Point &b) {
      return a.x == b.x && a.y == b.y;
    });
    if (!same) {
      pushAlt(al, 3);
    }
  }
}

/// pattern3DNet: cuts the tree into pieces between key nodes, each with its present shape and its alternative ones.
template <class XOf, class YOf, class IsKey, class PushAlt>
void listPiecesAndShapes(Pattern3DNetScratch &sc, const XOf &xOf, const YOf &yOf, const IsKey &isKey, std::vector<int> &pieceLen,
                         const PushAlt &pushAlt) {
  for (size_t ki = 0; ki < sc.keys.size(); ++ki) { // grows while it runs: a piece's far end is a new key
    sc.pieceBegin.push_back(static_cast<int>(sc.pieceParent.size()));
    const int u = sc.keyNode[ki];
    for (int a = sc.kidStart[u]; a < sc.kidStart[u + 1]; ++a) {
      const int c = sc.kid[a];
      if (sc.dead[c]) {
        continue;
      }
      const int w = walkToKeyNode(sc, xOf, yOf, isKey, u, c);
      sc.pieceParent.push_back(static_cast<int>(ki));
      sc.pieceChild.push_back(keyIndexOf(sc, w));
      pieceLen.push_back(static_cast<int>(sc.path.size()) - 1);
      cornersOfPath(sc);
      pushAlt(sc.cur.data(), sc.cur.size());
      pushOtherShapes(sc, pushAlt);
      sc.altBegin.push_back(static_cast<int>(sc.cornerBegin.size()) - 1);
    }
    sc.pieceEnd.push_back(static_cast<int>(sc.pieceParent.size()));
  }
}
