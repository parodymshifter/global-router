// pd39_core05.h -- part 5 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 5046-5880 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// pd13route: a stage's search margin in round k -- init + k * step, never
// above cap when cap > 0 (computed in 64 bits, so a long run cannot wrap).
inline int stageMargin(int init, int step, int k, int cap) {
  long long m = static_cast<long long>(init) + static_cast<long long>(step) * k;
  if (cap > 0 && m > cap) {
    m = cap;
  }
  return static_cast<int>(std::min<long long>(m, std::numeric_limits<int>::max()));
}

// pd13route: PD13ROUTE_REGION_BOX_CAP and PD13ROUTE_REFINE_BOX_CAP, integers
// >= 0 (0 = uncapped). Unset leaves a value as it is.
inline bool parseBoxCaps(const char *region, const char *refine, int &regionCap, int &refineCap, std::string &err) {
  return parseAtLeast(region, "PD13ROUTE_REGION_BOX_CAP", 0, regionCap, err) &&
         parseAtLeast(refine, "PD13ROUTE_REFINE_BOX_CAP", 0, refineCap, err);
}

/// What refinement did (its report).
struct RefineReport {
  long long before = 0, after = 0; ///< 2D overflow before and after
  int itersRun = 0; ///< iterations run (iters)
  bool plateaued = false; ///< pd12route: stopped by the plateau rule
  double seconds = 0;     ///< pd12route: wall time of the stage in seconds
  int lastMargin = 0;     ///< pd13route: the margin of the last round run
  long long annealWorse = 0, annealKept = 0; ///< Part 147: worse reroutes seen / kept by annealing
  long long shiftCandidates = 0, shiftShifted = 0, shiftWire = 0; ///< Part 152: the lateral-shift probe
  long long evictTried = 0, evictKept = 0, evictMoved = 0, evictWire = 0; ///< Part 191: eviction chains
  long long evictBefore = -1, evictAfter = -1; ///< overflow before and after the eviction chains (evict), or -1
  bool cancelled = false; ///< Part 168: stopped by a cancel flag
  bool lowStopped = false; ///< Part 168: stopped by PD39ROUTE_REFINE_STOP
  int lastGain = -1;       ///< Part 168 (trace): the last iteration that lowered the best (-1: none)
  int longestWait = 0;     ///< Part 168 (trace): the longest wait: the most iterations without gain that a later gain ended
};

// Part 168 (trace): how a refinement's gains were spread over its iterations.
inline std::string refineGains(const RefineReport &r) {
  return std::to_string(r.itersRun) + " iterations, last gain at " +
         (r.lastGain >= 0 ? "iteration " + std::to_string(r.lastGain) : std::string("none")) +
         ", longest wait before a gain " + std::to_string(r.longestWait) +
         (r.lowStopped ? ", PD39ROUTE_REFINE_STOP" : r.plateaued ? ", plateau stop" : "");
}

// pd12route: the plateau rule. bestAfter[k] is the best overflow after k
// rounds (bestAfter[0] = the stage's starting overflow). With window N > 0,
// the stage stops after round k >= N when the best has not fallen by at
// least max(1, gain * bestAfter[k - N]) over those N rounds -- and only
// while that best is still >= minOverflow. Window 0: never.
inline bool plateauReached(const std::vector<long long> &bestAfter, int window, double gain, long long minOverflow = 0) {
  if (window <= 0 || bestAfter.size() < static_cast<size_t>(window) + 1) {
    return false;
  }
  size_t k = bestAfter.size() - 1;
  long long then = bestAfter[k - window], now = bestAfter[k];
  if (now < minOverflow) {
    return false;
  }
  double need = std::max(1.0, gain * static_cast<double>(then));
  return static_cast<double>(then - now) < need;
}

// pd12route: PD12ROUTE_REGION_PLATEAU, PD12ROUTE_REFINE_PLATEAU (rounds,
// >= 0) and PD12ROUTE_PLATEAU_GAIN (percent, 0-100). Unset leaves a value
// as it is.
/// The plateau settings as given, each a text or null.
struct PlateauTexts {
  const char *region = nullptr;      ///< PD12ROUTE_REGION_PLATEAU, the region stage's window
  const char *refine = nullptr;      ///< PD12ROUTE_REFINE_PLATEAU, the refinement's window (refine)
  const char *gain = nullptr;        ///< PD12ROUTE_PLATEAU_GAIN, in percent
  const char *minOverflow = nullptr; ///< PD12ROUTE_PLATEAU_MIN, the smallest (min) overflow the stop acts at
};

inline bool parsePlateauSettings(const PlateauTexts &text, int &regionWindow, int &refineWindow, double &gainFrac,
                                 long long &minOut, std::string &err) {
  const char *const gain = text.gain, *const minOverflow = text.minOverflow;
  if (!parseAtLeast(text.region, "PD12ROUTE_REGION_PLATEAU", 0, regionWindow, err) ||
      !parseAtLeast(text.refine, "PD12ROUTE_REFINE_PLATEAU", 0, refineWindow, err)) {
    return false;
  }
  if (gain) {
    char *end = nullptr;
    double x = std::strtod(gain, &end);
    if (end == gain || *end != '\0' || !(x >= 0.0 && x <= 100.0)) {
      err = std::string("PD12ROUTE_PLATEAU_GAIN must be a percentage in [0, 100] (got '") + gain + "')";
      return false;
    }
    gainFrac = x / 100.0;
  }
  if (minOverflow) {
    char *end = nullptr;
    long long x = std::strtoll(minOverflow, &end, 10);
    if (end == minOverflow || *end != '\0' || x < 0) {
      err = std::string("PD12ROUTE_PLATEAU_MIN must be an integer >= 0 (got '") + minOverflow + "')";
      return false;
    }
    minOut = x;
  }
  return true;
}

// NTHU's refinement, on whole nets (this project's MSMV reroutes a net, not
// a 2-pin piece): each iteration, every non-giant net whose route crosses
// an overflowed edge -- most overflow first, then largest bounding box --
// is ripped up and regrown by MSMV under refineCost (fewest full edges;
// length only breaks ties), with a search-box margin of boxInit + it *
// boxInc. kKeep keeps every reroute (NTHU); kRevert undoes one whose local
// overflow got worse. The best whole-grid state seen is what `nets` ends
// holding.
// pd6route's own mechanism: 2-pin-piece reroutes (defined after the tree
// helpers it needs, buildNetTree/splitToUnitEdges; see its definition).
struct TileBox;
/// The piece reroutes' tallies (stats) for one net.
struct PieceStats {
  bool ok = true; ///< ok; false: the net's wiring is not a tree -- caller falls back to a whole-net reroute
  int pieces = 0, reverted = 0; ///< pieces rerouted, and of them reverted
  int patterned = 0; ///< pd10route: pieces rerouted by an L/Z shape, no maze search
};

// Part 235 (idea #11, trace only): PD39ROUTE_DETOUR_PROBE=N. For 1 in N of the piece reroutes that reach the maze
// search (no L/Z fits), chosen by a hash of the piece's ends, the probe prices every one-detour route between the
// piece's two ends -- an L from end A to a detour tile d, then an L from d to end B, d anywhere in the ends' bounding
// box grown by the search margin -- on the same costs the maze search saw, under pattern-first's rules (every tile
// edge has room for the net; no tile but the two ends already on the net's tree; the path visits no tile twice), and
// compares the cheapest with the maze's route. Z legs are not tried. Nothing it computes reaches the route.
int gDetourProbe = 0;
/// The detour probe's tallies (stats).
struct DetourProbeStats {
  std::atomic<long long> sampled{0}, fit{0}, tie{0}, cheaper{0}, within1{0}, within5{0}, mazeFits{0}, cells{0}; ///< pieces sampled; with a detour that fits; no dearer than the maze's (tie); cheaper; within 1% and 5%; maze routes that fit; cells priced
  std::atomic<long long> mazeNs{0}, probeNs{0}; ///< time in the maze searches and in the probe, in ns
};
DetourProbeStats gDetourStats;
inline bool detourProbeSample(long long endA, long long endB) {
  if (gDetourProbe <= 0) {
    return false;
  }
  unsigned long long h = static_cast<unsigned long long>(endA) * 0x9E3779B97F4A7C15ULL ^
                         (static_cast<unsigned long long>(endB) + 0x632BE59BD9B4E019ULL);
  h ^= h >> 31;
  h *= 0xBF58476D1CE4E5B9ULL;
  h ^= h >> 29;
  return h % static_cast<unsigned long long>(gDetourProbe) == 0;
}
/// mazeEdges: the maze route's unit tile edges as (horizontal, x, y), (x,y)-(x+1,y) or (x,y)-(x,y+1).
struct DetourProbeCand {
  double cost; ///< its cost
  int dx, dy; ///< the detour tile, (dx, dy)
  bool h1, h2; ///< whether the first and the second L start horizontally (h1, h2)
  /// Orders candidates by cost.
  bool operator<(const DetourProbeCand &o) const { return cost < o.cost; }
};

/// A net's tiles as sorted keys.
struct TileList {
  std::vector<long long> keys; ///< the tiles' keys, sorted
  /// The count of tile t: 1 when it is in the list, else 0.
  size_t count(long long t) const { return std::binary_search(keys.begin(), keys.end(), t) ? 1 : 0; }
};

#include "pd39_detour_probe.h"

inline void reportDetourProbe(std::ostream &os) {
  const DetourProbeStats &st = gDetourStats;
  auto pct = [&](long long v) { return st.sampled ? 100.0 * static_cast<double>(v) / static_cast<double>(st.sampled) : 0.0; };
  os << std::fixed << std::setprecision(1) << "detour probe: 1 in " << gDetourProbe << ", " << st.sampled.load()
     << " maze piece reroutes sampled; a one-detour route fits " << pct(st.fit) << "%, as cheap as the maze's "
     << pct(st.tie) << "% (cheaper " << pct(st.cheaper) << "%), within 1% " << pct(st.within1) << "%, within 5% "
     << pct(st.within5) << "%; the maze's own route fits " << pct(st.mazeFits) << "%; maze "
     << std::setprecision(3) << 1e-9 * static_cast<double>(st.mazeNs.load()) << " s, probe "
     << 1e-9 * static_cast<double>(st.probeNs.load()) << " s, " << st.cells.load() << " box tiles\n"
     << std::defaultfloat;
}

// pd10route: PD10ROUTE_PATTERN_FIRST (set once in main()).
bool patternFirst = false;
std::atomic<long long> patternedTotal{0}, piecesTotal{0}; // run-wide totals of patterned pieces and all pieces (pd38route: atomic)

/// The routing state a reroute works on (its context).
struct RouteContext {
  const RoutingGrid &g;  ///< the grid
  Usage &usage;          ///< the usage
  Prices &prices;        ///< the prices
  const LayerPlan &lp;   ///< the layer plan (lp)
  SearchRegion &region;  ///< the search's scratch region
};
PieceStats rerouteNetPieces(const RouteContext &c, RoutedNet &rn, int margin, AcceptMode accept, const TileBox *box);

/// Part 152: lateral shifts ("make room", Part 151's option 1). For each legal net (none of its edges over
/// capacity), in net order: if a straight piece of its tree -- a maximal run of unit edges in one row (column)
/// between key tiles (pins, or tiles of degree other than 2) -- uses a target edge (one with no room for one more
/// net, lying within `radius` parallel rows (columns) of an over-capacity edge, or over capacity itself), try
/// replacing the piece by a U of the same two ends shifted s = 1, -1, 2, -2, ... k rows (columns) over. The first
/// U whose every edge has room for this net and whose tiles, other than the two ends, are not already on the net
/// is kept: the net stays a connected tree, no edge goes over capacity (every new edge had room; the old ones only
/// lose usage), and the net's wire grows by 2|s|. At most one shift per net. Overflow is unchanged by the pass
/// itself; it frees tracks next to the overflow for refinement to use.
struct ShiftOutcome {
  long long candidates = 0, shifted = 0, wireAdded = 0; ///< candidates looked at, nets shifted, wire added
};

/// A unit edge (UE) among a shift's legal pieces.
struct ShiftLegalPiecesUE {
  bool h; ///< h: whether it is horizontal
  int x, y; ///< its left (lower) tile, x and y
};

/// Marks horizontal edge (x, y) and those up to R rows above and below it.
inline void markRowsNear(const RoutingGrid &g, int x, int y, int R, std::vector<char> &nearH) {
  for (int r = std::max(0, y - R); r <= std::min(g.ny - 1, y + R); ++r) {
    nearH[g.hIndex(x, r, 0)] = 1;
  }
}

/// Marks vertical edge (x, y) and those up to R columns to its left and right.
inline void markColumnsNear(const RoutingGrid &g, int x, int y, int R, std::vector<char> &nearV) {
  for (int c = std::max(0, x - R); c <= std::min(g.nx - 1, x + R); ++c) {
    nearV[g.vIndex(c, y, 0)] = 1;
  }
}

/// shiftLegalPieces: marks every edge within R parallel rows (columns) of an edge over capacity.
inline void markNearOverflow(const RoutingGrid &g, const Usage &usage, int R, std::vector<char> &nearH, std::vector<char> &nearV) {
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      const size_t e = g.hIndex(x, y, 0);
      if (usage.h[e] > usage.capH[e]) {
        markRowsNear(g, x, y, R, nearH);
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      const size_t e = g.vIndex(x, y, 0);
      if (usage.v[e] > usage.capV[e]) {
        markColumnsNear(g, x, y, R, nearV);
      }
    }
  }
}

#include "pd39_shift.h"

/// Part 191: blocker eviction chains ("make room", Part 151's option 2). Lateral shifts (Part 152) could move 2 of
/// ~1500 legal nets: the parallel rows beside a hotspot are full along the whole run. A chain sends the blockers
/// further away. For an overflowed net N (most overflow first, then smallest box):
///   1. its wanted route: N rerouted against a copy of the usage in which every legal edge (at or under capacity
///      with N on the grid) has room for N -- as if the legal nets on it could move -- while the edges already over
///      capacity keep their demand (refinement's cost: a full edge costs 1, any other kRefineEps);
///   2. N's wanted route is committed to the real usage, pushing the edges it takes from legal nets over capacity;
///   3. the nets on the edges it pushed over capacity -- edges that were full but legal before ("blockers",
///      longest box first, at most `blockers` of them) -- are rerouted one by one under refinement's own cost, each
///      while it still has an edge over capacity, and each kept only if the overflow over its old and new edges does
///      not rise (refinement's revert rule);
///   4. the chain is kept only if the design's total 2D overflow fell; otherwise N and every blocker are put back
///      exactly (supervised, CLAUDE.md: a new move class is accepted per move, never as a batch).
/// At most `nets` candidates per pass; each search uses box margin `margin`. Deterministic (one thread, fixed order).
struct EvictOutcome {
  long long tried = 0, kept = 0, blockersTried = 0, blockersMoved = 0, wireAdded = 0; ///< chains tried and kept, blockers tried and moved, wire added
  long long before = 0, after = 0; ///< overflow before and after
  /// diagnostics (trace): chains whose wanted route needed no one to move; blocker reroutes kept inside chains that
  /// were then undone; failed chains whose blockers all left the wanted route's edges (the total still did not fall)
  long long noBlockers = 0, movedInFailed = 0, clearedButFailed = 0;
};

/// A net's saved route, to undo an eviction chain.
struct EvictChainsSaved {
  int id; ///< the net's id
  std::vector<ChargeRecord> charges; ///< its charges
  std::vector<Seg> segs; ///< the segments (segs) of the net
};
