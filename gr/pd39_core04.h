// pd39_core04.h -- part 4 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 4207-5045 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

#include "pd39_multi_search.h"

// Every tile currently occupied by this net's committed wire, one PathNode
// per tile per layer it's actually on -- the full "already part of the
// tree" source set MSMV needs, not just the original pin locations. Via
// segments (c.l1 != c.l2 at a single x,y) contribute one tile at each of
// the two layers they connect.
inline std::vector<PathNode> netFootprint(const std::vector<Seg> &segs) {
  std::vector<PathNode> out;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      out.push_back({s.x1, s.y1, s.l1});
      out.push_back({s.x1, s.y1, s.l2});
      continue;
    }
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
        out.push_back({x, s.y1, s.l1});
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        out.push_back({s.x1, y, s.l1});
      }
    }
  }
  return out;
}

/// Clears the net's route: takes its charges off the usage and empties it.
inline void clearRoute(const RoutingGrid &g, Usage &usage, RoutedNet &rn) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.segs.clear();
  rn.charges.clear();
}

/// Reconciles every pin's own layer with the layer its tile was reached on (the pins).
inline void reconcilePins(std::vector<int> &nodeLayer, RoutedNet &rn) {
  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}

/// Reconciles the layer of every point at `end`, where a path attached to the tree.
inline void reconcileEnd(std::vector<int> &nodeLayer, const PathNode &end, RoutedNet &rn) {
  for (size_t i = 0; i < rn.pts.size(); ++i) {
    if (rn.pts[i].x == end.x && rn.pts[i].y == end.y) {
      reconcile(nodeLayer, static_cast<int>(i), end.l, rn.pts[i], rn.segs);
    }
  }
}

// Grows the whole net incrementally via MSMV, replacing rn.mst's fixed
// per-edge loop entirely -- the topology itself is decided by this
// process, not read from a precomputed MST. Pin order (which pin starts
// "connected") doesn't matter for correctness, only for which of several
// equal-cost trees comes out; pts[0] is as good a start as any.
inline void routeNetSlowMSMV(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                       SearchRegion &region, double epsilon, RoutedNet &rn) {
  NetClock netClock(rn.net, kNtMaze); // Part 131
  clearRoute(g, usage, rn);
  std::vector<int> nodeLayer(rn.pts.size(), -1);

  std::vector<size_t> remaining;
  for (size_t i = 1; i < rn.pts.size(); ++i) {
    remaining.push_back(i);
  }
  // The starting pin is "connected" with no committed wire yet -- source at
  // "any layer," matching how a fresh pin has never been assigned one.
  std::vector<PathNode> sourceSet = {{rn.pts[0].x, rn.pts[0].y, -1}};

  while (!remaining.empty()) {
    std::vector<Point> sinks;
    for (size_t idx : remaining) {
      sinks.push_back(rn.pts[idx]);
    }

    MSMVResult r = routeStepMSMV({g, prices, lp, region}, sourceSet, sinks, rn.net->minWidth, rn.boxMargin);
    if (!r.found) {
      if (gSearchWantedOut) {
        return; // pd38route: the caller puts the net back and defers it
      }
      fail("vroute: MSMV found no path to any remaining pin even after margin "
           "expansion -- this should not happen on a fully connected grid");
    }

    commitPath({g, prices, usage, epsilon}, rn.net->minWidth, r.path, rn.segs, rn.charges);

    size_t reachedIdx = remaining[r.sinkIndex];
    reconcile(nodeLayer, static_cast<int>(reachedIdx), r.path.back().l, rn.pts[reachedIdx], rn.segs);
    // The other end of this path attached somewhere in the existing
    // source set -- record that attachment's layer too, in case it lands
    // on a pin's own point rather than mid-wire.
    reconcileEnd(nodeLayer, r.path.front(), rn);

    remaining.erase(remaining.begin() + r.sinkIndex);
    sourceSet = netFootprint(rn.segs);
  }

  reconcilePins(nodeLayer, rn);
}

// Part 215 (2026-11-24): fixed-topology slow-tier searches run (VROUTE_MSMV=0) -- the self-test's evidence that its
// congested design reaches this path (review F2: the old test's design never escalated a net, so it passed at 0%).
std::atomic<long long> gFixedTopologySlowRoutes{0};

// Routes one net with the slow tier: same shape as mroute's routeNet.
inline void routeNetSlow(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                   SearchRegion &region, double epsilon, RoutedNet &rn) {
  gFixedTopologySlowRoutes.fetch_add(1, std::memory_order_relaxed);
  clearRoute(g, usage, rn);
  std::vector<int> nodeLayer(rn.pts.size(), -1);

  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    DijkstraResult r = routeSegment({g, prices, lp, region}, p1, p2, rn.net->minWidth, rn.boxMargin);
    if (!r.found) {
      fail("vroute: no path found between tree points even after margin expansion -- "
           "this should not happen on a fully connected grid");
    }

    commitPath({g, prices, usage, epsilon}, rn.net->minWidth, r.path, rn.segs, rn.charges);
    reconcile(nodeLayer, e.first, r.path.front().l, p1, rn.segs);
    reconcile(nodeLayer, e.second, r.path.back().l, p2, rn.segs);
  }

  reconcilePins(nodeLayer, rn);
}

#include "giant_net_shared.h"

// ---------------------------------------------------------------------------
// The loop: phase A (fast tier, exactly nproute's algorithm including its
// cleanup pass) then phase B (escalate whatever's still overflowed to the
// slow tier and keep negotiating).
// ---------------------------------------------------------------------------

inline long long totalOverflow(const RoutingGrid &g, const Usage &u) {
  (void)g; // capacity now lives in Usage (u.capH/capV); g kept for call-site consistency
  long long total = 0;
  for (size_t i = 0; i < u.h.size(); ++i) {
    if (u.h[i] > u.capH[i]) {
      total += u.h[i] - u.capH[i];
    }
  }
  for (size_t i = 0; i < u.v.size(); ++i) {
    if (u.v[i] > u.capV[i]) {
      total += u.v[i] - u.capV[i];
    }
  }
  return total;
}

/// Whether an edge of charge c overflows.
inline bool chargeOverflowed(const RoutingGrid &g, const Usage &u, const ChargeRecord &c) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      if (u.h[g.hIndex(x, c.cross, c.layer)] > u.capH[g.hIndex(x, c.cross, c.layer)]) {
        return true;
      }
    }
    return false;
  }
  for (int y = c.a; y < c.b; ++y) {
    if (u.v[g.vIndex(c.cross, y, c.layer)] > u.capV[g.vIndex(c.cross, y, c.layer)]) {
      return true;
    }
  }
  return false;
}

inline bool netOverflowed(const RoutingGrid &g, const Usage &u, const RoutedNet &rn) {
  for (const ChargeRecord &c : rn.charges) {
    if (chargeOverflowed(g, u, c)) {
      return true;
    }
  }
  return false;
}

#include "charged_edges_shared.h"

inline long long overflowOverUnion(const RoutingGrid &g, const Usage &u,
                             const std::vector<ChargeRecord> &a,
                             const std::vector<ChargeRecord> &b) {
  long long total = 0;
  for (const EdgeRef &e : chargedEdges(g, a, b)) {
    if (e.first) {
      total += std::max(0, u.h[e.second] - u.capH[e.second]);
    } else {
      total += std::max(0, u.v[e.second] - u.capV[e.second]);
    }
  }
  return total;
}

// ---------------------------------------------------------------------------
// pd4route's own mechanism: NTHU-Route 2.0's refinement stage
// (Post_processing.cpp), run on the finished 2D solution before layer
// assignment. See the file header.
// ---------------------------------------------------------------------------

/// The refinement settings: how the finished 2D solution is refined.
struct RefineSettings {
  bool enabled = true; ///< whether refinement is enabled
  int iters = 20;  ///< NTHU's iteration_p3
  int boxInit = 10; ///< NTHU's init_box_size_p3
  int boxInc = 15;  ///< NTHU's box_size_inc_p3
  AcceptMode accept = AcceptMode::kKeep; ///< NTHU keeps every reroute
  /// Part 213: PD39ROUTE_REFINE_KEEP_ABOVE=N (0 = off): a refinement entered at N or more units of 2D overflow keeps
  /// every reroute whatever `accept` says (newblue3: revert threw away half its reroutes, 33318 -> 31434 with keep).
  long long keepAbove = 0;
  /// pd5route: PD5ROUTE_REFINE_ORDER=shuffle reroutes each iteration's
  /// overflowed nets in a seeded random order (seed PD5ROUTE_SEED, mixed with
  /// the iteration) instead of NTHU's fixed (overflow, bbox) order, which on
  /// newblue1 re-derived the same routes every iteration once it plateaued.
  bool shuffle = false;
  unsigned seed = 1; ///< the seed of the random order
  bool pieces = false; ///< pd6route: PD6ROUTE_PIECES
  int plateau = 0;            ///< pd12route: PD12ROUTE_REFINE_PLATEAU (0 = off)
  double plateauGain = 0.01;  ///< pd12route: PD12ROUTE_PLATEAU_GAIN / 100
  long long plateauMin = 0;   ///< pd12route: PD12ROUTE_PLATEAU_MIN
  int boxCap = 0;             ///< pd13route: the box margin's cap, PD13ROUTE_*_BOX_CAP; 0: none
  /// Part 147: PD39ROUTE_REFINE_ANNEAL=T0,alpha (T0 0 = off): with the revert rule, a worse reroute is kept with
  /// probability exp(-added local overflow / T), T = T0 x alpha^iteration; the best state is still what is kept.
  double annealT0 = 0;
  double annealAlpha = 0.9; ///< anneal alpha: the temperature's factor per iteration
  /// Part 152: PD39ROUTE_REFINE_SHIFT=k[,radius] (k 0 = off): before refinement's first iteration, legal nets'
  /// straight pieces on full edges within `radius` parallel rows (columns) of an overflowed edge are shifted
  /// sideways by up to k rows (columns) where every new edge has room -- making room for the overflowed nets.
  int shiftK = 0, shiftRadius = 2;
  /// Part 191: PD39ROUTE_REFINE_EVICT=nets[,margin[,blockers[,passes]]] (nets 0 = off): before refinement's first
  /// iteration, blocker eviction chains (evictChains) for up to `nets` overflowed nets per pass, `passes` passes
  /// while a pass keeps a chain.
  int evictNets = 0, evictMargin = 10, evictBlockers = 8, evictPasses = 3;
  /// Part 168: PD39ROUTE_REFINE_STOP=W (0 = off): below PD12ROUTE_PLATEAU_MIN, where the plateau rule does not
  /// apply, refinement stops after W iterations in a row without any gain. Its overflow never rises (the revert
  /// rule), and on every residue run traced its last gain came by iteration 9.
  int lowStop = 0;
};

// pd5route: parses PD5ROUTE_REFINE_ORDER (nthu | shuffle; unset = nthu) and
// PD5ROUTE_SEED (integer >= 0; unset = 1). Fails loudly on anything else.
inline bool parseRefineOrder(const char *order, const char *seed, RefineSettings &r, std::string &err) {
  if (order) {
    std::string o(order);
    if (o == "nthu") {
      r.shuffle = false;
    } else if (o == "shuffle") {
      r.shuffle = true;
    } else {
      err = "PD5ROUTE_REFINE_ORDER must be nthu or shuffle (got '" + o + "')";
      return false;
    }
  }
  if (seed) {
    char *end = nullptr;
    long v = std::strtol(seed, &end, 10);
    if (end == seed || *end != '\0' || v < 0 || v > 2000000000L) {
      err = std::string("PD5ROUTE_SEED must be an integer >= 0 (got '") + seed + "')";
      return false;
    }
    r.seed = static_cast<unsigned>(v);
  }
  return true;
}

// Parses the refine settings: PD4ROUTE_REFINE (0|1), _ITERS (>= 0), _BOX_INIT (>= 1), _BOX_INC (>= 0),
// _ACCEPT (keep|revert). Unset = NTHU's values above. Fails loudly.
inline bool parseRefineSettings(const char *enabled, const char *iters, const char *boxInit,
                         const char *boxInc, const char *accept, RefineSettings &out,
                         std::string &err) {
  RefineSettings r;
  if (!parseFlag01(enabled, "PD4ROUTE_REFINE", r.enabled, err) ||
      !parseAtLeast(iters, "PD4ROUTE_REFINE_ITERS", 0, r.iters, err) ||
      !parseAtLeast(boxInit, "PD4ROUTE_REFINE_BOX_INIT", 1, r.boxInit, err) ||
      !parseAtLeast(boxInc, "PD4ROUTE_REFINE_BOX_INC", 0, r.boxInc, err) ||
      !parseWord<AcceptMode>(accept, "PD4ROUTE_REFINE_ACCEPT", {"keep", AcceptMode::kKeep}, {"revert", AcceptMode::kRevert},
                             r.accept, err)) {
    return false;
  }
  out = r;
  return true;
}

// Sum over a net's charged 2D tile edges of that edge's overflow -- NTHU's
// per-path total_overflow (an edge shared by several of this net's pieces
// is counted each time, as NTHU counts per 2-pin path).
inline long long netOverflowAmount(const RoutingGrid &g, const Usage &u, const RoutedNet &rn) {
  long long total = 0;
  for (const ChargeRecord &c : rn.charges) {
    if (c.horizontal) {
      for (int x = c.a; x < c.b; ++x) {
        size_t i = g.hIndex(x, c.cross, c.layer);
        total += std::max(0, u.h[i] - u.capH[i]);
      }
    } else {
      for (int y = c.a; y < c.b; ++y) {
        size_t i = g.vIndex(c.cross, y, c.layer);
        total += std::max(0, u.v[i] - u.capV[i]);
      }
    }
  }
  return total;
}

// NTHU's refinement order (Post_processing.cpp: COUNTER sorted descending by
// (total_overflow, bsize)): most overflow first, then the larger pin
// bounding box. Only nets with overflow > 0 are returned. Stable.
inline std::vector<size_t> refineOrder(const std::vector<long long> &overflow, const std::vector<int> &bbox) {
  std::vector<size_t> order;
  for (size_t i = 0; i < overflow.size(); ++i) {
    if (overflow[i] > 0) {
      order.push_back(i);
    }
  }
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    if (overflow[a] != overflow[b]) {
      return overflow[a] > overflow[b];
    }
    return bbox[a] > bbox[b];
  });
  return order;
}

// The order refine2D reroutes in, iteration `it`: NTHU's, or (shuffle) the
// same set in a seeded permutation that differs per iteration and is
// reproducible run to run.
inline std::vector<size_t> refineOrderFor(const std::vector<long long> &overflow, const std::vector<int> &bbox,
                                   const RefineSettings &rs, int it) {
  std::vector<size_t> order = refineOrder(overflow, bbox);
  if (rs.shuffle) {
    std::mt19937 rng(rs.seed * 1000003u + static_cast<unsigned>(it));
    // pd39route: Fisher-Yates on the engine's raw output (fully specified),
    // not std::shuffle (library-defined).
    for (size_t i = order.size(); i > 1; --i) {
      uint64_t r = (static_cast<uint64_t>(rng()) << 32) | rng();
      std::swap(order[i - 1], order[static_cast<size_t>(r % i)]);
    }
  }
  return order;
}

// Gives nets read back from a route file (readRouteAs2D: 2D wire segs
// only) what the 2D stage's own nets carry: unique pin tiles as pts, the
// giant flag, and 2D charges for every wire seg (amount = width + layer-0
// spacing, commitPath's own rule on the synthetic layer).
inline void prepareFor2DRefine(const Design &d, std::vector<RoutedNet> &nets) {
  const RoutingGrid &g = d.grid;
  for (RoutedNet &rn : nets) {
    rn.pts.clear();
    for (const Pin &p : rn.net->pins) {
      bool dup = false;
      for (const Point &q : rn.pts) {
        dup = dup || (q.x == p.x && q.y == p.y);
      }
      if (!dup) {
        rn.pts.push_back({p.x, p.y});
      }
    }
    rn.giant = rn.net->pins.size() > kGiantNetPins;
    rn.charges.clear();
    int amount = rn.net->minWidth + g.minSpacing[0];
    for (const Seg &sg : rn.segs) {
      if (sg.l1 != sg.l2 || (sg.x1 == sg.x2 && sg.y1 == sg.y2)) {
        continue;
      }
      bool h = sg.y1 == sg.y2;
      int lo = h ? std::min(sg.x1, sg.x2) : std::min(sg.y1, sg.y2);
      int hi = h ? std::max(sg.x1, sg.x2) : std::max(sg.y1, sg.y2);
      rn.charges.push_back({h, h ? sg.y1 : sg.x1, lo, hi, 0, amount});
    }
  }
}

inline Usage usageFromCharges(const RoutingGrid &g, const std::vector<RoutedNet> &nets) {
  Usage u(g);
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, u, c);
    }
  }
  return u;
}
