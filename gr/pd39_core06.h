// pd39_core06.h -- part 6 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 5881-6720 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// Calls f(horizontal, edge index) for every tile edge the charges cover.
template <class F> void forChargedEdges(const RoutingGrid &g, const std::vector<ChargeRecord> &cs, F &&f) {
  for (const ChargeRecord &c : cs) {
    for (int t = c.a; t < c.b; ++t) {
      f(c.horizontal, c.horizontal ? g.hIndex(t, c.cross, c.layer) : g.vIndex(c.cross, t, c.layer));
    }
  }
}

/// Which nets lie on each tile edge, kept up to date as chains move them.
struct EvictIndex {
  const RoutingGrid &g;                   ///< the grid
  std::vector<RoutedNet> &nets;           ///< every net
  std::vector<std::vector<int>> onH, onV; ///< per horizontal and vertical edge: the nets on it

  /// Adds a net: enters it on the edges it is charged for.
  void add(int id) {
    forChargedEdges(g, nets[static_cast<size_t>(id)].charges, [&](bool h, size_t e) { (h ? onH : onV)[e].push_back(id); });
  }
  /// Removes a net: takes it off the edges it is charged for.
  void remove(int id) {
    forChargedEdges(g, nets[static_cast<size_t>(id)].charges, [&](bool h, size_t e) {
      std::vector<int> &l = (h ? onH : onV)[e];
      const auto it = std::find(l.begin(), l.end(), id);
      if (it != l.end()) {
        l.erase(it);
      }
    });
  }
  /// Puts a net back on the route it had, its usage with it.
  void putBack(Usage &usage, const EvictChainsSaved &s) {
    RoutedNet &rn = nets[static_cast<size_t>(s.id)];
    remove(s.id);
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(g, usage, c);
    }
    rn.charges = s.charges;
    rn.segs = s.segs;
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, usage, c);
    }
    add(s.id);
  }
};

/// Half the perimeter of the box around a net's pins.
inline int pinBoxHalfPerimeter(const RoutedNet &rn) {
  int x0 = rn.pts[0].x, x1 = x0, y0 = rn.pts[0].y, y1 = y0;
  for (const Point &p : rn.pts) {
    x0 = std::min(x0, p.x);
    x1 = std::max(x1, p.x);
    y0 = std::min(y0, p.y);
    y1 = std::max(y1, p.y);
  }
  return (x1 - x0) + (y1 - y0);
}

/// The wire the charges cover, in tile edges.
inline long long chargedWire(const std::vector<ChargeRecord> &cs) {
  return std::accumulate(cs.begin(), cs.end(), 0LL, [](long long w, const ChargeRecord &c) { return w + (c.b - c.a); });
}

#include "pd39_evict.h"

// Part 213: refinement's acceptance for a stage entered at `total` units of 2D overflow.
inline AcceptMode refineAcceptFor(const RefineSettings &rs, long long total) {
  return (rs.keepAbove > 0 && total >= rs.keepAbove) ? AcceptMode::kKeep : rs.accept;
}

#include "pd39_refine.h"

// ---------------------------------------------------------------------------
// pd5route's own mechanism 2: hotspot rip-up. Every net touching the box
// around the remaining overflow is rerouted -- overflowed or not -- under
// pd2route's winning negotiation (present-demand pricing, every reroute
// kept), round after round for the nets still overflowed, and the best
// whole-grid state seen is kept. Refinement reroutes only overflowed nets;
// this also moves the legal nets packed around them.
// ---------------------------------------------------------------------------

// pd14route: the work-gated plateau rule. bestAfter[k] and popsAfter[k]
// are the best overflow and the cumulative search expansions after k rounds
// ([0] = at the stage's start). With window N > 0: stop after round k >= N
// when those N rounds expanded at least `pops` nodes and the best fell by
// less than max(1, gain * bestAfter[k - N]).
inline bool workGatedPlateau(const std::vector<long long> &bestAfter, const std::vector<long long> &popsAfter, int window,
                      long long pops, double gain) {
  if (window <= 0 || bestAfter.size() != popsAfter.size() || bestAfter.size() < static_cast<size_t>(window) + 1) {
    return false;
  }
  size_t k = bestAfter.size() - 1;
  if (popsAfter[k] - popsAfter[k - window] < pops) {
    return false;
  }
  return plateauReached(bestAfter, window, gain, 0);
}

// pd14route: PD14ROUTE_REGION_COST_WINDOW (rounds) and _COST_POPS
// (expansions), integers >= 0. Unset leaves a value as it is.
inline bool parseCostPlateau(const char *window, const char *pops, int &windowOut, long long &popsOut, std::string &err) {
  if (window) {
    char *end = nullptr;
    long x = std::strtol(window, &end, 10);
    if (end == window || *end != '\0' || x < 0 || x > 1000000) {
      err = std::string("PD14ROUTE_REGION_COST_WINDOW must be an integer >= 0 (got '") + window + "')";
      return false;
    }
    windowOut = static_cast<int>(x);
  }
  if (pops) {
    char *end = nullptr;
    long long x = std::strtoll(pops, &end, 10);
    if (end == pops || *end != '\0' || x < 0) {
      err = std::string("PD14ROUTE_REGION_COST_POPS must be an integer >= 0 (got '") + pops + "')";
      return false;
    }
    popsOut = x;
  }
  return true;
}

// pd38route: PD38ROUTE_REGION_COST_REL. The work-gated stop's threshold,
// scaled to the design: min(absPops, rel x before), where `before` is the
// search expansions made before the region stage. rel <= 0 leaves absPops;
// absPops 0 (no absolute threshold) gives rel x before alone; the product
// saturates instead of overflowing.
inline long long relativeCostPops(long long absPops, double rel, long long before) {
  if (!(rel > 0.0)) {
    return absPops;
  }
  double t = rel * static_cast<double>(std::max(0LL, before));
  long long scaled = t >= 9.0e18 ? std::numeric_limits<long long>::max() : static_cast<long long>(t);
  return absPops > 0 ? std::min(absPops, scaled) : scaled;
}

// pd38route: PD38ROUTE_REGION_COST_REL, a number >= 0 (0 = off). Unset
// leaves the value as it is.
inline bool parseCostRel(const char *v, double &out, std::string &err) {
  if (!v) {
    return true;
  }
  char *end = nullptr;
  double x = std::strtod(v, &end);
  if (end == v || *end != '\0' || !(x >= 0.0) || x > 1.0e6) {
    err = std::string("PD38ROUTE_REGION_COST_REL must be a number from 0 to 1e6 (got '") + v + "')";
    return false;
  }
  out = x;
  return true;
}

/// The region stage's settings.
struct RegionSettings {
  bool enabled = false; ///< enabled by PD5ROUTE_REGION
  int expand = 5;       ///< PD5ROUTE_REGION_EXPAND: tiles added around the overflow's bbox
  int rounds = 60;      ///< PD5ROUTE_REGION_ROUNDS
  int boxInit = 10;     ///< PD5ROUTE_REGION_BOX_INIT: MSMV margin in round 0
  int boxGrow = 2;      ///< PD5ROUTE_REGION_BOX_GROW: added per round
  bool pieces = false;  ///< pd6route: PD6ROUTE_PIECES
  int costWindow = 0;         ///< pd14route: PD14ROUTE_REGION_COST_WINDOW (0 = off)
  long long costPops = 0;     ///< pd14route: PD14ROUTE_REGION_COST_POPS
  /// Part 199: PD39ROUTE_REGION_COST_REROUTES=N (0 = off) -- the work-gated stop also fires when the window's rounds
  /// rerouted at least N nets (the count each round's trace line reports) without the gain. Expansions stopped
  /// measuring a round's cost once the search could run from both ends (Part 198: 43x fewer per round on bigblue4,
  /// 5x on newblue7, so no rescaled PD14ROUTE_REGION_COST_POPS fits both); a round's reroutes do not depend on how
  /// each is searched, and stay deterministic. 1.6 M per 150 rounds is 3.2e10 expansions at bigblue4's one-ended
  /// 19060 per reroute: replayed on the sixteen one-ended traces it stops exactly where the expansion rule did.
  long long costReroutes = 0;
  int plateau = 0;            ///< pd12route: PD12ROUTE_REGION_PLATEAU (0 = off)
  double plateauGain = 0.01;  ///< pd12route: PD12ROUTE_PLATEAU_GAIN / 100
  long long plateauMin = 0;   ///< pd12route: PD12ROUTE_PLATEAU_MIN
  int boxCap = 0;             ///< pd13route: the box margin's cap, PD13ROUTE_*_BOX_CAP; 0: none
  int vcapTracks = 0;         ///< pd22route: PD22ROUTE_VCAP (0 = off)
  int vcapRadius = 5;         ///< pd22route: PD22ROUTE_VCAP_RADIUS
  double lagrange = 0;        ///< pd39route (Part 135): PD39ROUTE_REGION_LAGRANGE, the multipliers' step (0 = off)
  ExpMult expMult;            ///< Part 289: PD39ROUTE_REGION_EXPMULT, replaces that step when on
  double overSlack = -1;      ///< Part 179: PD39ROUTE_REGION_OVER, the over-capacity cost's slack (< 0 = off)
  /// Part 138: PD39ROUTE_REGION_BOX_EVIDENCE = step (0 = off): each net keeps its own margin, from boxInit,
  /// grown by `step` (to boxCap) after a reroute whose search was box-limited and left the net overflowed,
  /// instead of every net's margin being boxInit + boxGrow x round.
  int evidenceStep = 0;
  /// Part 138: PD39ROUTE_REGION_WL_FLOOR (>= 0; 0 = off, NTHU's decay): the region stage's present-demand
  /// WL term is max(factor, floor). PD1ROUTE_WL_FLOOR never reached this stage (its own CostSettings).
  double wlFloor = 0;
  std::string dumpTag = "A"; ///< Part 140 (trace): this stage's file name tag (A, A<variant>, B)
  /// Part 141: PD39ROUTE_REGION_BOX_CAP_B -- the reclaim path's region box cap (-1 = the same as boxCap). That
  /// path starts from the overflow the reclaim injects (bigblue2: 20734), which needs wider boxes.
  int boxCapB = -1;
  /// Part 144: damping for the residue's oscillation. damp (PD39ROUTE_REGION_DAMP, 0-1; 0 = off): while a net is
  /// rerouted, the congestion part of the cost of the edges on its previous route is scaled by 1 - damp.
  /// cooldown (PD39ROUTE_REGION_COOLDOWN, rounds; 0 = off): a net rerouted in round r is not rerouted in rounds
  /// r+1 .. r+cooldown.
  double damp = 0;
  int cooldown = 0; ///< cooldown: rounds a rerouted net then sits out (see damp above)
  /// Part 150: PD39ROUTE_REGION_WALL_H=B[,from] (B 0 = off): the wall-aware heuristic with minima kept per block
  /// of B rows / columns, from region round `from` on.
  int wallB = 0, wallFrom = 0;
  /// Part 146: PD39ROUTE_REGION_ABORT=above,rounds (above 0 = off): when more than `above` units of 2D overflow
  /// enter the stage and its best is still not below its start after `rounds` rounds, stop -- such a stage
  /// returned its start in every run seen (Part 142), so the routes are the same, sooner.
  long long abortAbove = 0;
  int abortRounds = 20; ///< abort after this many rounds
  /// Part 159 (track A, step A2): PD39ROUTE_REGION_BATCH=B[,spread] (B 0 = off) -- path A's rounds through the
  /// slow tier's batched executor: each batch of B nets searched against a snapshot on PD37ROUTE_THREADS threads,
  /// committed in net order, "fresh" conflicts carried to the next batch; the round's nets dealt round-robin over
  /// spread x spread-tile cells first (0 = net order). Deterministic, the same at any thread count; not
  /// byte-identical to the sequential stage.
  int batch = 0, batchSpread = 0;
  /// Part 160: PD39ROUTE_REGION_BATCH=B,spread,1 -- the box conflict rule: a net is carried when an earlier commit
  /// in its batch touched any tile it can read (its net box plus the search margin), not only when it would push
  /// an edge an earlier commit filled. PD39ROUTE_REGION_BATCH_UNTIL=K (0 = every round): batched rounds before
  /// round K, sequential from K on.
  bool batchBox = false;
  int batchUntil = 0; ///< batch until this round (see batchBox above; 0: every round)
  /// Part 161: PD39ROUTE_REGION_BATCH_ADAPT=F (0 = off): the stage's round budget is counted in sequential rounds,
  /// a batched round counting 1/F (a batched round costs a third to a quarter of a sequential one; Part 160: twice
  /// the rounds recovered newblue1). While batched, a stall -- its best not improved by the plateau gain within the
  /// plateau window, with no overflow floor (the standard's plateau floor, 1000, never lets the plateau rule act on
  /// a residue) -- switches it to sequential rounds for the rest of the budget, with fresh windows.
  int batchAdapt = 0;
  /// Part 163: PD39ROUTE_REGION_BATCH_ROUNDS=F (0 = off): a batched (path A) stage gets F x the round budget, all
  /// batched -- Parts 160-161's rule (newblue1 30 = sequential, newblue4 148 vs 154). Unlike raising
  /// PD5ROUTE_REGION_ROUNDS, it leaves the reclaim path's sequential region stage as it is.
  int batchRounds = 0;
  /// Part 165: PD39ROUTE_REGION_BATCH_MAX=N (0 = no limit): batch only a stage entering with at most N units of 2D
  /// overflow -- the hotspot regime; a stage entering with more (newblue3's spread overflow, 41504) runs
  /// sequentially with its normal budget (Part 163: batched, it ended worse and slower).
  long long batchMax = 0;
  /// Part 167: PD39ROUTE_REGION_BATCH_FALLBACK=G (0 = off): a batched stage that ends having improved on its start
  /// by less than G units (1: never beat its start -- Part 166's bigblue4, 406 -> 406 in 150 batched rounds where
  /// sequential rounds reach 396) puts its members back on their entry routes and runs again as the sequential
  /// stage, with its normal budget. The rerun is the sequential stage exactly: the stage builds its usage and
  /// prices from the routes it is given.
  long long batchFallback = 0;
};

// pd22route: PD22ROUTE_VCAP (tracks, 0-1000) and PD22ROUTE_VCAP_RADIUS
// (tiles, 0-1000); unset keeps the defaults. Fails loudly on anything else.
inline bool parseVirtualCap(const char *tracks, const char *radius, RegionSettings &out, std::string &err) {
  int t = out.vcapTracks, r = out.vcapRadius;
  if (!parseBounded(tracks, "PD22ROUTE_VCAP", 0, 1000, "0-1000", t, err) ||
      !parseBounded(radius, "PD22ROUTE_VCAP_RADIUS", 0, 1000, "0-1000", r, err)) {
    return false;
  }
  out.vcapTracks = t;
  out.vcapRadius = r;
  return true;
}

inline bool parseRegionSettings(const char *enabled, const char *expand, const char *rounds, const char *boxInit,
                         const char *boxGrow, RegionSettings &out, std::string &err) {
  RegionSettings r;
  if (!parseFlag01(enabled, "PD5ROUTE_REGION", r.enabled, err) ||
      !parseAtLeast(expand, "PD5ROUTE_REGION_EXPAND", 0, r.expand, err) ||
      !parseAtLeast(rounds, "PD5ROUTE_REGION_ROUNDS", 0, r.rounds, err) ||
      !parseAtLeast(boxInit, "PD5ROUTE_REGION_BOX_INIT", 1, r.boxInit, err) ||
      !parseAtLeast(boxGrow, "PD5ROUTE_REGION_BOX_GROW", 0, r.boxGrow, err)) {
    return false;
  }
  out = r;
  return true;
}

/// A box of tiles.
struct TileBox {
  int x0, y0, x1, y1; ///< inclusive tile bounds, (x0, y0) to (x1, y1)
};

inline bool tileInBox(const TileBox *box, int x, int y) {
  return x >= box->x0 && x <= box->x1 && y >= box->y0 && y <= box->y1;
}

/// Calls onEdge(x, y, x2, y2) with the two tiles of every overflowed 2D edge, the horizontal ones first.
template <class OnEdge> void forEachOverflowedEdge2D(const RoutingGrid &g, const Usage &u, OnEdge onEdge) {
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      if (const size_t i = g.hIndex(x, y, 0); u.h[i] > u.capH[i]) {
        onEdge(x, y, x + 1, y);
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      if (const size_t i = g.vIndex(x, y, 0); u.v[i] > u.capV[i]) {
        onEdge(x, y, x, y + 1);
      }
    }
  }
}

// The bounding box of every overflowed 2D edge's tiles (both ends),
// expanded by `expand` and clipped to the grid. False when nothing
// overflows.
inline bool overflowRegion(const RoutingGrid &g, const Usage &u, int expand, TileBox &box) {
  bool any = false;
  box = {g.nx, g.ny, -1, -1};
  auto add = [&](int x, int y) {
    box.x0 = std::min(box.x0, x);
    box.y0 = std::min(box.y0, y);
    box.x1 = std::max(box.x1, x);
    box.y1 = std::max(box.y1, y);
    any = true;
  };
  forEachOverflowedEdge2D(g, u, [&](int x, int y, int x2, int y2) {
    add(x, y);
    add(x2, y2);
  });
  if (!any) {
    return false;
  }
  box.x0 = std::max(0, box.x0 - expand);
  box.y0 = std::max(0, box.y0 - expand);
  box.x1 = std::min(g.nx - 1, box.x1 + expand);
  box.y1 = std::min(g.ny - 1, box.y1 + expand);
  return true;
}

// Does any of this net's charged 2D tile edges have an end inside `box`?
inline bool netTouchesBox(const RoutedNet &rn, const TileBox &box) {
  auto in = [&](int x, int y) { return x >= box.x0 && x <= box.x1 && y >= box.y0 && y <= box.y1; };
  for (const ChargeRecord &c : rn.charges) {
    for (int k = c.a; k <= c.b; ++k) {
      if (c.horizontal ? in(k, c.cross) : in(c.cross, k)) {
        return true;
      }
    }
  }
  return false;
}

/// What the region stage did (its report).
struct RegionReport {
  long long before = 0, after = 0; ///< 2D overflow before and after
  int regionNets = 0, roundsRun = 0; ///< nets in the region, and rounds run
  TileBox box{0, 0, -1, -1}; ///< the region's box of tiles
  bool costStopped = false; ///< pd14route: stopped by the work-gated rule
  long long pops = 0;       ///< pd14route: pops: search-node expansions in the stage
  bool plateaued = false; ///< pd12route: stopped by the plateau rule
  double seconds = 0;     ///< pd12route: wall time of the stage in seconds
  int lastMargin = 0;     ///< pd13route: the margin of the last round run
  long long vcapEdges = 0; ///< pd22route: 2D edges priced against a virtual capacity
  int vcapReduction = 0;   ///< pd22route: reduction of the virtual capacity: capacity units taken off each
  bool cancelled = false;  ///< pd22route: stopped by the fallback's cancel flag
  bool aborted = false;    ///< Part 146: stopped early, no better than its start (PD39ROUTE_REGION_ABORT)
  int switchedAt = -1;     ///< Part 161: the round a batched stage switched to sequential (-1: it did not)
  int threadsMin = 0, threadsMax = 0; ///< Part 165: the fewest and most threads a batched round ran on
  bool fallbackDue = false;    ///< Part 167: a batched stage short of PD39ROUTE_REGION_BATCH_FALLBACK, routes reset
  int fallbackFrom = -1;       ///< Part 167: the fallback came after this many batched rounds, then the sequential rerun (-1: none)
  long long fallbackBest = 0;  ///< Part 167: the batched rounds' best
  double fallbackSeconds = 0;  ///< Part 167: their time (included in `seconds`)
  long long wallBuilds = 0, wallLowered = 0; ///< Part 150: the wall-aware heuristic's table
  long long evReroutes = 0, evLimited = 0, evGrew = 0; ///< Part 138: box evidence (ev: reroutes, limited by the box, grew it), summed over rounds
  double evMeanMargin = 0;                               ///< Part 138: members' mean margin at the end
};

/// The tiles within `margin` tiles of an overflowed edge's ends, marked 1 (near overflow).
inline std::vector<char> tilesNearOverflow(const RoutingGrid &g, const Usage &u, int margin) {
  std::vector<char> tiles(static_cast<size_t>(g.nx) * g.ny, 0);
  forEachOverflowedEdge2D(g, u, [&](int x0, int y0, int x1, int y1) {
    for (int y = std::max(0, y0 - margin); y <= std::min(g.ny - 1, y1 + margin); ++y) {
      for (int x = std::max(0, x0 - margin); x <= std::min(g.nx - 1, x1 + margin); ++x) {
        tiles[static_cast<size_t>(y) * g.nx + x] = 1;
      }
    }
  });
  return tiles;
}

// pd22route: the virtual-capacity zone. Every 2D edge with an end tile
// within `radius` tiles (x and y) of a tile of an edge overflowed in `u`
// gets reduction `reduction`; every other edge 0. Returns the number of
// edges reduced (0 when reduction <= 0 or nothing overflows).
inline long long virtualCapZone(const RoutingGrid &g, const Usage &u, int reduction, int radius, std::vector<int> &redH,
                         std::vector<int> &redV) {
  redH.assign(u.h.size(), 0);
  redV.assign(u.v.size(), 0);
  if (reduction <= 0) {
    return 0;
  }
  const std::vector<char> hot = tilesNearOverflow(g, u, radius);
  auto isHot = [&](int x, int y) { return hot[static_cast<size_t>(y) * g.nx + x] != 0; };
  long long n = 0;
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      if (isHot(x, y) || isHot(x + 1, y)) {
        redH[g.hIndex(x, y, 0)] = reduction;
        ++n;
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      if (isHot(x, y) || isHot(x, y + 1)) {
        redV[g.vIndex(x, y, 0)] = reduction;
        ++n;
      }
    }
  }
  return n;
}

// Part 140 (trace only): PD39ROUTE_REGION_DUMP=prefix writes, per region stage, prefix.<tag>.txt with each
// round's overflowed edges and every reroute's margin, box limit, work and halo (below). Never read by routing.
std::string gRegionDumpPrefix;

/// Spreads the halo, edgeHalo's search: gives edge i's neighbours without a distance theirs, and queues them; the edges form a w x h grid.
inline void spreadHalo(std::vector<int> &dist, std::vector<size_t> &q, size_t i, int w, int h) {
  const int x = static_cast<int>(i % w), y = static_cast<int>(i / w);
  const int nb[4][2] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};
  for (const auto &n : nb) {
    if (n[0] < 0 || n[0] >= w || n[1] < 0 || n[1] >= h) {
      continue;
    }
    const size_t j = static_cast<size_t>(n[1]) * w + n[0];
    if (dist[j] < 0) {
      dist[j] = dist[i] + 1;
      q.push_back(j);
    }
  }
}

/// edgeHalo for the edges of one direction, a w x h grid of them.
inline void haloOfDirection(const std::vector<int> &use, const std::vector<int> &cap, int unit, int w, int h, std::vector<int> &dist) {
  dist.assign(use.size(), -1);
  std::vector<size_t> q;
  q.reserve(use.size());
  for (size_t i = 0; i < use.size(); ++i) {
    if (use[i] + unit <= cap[i]) {
      dist[i] = 0;
      q.push_back(i);
    }
  }
  for (size_t head = 0; head < q.size(); ++head) {
    spreadHalo(dist, q, q[head], w, h);
  }
}

// Part 140: the halo -- for every 2D edge, the Manhattan distance (in edge steps over the same direction's
// edges, 4-neighbour) to the nearest edge of that direction with room for one more net of `unit`; 0 on an
// edge with room. A multi-source breadth-first search per direction, O(edges). -1 if no edge has room.
inline void edgeHalo(const RoutingGrid &g, const Usage &u, int unit, std::vector<int> &haloH, std::vector<int> &haloV) {
  haloOfDirection(u.h, u.capH, unit, std::max(g.nx - 1, 0), g.ny, haloH);
  haloOfDirection(u.v, u.capV, unit, g.nx, std::max(g.ny - 1, 0), haloV);
}

// Part 140: a net's halo now -- the largest halo over its 2D edges that are over capacity (0 if none).
inline int netHalo(const RoutingGrid &g, const Usage &u, const RoutedNet &rn, const std::vector<int> &haloH,
            const std::vector<int> &haloV) {
  int worst = 0;
  for (const ChargeRecord &c : rn.charges) {
    for (int t = c.a; t < c.b; ++t) {
      const size_t e = c.horizontal ? g.hIndex(t, c.cross, 0) : g.vIndex(c.cross, t, 0);
      const bool over = c.horizontal ? u.h[e] > u.capH[e] : u.v[e] > u.capV[e];
      if (over) {
        worst = std::max(worst, c.horizontal ? haloH[e] : haloV[e]);
      }
    }
  }
  return worst;
}

/// A net's box of tiles; empty when x1 < x0.
struct NetBox {
  int x0 = 0, y0 = 0, x1 = -1, y1 = -1; ///< its corners (x0, y0) and (x1, y1), both included
};

// Every tile a net's per-net stage reads or writes: its segments and pins,
// one GCell around them (via demand charges a via's neighbours), clamped.
inline NetBox netBoxOf(const RoutingGrid &g, const RoutedNet &rn) {
  NetBox b{std::numeric_limits<int>::max(), std::numeric_limits<int>::max(), std::numeric_limits<int>::min(),
           std::numeric_limits<int>::min()};
  auto add = [&](int x, int y) {
    b.x0 = std::min(b.x0, x);
    b.y0 = std::min(b.y0, y);
    b.x1 = std::max(b.x1, x);
    b.y1 = std::max(b.y1, y);
  };
  for (const Seg &sg : rn.segs) {
    add(sg.x1, sg.y1);
    add(sg.x2, sg.y2);
  }
  for (const Pin &p : rn.net->pins) {
    add(p.x, p.y);
  }
  if (b.x1 < b.x0) {
    return NetBox{0, 0, g.nx - 1, g.ny - 1}; // nothing to place: the whole grid, conservatively
  }
  return NetBox{std::max(0, b.x0 - 1), std::max(0, b.y0 - 1), std::min(g.nx - 1, b.x1 + 1),
                std::min(g.ny - 1, b.y1 + 1)};
}

/// Part 159: what one region round through runSlowBatched (PD39ROUTE_REGION_BATCH) did (its statistics).
struct RegionBatchStats {
  long long rerouted = 0, batches = 0, committed = 0, unchanged = 0, carried = 0; ///< nets rerouted; batches; reroutes committed; unchanged; carried to a later batch
  double searchS = 0, commitS = 0, syncS = 0, taskS = 0, longestS = 0; ///< Part 164 (trace): the phases' times in seconds: search, commit, sync, tasks, longest
  int threads = 0;                                                      ///< Part 165: the round's thread count
};

/// One region round's work, as the batched round and the replay take it (the job).
struct RegionRoundJob {
  const RoutingGrid &g;            ///< the grid
  std::vector<RoutedNet> &nets;    ///< all the nets
  const std::vector<size_t> &list; ///< the list of nets to reroute
  Usage &usage;                    ///< the live usage
  Prices &prices;                  ///< the prices
  const LayerPlan &lp;             ///< the 2D layer plan (lp)
  int margin;                      ///< the search margin
  const TileBox *box;              ///< the box the pieces must have wire in, or null
  bool pieces;                     ///< whether nets are rerouted piece by piece
  int round;                       ///< the round's number
};

/// How a round is cut into batches.
struct RegionBatching {
  int B;        ///< a batch's size (B)
  int spread;   ///< the side of the tiles a batch is spread over; 0: net order
  bool boxRule; ///< Part 160: whether conflicts are judged by the nets' boxes
};
RegionBatchStats regionBatchedRound(const RegionRoundJob &job, const RegionBatching &batching); // defined after runSlowBatched
// Part 157 (trace only): the A1 replay of one region round; defined after runSlowBatched.
void regionA1Replay(const RegionRoundJob &job);
