// pd39_core01.h -- part 1 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 1426-2466 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

using gr_io::Design;
using gr_io::fail;
using gr_io::Net;
using gr_io::Pin;
using gr_io::readGr;
using gr_io::RoutingGrid;

constexpr size_t kGiantNetPins = 1000;
constexpr double kForbiddenPrice = 1e9;

// ---------------------------------------------------------------------------
// Shared: prices, usage, layer plan, cost curve -- identical to nproute's
// and mroute's (which are identical to each other; mroute inherited this
// from nproute unchanged).
// ---------------------------------------------------------------------------

/// `histH`/`histV` are the new permanent term this file adds on top of
/// hroute's `h`/`v` (lambda, the reactive current-round price): initialized
/// to 1.0 (a no-op multiplier) and only ever grown by `updateHistory`, never
/// read or written by the per-net-commit code path lambda uses. Keeping them
/// in the same struct rather than a parallel one is deliberate -- every call
/// site that prices an edge (bestHLayer, bestVLayer, boundedDijkstra) needs
/// both terms together, and threading two structs through the same call
/// chains that already thread one is a needless chance to pass the wrong
/// pair.
/// `streakH`/`streakV` count consecutive round-boundary over-capacity
/// observations per edge -- reset to 0 the instant an edge reads clear,
/// incremented (never decremented, unlike history itself which never
/// decreases even across a clear round) whenever it's still over. Added to
/// support VROUTE_HIST_STREAK, which gates history growth behind N
/// consecutive over-capacity rounds instead of every single one -- see the
/// file header's "Growth trigger" section for why this was worth trying:
/// the default (N=1) reproduces every prior call site's behavior exactly.
/// A single history-growth operation applied to one edge on one round,
/// recorded so it can be undone exactly (not just decayed approximately) on
/// a later clean round. `multiplicative` distinguishes an additive delta
/// (undo: subtract) from a multiplicative factor (undo: divide) -- kroute's
/// three inherited growth modes (add/mult/ratio) map onto exactly these two
/// undo operations, so one struct covers all of them.
struct HistOp {
  double amountOrFactor; ///< the amount added, or the factor multiplied by
  bool multiplicative; ///< whether the operation is multiplicative (undone by a division) or additive
};

/// pd35route (memory): the LIFO history stacks, kept only for the edges or
/// via sites that have one -- a std::vector per element cost 24 bytes on
/// every one of tens of millions, used by the few that ever overflow
/// (bsg_chip_rank: 2.2 GB of empty vectors; Part 107). Same pushes, pops and
/// sizes, so the same history arithmetic.
struct OpStacks {
  std::unordered_map<size_t, std::vector<HistOp>> m; ///< m: element -> its stack of operations; no entry when it has none
  /// Pushes one operation on an element's stack.
  void push(size_t i, HistOp op) { m[i].push_back(op); }
  /// Whether an element's stack is empty.
  bool empty(size_t i) const {
    if (m.empty()) {
      return true;
    }
    auto it = m.find(i);
    return it == m.end() || it->second.empty();
  }
  /// The size of an element's stack.
  size_t size(size_t i) const {
    if (m.empty()) {
      return 0;
    }
    auto it = m.find(i);
    return it == m.end() ? 0 : it->second.size();
  }
  /// Pops the last operation off an element's stack; the stack must not be empty.
  HistOp pop(size_t i) {
    auto it = m.find(i);
    HistOp op = it->second.back();
    it->second.pop_back();
    if (it->second.empty()) {
      m.erase(it);
    }
    return op;
  }
};


// ---------------------------------------------------------------------------
// This file's own new mechanism: collapse the 3D grid to a single 2D plane
// with summed cross-layer capacity, per HISTORY_COST_SWEEP.md Part 9 and
// the ISPD-competitive routers' own architecture (FastRoute, NTHU-Route
// 2.0, NCTU-GR 2.0: "compress the grid graph to an overflow-free 2D
// solution, then assign layers"). `h2dCount`/`v2dCount` size the 2D edge
// arrays; `computeCapH2d`/`computeCapV2d` sum every real layer's capacity
// at a given (x,y) into that one 2D slot. A subtle but load-bearing
// identity used throughout the rest of this file: `g.hIndex(x, y, 0)`
// (layer 0's own 3D index formula, `(0*ny+y)*(nx-1)+x`) already reduces to
// exactly `y*(nx-1)+x` -- the correct 2D index -- so every existing
// `g.hIndex(x, y, l)`/`g.vIndex(x, y, l)` call site in the code inherited
// from vroute works unmodified as long as `l` is always 0, which this
// file's own edits (LayerPlan, boundedDijkstra, multiSourceDijkstra)
// guarantee. No separate 2D index function is introduced; reusing layer
// 0's own formula avoids a second parallel indexing scheme to keep in
// sync with the first.
// ---------------------------------------------------------------------------

inline size_t h2dCount(const RoutingGrid &g) {
  return static_cast<size_t>(g.ny) * static_cast<size_t>(std::max(g.nx - 1, 0));
}
inline size_t v2dCount(const RoutingGrid &g) {
  return static_cast<size_t>(std::max(g.ny - 1, 0)) * static_cast<size_t>(g.nx);
}
inline std::vector<int> computeCapH2d(const RoutingGrid &g) {
  std::vector<int> cap(h2dCount(g), 0);
  for (int l = 0; l < g.nLayers; ++l) {
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x + 1 < g.nx; ++x) {
        cap[g.hIndex(x, y, 0)] += std::max(0, g.hcap[g.hIndex(x, y, l)]);
      }
    }
  }
  return cap;
}
inline std::vector<int> computeCapV2d(const RoutingGrid &g) {
  std::vector<int> cap(v2dCount(g), 0);
  for (int l = 0; l < g.nLayers; ++l) {
    for (int y = 0; y + 1 < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        cap[g.vIndex(x, y, 0)] += std::max(0, g.vcap[g.vIndex(x, y, l)]);
      }
    }
  }
  return cap;
}

/// The 2D usage: what the routes take of every edge, beside the edges' capacities.
struct Usage {
  std::vector<int> h, v; ///< h and v: use per horizontal and per vertical 2D edge
  /// This file's own new mechanism: 2D-collapsed capacity (capH, capV), computed once
  /// per Usage construction and carried alongside live usage so every
  /// function that already threads a `Usage` reference (negotiateWire,
  /// updateHistory, totalOverflow, netOverflowed, overflowOverUnion) has
  /// capacity available without a second grid-like parameter.
  std::vector<int> capH, capV;
  /// The usage of an empty grid.
  explicit Usage(const RoutingGrid &g)
      : h(h2dCount(g), 0), v(v2dCount(g), 0), capH(computeCapH2d(g)), capV(computeCapV2d(g)) {}
};

/// This file's own mechanism: which pricing model every 2D wire-edge cost
/// reads (see the file header). kLambda is the inherited nv11route model,
/// byte for byte; kPresentDemand is NTHU-Route 2.0's.
enum class CostModel { kLambda, kPresentDemand, kRefine };

/// The 2D cost model and its settings.
struct CostSettings {
  CostModel model = CostModel::kLambda; ///< model used: route()'s default; main() defaults to pd
  double wlFloor = 0.0;                 ///< PD1ROUTE_WL_FLOOR: WL term = max(factor, floor)
};

// NTHU-Route 2.0's per-iteration wirelength weight (Construct_2d_tree.cpp):
// 1 - exp(-5 exp(-0.1 iter)). ~0.989 at iter 1, ~0.49 at 20, ~0.033 at 50.
// pd39route: exp, log and pow from IEEE basic operations only (+ - * /,
// floor, frexp, ldexp -- each exactly specified by IEEE 754 / C), so every
// platform computes the same bits. Accuracy: within a few units in the last
// place of a good libm (self-tested).
// Runs a cleanup function from a destructor. An exception leaving a destructor ends the program, so catch it and say so on stderr
// (never silently): what was being written, and why. Used by the three trace writers that flush as a scope ends (R4, 2026-12-17).
// Returns whether the flush completed. `warn` false is for the self-test: the warning's text names the exception, which differs between
// the Linux and macOS standard libraries, and CI compares the self-test's output across the two.
static inline bool guardedFlush(const std::function<void()> &f, const char *what, bool warn = true) noexcept {
  try {
    f();
    return true;
  } catch (const std::exception &e) {
    if (warn) {
      std::fprintf(stderr, "warning: could not write %s: %s\n", what, e.what());
    }
  } catch (...) {
    if (warn) {
      std::fprintf(stderr, "warning: could not write %s\n", what);
    }
  }
  return false;
}

namespace detmath {
inline double exp(double x) {
  if (std::isnan(x)) {
    return x;
  }
  if (x > 709.782712893384) {
    return std::numeric_limits<double>::infinity();
  }
  if (x < -745.1332191019412) {
    return 0.0;
  }
  const double ln2hi = 6.93147180369123816490e-01, ln2lo = 1.90821492927058770002e-10;
  double kd = std::floor(x * 1.44269504088896338700e+00 + 0.5);
  double r = (x - kd * ln2hi) - kd * ln2lo; // |r| <= ~0.347; kd * ln2hi is exact
  double p = 1.0 / 6227020800.0;            // Taylor series to r^13, Horner's rule
  const double coef[] = {1.0 / 479001600.0, 1.0 / 39916800.0, 1.0 / 3628800.0, 1.0 / 362880.0, 1.0 / 40320.0,
                         1.0 / 5040.0,      1.0 / 720.0,      1.0 / 120.0,      1.0 / 24.0,      1.0 / 6.0,
                         0.5,               1.0,              1.0};
  for (double c : coef) {
    p = p * r + c;
  }
  return std::ldexp(p, static_cast<int>(kd));
}
inline double log(double x) {
  if (x != x || x < 0.0) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  if (x == 0.0) {
    return -std::numeric_limits<double>::infinity();
  }
  if (x == std::numeric_limits<double>::infinity()) {
    return x;
  }
  int e = 0;
  double m = std::frexp(x, &e); // x = m * 2^e, m in [0.5, 1)
  if (m < 0.70710678118654752440) {
    m *= 2.0;
    --e;
  }
  double s = (m - 1.0) / (m + 1.0), s2 = s * s, sum = 0.0; // |s| <= 0.1716
  for (int k = 23; k >= 3; k -= 2) {                       // log m = 2 atanh(s) = 2 (s + s^3/3 + ... + s^23/23)
    sum = (sum + 1.0 / k) * s2;
  }
  double lm = 2.0 * s + 2.0 * s * sum;
  return static_cast<double>(e) * 1.90821492927058770002e-10 + lm + static_cast<double>(e) * 6.93147180369123816490e-01;
}
inline double pow(double x, double y) {
  if (y == std::floor(y) && std::fabs(y) <= 64.0) { // integer powers by squaring
    long long n = static_cast<long long>(std::fabs(y));
    double r = 1.0, b = x;
    while (n) {
      if (n & 1) {
        r *= b;
      }
      b *= b;
      n >>= 1;
    }
    return y < 0 ? 1.0 / r : r;
  }
  if (x == 0.0) {
    return y > 0 ? 0.0 : std::numeric_limits<double>::infinity();
  }
  return exp(y * log(x));
}
} // namespace detmath

/// The present-demand price's factor at round iter: rises from 0 towards 1.
/// The present-demand price's factor at an iteration (iter): falls from 0.993 at 0 towards 0.
inline double pdFactorForIter(int iter) { return 1.0 - detmath::exp(-5.0 * detmath::exp(-0.1 * iter)); }

/// The prices of the 2D edges: what a search pays for congestion.
struct Prices {
  std::vector<double> h, v; ///< h and v: price per horizontal and per vertical 2D edge
  std::vector<double> histH, histV; ///< hist: the history term per edge, horizontal and vertical
  std::vector<int> streakH, streakV; ///< streak: over-capacity rounds in a row, per edge
  // Per-edge LIFO stack of every still-"active" growth operation -- see
  // this file's header for why a stack (not just a running total) is
  // required: VROUTE_HIST_RELAX pops and undoes exactly one entry, in
  // reverse order, on each clean round, so an edge dirty for N rounds
  // needs exactly N consecutive clean rounds to fully return to baseline.
  // Empty for almost every edge (only edges that have ever gone over
  // capacity accumulate entries), so the memory cost is proportional to
  // actual congestion, not grid size.
  OpStacks histOpsH, histOpsV; ///< pd35route: the history's growth steps (ops), sparse (see OpStacks)
  /// The starting prices: 1 on every edge, no history.
  explicit Prices(const RoutingGrid &g)
      : h(h2dCount(g), 1.0), v(v2dCount(g), 1.0), histH(h2dCount(g), 1.0), histV(v2dCount(g), 1.0),
        streakH(h2dCount(g), 0), streakV(v2dCount(g), 0) {}

  /// This file's own mechanism: the cost model and the present-demand pricing state. Unused (and
  /// left empty) under kLambda. `live` points at route()'s one Usage object,
  /// so every cost read sees demand as of this instant -- a net ripped off
  /// an edge makes it cheaper at once, no price to decay. pdHist counts the
  /// round boundaries at which the edge was overflowed, starting at 1
  /// (NTHU's Edge_2d::history). Invariant: pdHist <= pdIter, because each
  /// round boundary raises pdHist by at most 1 and pdIter by exactly 1 --
  /// it is what keeps pdShrink above 1/3 (see presentDemandCost).
  CostModel model = CostModel::kLambda;
  const Usage *live = nullptr; ///< the live usage the costs read, or null under kLambda
  std::vector<int> pdHistH, pdHistV; ///< pd hist: rounds each edge was overflowed at, from 1
  int pdIter = 1; ///< pd iter: the round, from 1
  double pdFactor = pdFactorForIter(1); ///< pd factor: the round's weight of the wirelength term, falling towards 0
  double pdWlFloor = 0.0; ///< pd wl floor: the least wirelength cost of an edge
  /// Self-test hook only: >= 0 replaces heuristicScale()'s answer, so a
  /// test can show what an inadmissible (unscaled) heuristic does.
  double heuristicScaleOverride = -1.0;
  /// pd22route: virtual capacity. When set (the region stage only), the
  /// present-demand cost prices edge e against virtualCap(cap, red[e]).
  const std::vector<int> *vredH = nullptr, *vredV = nullptr;
  /// pd39route (Part 135): the region stage's Lagrangian multipliers lagH and lagV (PD39ROUTE_REGION_LAGRANGE), one per
  /// 2D edge, added as lambda x demand to the present-demand cost; null = none (the cost unchanged).
  const std::vector<double> *lagH = nullptr, *lagV = nullptr;
  /// Part 144: the region stage's route-change (increment) damping, incH and incV, (PD39ROUTE_REGION_DAMP). While a net is rerouted, an
  /// edge whose stamp equals incStamp is on the net's previous route, and the congestion part of its cost (all
  /// but the WL term, which floors the heuristic) is multiplied by 1 - incBeta. Null = off.
  const std::vector<uint32_t> *incH = nullptr, *incV = nullptr;
  uint32_t incStamp = 0; ///< inc stamp: the stamp that marks the previous route of the net being rerouted
  double incBeta = 0; ///< inc beta: the share of the congestion cost taken off its previous route
  /// Part 179: the region stage's over-capacity cost (PD39ROUTE_REGION_OVER, portfolio key over=). >= 0: the demand
  /// the present-demand cost reads is capped at capacity + floor(overSlack x capacity) (see overClampDemand); < 0 = off.
  double overSlack = -1;
  /// Part 321: what the present-demand price rises by on an edge the net would overfill (PD39ROUTE_SLOW_PROBE jump:X); 0 = off.
  double capJump = 0;
};

// `threshold` is a parameter, not a fixed static lookup, specifically so
// the cleanup pass can price nets against a more relaxed curve than normal
// routing uses -- matching nproute.cpp's actual current architecture
// (which grew this parameter to support round-scheduling experiments that
// didn't pan out, but the parameter itself is exactly what a relaxed
// cleanup pass needs).
// Defaults changed from nv3route's 2.5/0.2 to 1.5/0.05 -- this file's own
// joint-mechanism result (header below): retuning these two coefficients
// on top of nv3route's already-committed giant-fast-tier mechanism, not
// merely reproducing nv2route's Part 33 coefficient sweep (which never
// coexisted with the giant-fast-tier win and reversed to net-zero at the
// real round budget). Both values are still overridable via VROUTE_POWER/
// VROUTE_THRESHOLD for further tuning; VROUTE_POWER=2.5 VROUTE_THRESHOLD=0.2
// reproduces nv3route's own exact curve.
inline double priceExponentTerm(double usage, double cap, double threshold) {
  static const double power = [] {
    const char *p = settings::get("VROUTE_POWER");
    return p ? settings::realValue("VROUTE_POWER", p) : 1.5;
  }();
  if (threshold >= 1.0) {
    return std::max(0.0, usage / cap - 1.0);
  }
  double ratio = usage / cap;
  double r = std::max(0.0, (ratio - threshold) / (1.0 - threshold));
  return detmath::pow(r, power);
}

inline double defaultThreshold() {
  static const double threshold = [] {
    const char *t = settings::get("VROUTE_THRESHOLD");
    return t ? settings::realValue("VROUTE_THRESHOLD", t) : 0.05;
  }();
  return threshold;
}

// `hist` multiplies the whole present-congestion cost (base wirelength
// included), not just the lambda*amount term -- see the file header for
// why: an edge with a permanent history penalty needs to look expensive
// to pass through at all, not merely more expensive to add usage to,
// otherwise a net with slack elsewhere still has no reason to avoid a
// zero-marginal-cost pass through a historically bad edge. `hist` is 1.0
// (a no-op) for every edge that has never sat over capacity at a round
// boundary, so this is exactly hroute's edgeCost when history is unused.
inline double edgeCost(double lambda, double hist, int amount) { return hist * (1.0 + lambda * amount); }

// This file's own mechanism: NTHU-Route 2.0's edge cost
// (Congestion.cpp, pre_evaluate_congestion_cost_all, HISTORY_COST branch):
//   cong = (demand + inc) / (cap * (1 - (hist - 1) / (iter * (1.5 + 3 factor))))
//   cost = WL + hist * cong^5
// `inc` is one more net: `amount` (width + spacing) in this project's raw
// capacity units, where NTHU counts nets against cap/2 tracks -- the same
// ratio. The shrink term is NTHU's overflow prediction: an edge overflowed
// for many iterations looks fuller than it is. With pdHist <= pdIter (see
// Prices) the shrink is > 1 - 1/1.5 = 1/3, so kPdMinShrink never binds in a
// real run; it is there so a broken invariant degrades to a large finite
// cost instead of a division by zero or a negative "congestion". Zero or
// negative capacity (a .gr reduced-capacity adjustment) -> kForbiddenPrice,
// the same deterrent negotiateWire gives such an edge.
constexpr double kPdMinShrink = 1.0 / 3.0;

inline double pdShrink(int hist, int iter, double factor) {
  double s = 1.0 - static_cast<double>(hist - 1) /
                       (static_cast<double>(std::max(1, iter)) * (1.5 + 3.0 * factor));
  return std::max(kPdMinShrink, s);
}

inline double presentDemandCost(long long demand, int cap, int amount, int hist, int iter, double factor,
                         double wl) {
  if (cap <= 0) {
    return kForbiddenPrice;
  }
  double cong = static_cast<double>(demand + amount) /
                (static_cast<double>(cap) * pdShrink(hist, iter, factor));
  // pd2route: cong^5 by multiplication. pd1route called std::pow here, in
  // every edge relaxation; its screens ran 3.2-3.8x slower than lambda
  // pricing (HISTORY_COST_SWEEP.md Part 59). Agrees with std::pow to a few
  // ulps (testPdCongPowerByMultiplicationMatchesPow), so pd results differ
  // from pd1route's only in the last bits.
  double c2 = cong * cong;
  return std::min(kForbiddenPrice, wl + hist * (c2 * c2 * cong));
}

// The WL term: NTHU sets WL_Cost = factor each iteration. PD1ROUTE_WL_FLOOR
// (default 0 = NTHU exactly) keeps it from decaying below a floor.
inline double pdWl(const Prices &pr) { return std::max(pr.pdFactor, pr.pdWlFloor); }

// The single seam every 2D wire-edge cost goes through (fast-tier layer
// choice, both slow-tier searches).
// pd4route: NTHU-Route 2.0's refinement cost (Congestion.cpp, the
// MADEOF_COST branch; Post_processing.cpp): an edge that is already full --
// one more net would overflow it -- costs 1, any other edge costs nothing.
// Here "nothing" is kRefineEps, a length tie-break (NTHU breaks ties by
// full-edge distance, then bends) small enough that no path inside any
// search box can trade a full edge for length: 1e-5 * (324 * 324 tiles) ~ 1.
// Zero or negative capacity counts as full.
constexpr double kRefineEps = 1e-5;
inline double refineCost(long long demand, int cap, int amount) {
  return (cap <= 0 || demand + amount > cap) ? 1.0 : kRefineEps;
}

// pd22route: the capacity the present-demand cost prices against when
// virtual capacity is on: `red` capacity units less, but never below half
// the real capacity (rounded up), so a reduced edge is dearer, never
// forbidden. Zero or negative capacity is returned unchanged (it stays
// kForbiddenPrice in presentDemandCost).
inline int virtualCap(int cap, int red) {
  if (cap <= 0 || red <= 0) {
    return cap;
  }
  return std::max(cap - red, (cap + 1) / 2);
}

// Part 179 (BEST_RESULTS_PLAN.md B1): the over-capacity cost. The ISPD 2008 score charges every unit beyond
// capacity the same, wherever it lands, but cong^5 charges an edge 50 units over far more than a just-full one,
// so the present-demand cost pushes nets off edges that stay over capacity whatever happens (newblue3: >= 26264 of
// its overflow is forced, Part 91) onto detours that overflow other edges. With slack s >= 0 the cost reads demand
// capped at capacity + floor(s x capacity): at s = 0 one more net on any full or over-full edge costs what it
// costs on a just-full one -- one more unit of overflow, as the score sees it; larger s keeps cong^5's gradient up
// to that much excess. The history term still multiplies it, so an edge over capacity round after round stays
// dear. `cap` is the real capacity (overflow is scored against it); s < 0 or cap <= 0 leaves demand unchanged.
inline long long overClampDemand(long long demand, int cap, double slack) {
  if (slack < 0 || cap <= 0) {
    return demand;
  }
  const long long lim = static_cast<long long>(cap) + static_cast<long long>(std::floor(slack * cap));
  return std::min(demand, lim);
}

/// pd34route: the score-aware 2D cost (see the file header).
struct Score2D {
  bool on = false; ///< whether the score-aware 2D cost is on
  bool hist = true; ///< whether the history (hist) grows under it
  double w = 5;                     ///< mean overflow weight of the routing layers
  std::vector<double> wlH, wlV;     ///< wl: the wirelength cost, unitLength x pitch, per 2D edge
  std::vector<double> capH, capV;   ///< cap: summed real capacity (tracks)
  std::vector<int> nH, nV;          ///< number (nH, nV) of routable layers (capacity > 0.001)
  double minWl = 1;                 ///< min wl: the least wirelength cost, the A* scale
};
Score2D gScore2D;

inline double score2dMarginal(double C, int n, double w, long long D, int amount) {
  if (n <= 0) {
    // every layer blocked: the evaluator's zero-capacity loss, exp(0.75 x 2d)
    double a = detmath::exp(std::min(700.0, 0.75 * static_cast<double>(D + amount)));
    double b = D > 0 ? detmath::exp(std::min(700.0, 0.75 * static_cast<double>(D))) : 0.0;
    return std::min(kForbiddenPrice, w * (a - b));
  }
  double before = 0.5 * (static_cast<double>(D) / 2.0 - C) / n;
  double after = 0.5 * (static_cast<double>(D + amount) / 2.0 - C) / n;
  return std::min(kForbiddenPrice, n * w * (detmath::exp(std::min(700.0, after)) - detmath::exp(std::min(700.0, before))));
}

inline double score2dCost(double wl, double C, int n, double w, long long D, int amount, int hist) {
  return std::min(kForbiddenPrice, wl + (gScore2D.hist ? hist : 1) * score2dMarginal(C, n, w, D, amount));
}

// Part 210: PD39ROUTE_PRICE_SEED=<file>[,scale] -- fixed per-edge prices added to the present-demand cost from the
// start of the run (every stage that prices wire by present demand: the slow tier, the region stage, the fallback's
// stages), as scale x price x amount, the way the region stage's Lagrangian multipliers are (Part 135). The file
// comes from gr/hotspot_cg.py --prices-out: the edge prices at which the hotspot program's best mix clears the
// window (its duals) -- the router is sent back to route the whole design again under the prices a solved window
// says it needs, rather than repairing a finished route. One line per 2D edge: "H x y price" (the edge from tile
// (x, y) to (x + 1, y)) or "V x y price" ((x, y) to (x, y + 1)); '#' lines are comments; an edge not listed has 0.
// Prices are >= 0, so the A* heuristic and the two-ended search's potentials stay admissible and consistent.
std::vector<float> gSeedH, gSeedV; // price seed per 2D edge, horizontal and vertical; empty: off
// Part 210: PD39ROUTE_REGION_ROUND0=over -- the region stage's round 0 reroutes only the nets on over-capacity edges, as
// every later round does, instead of every net with wire in the box (all, the default). For a start that is already
// a negotiated answer (PD3ROUTE_LA_FROM: the hotspot program's rounded mix), so the stage rounds it rather than
// ripping it up: round 0's blanket reroute took newblue1's 22 to 5388 (2026-11-15).
bool gRegionRound0Over = false;
double gSeedScale = 1.0;
/// One line of a price seed's file: a 2D edge and its price.
struct SeedLine {
  bool horizontal = false; ///< whether the edge is horizontal
  int x = 0, y = 0;        ///< its lower-left tile (x, y)
  float price = 0;         ///< its price
};

/// Reads (parses) a seed line, 'H|V <x> <y> <price in [0, 1e6]>', on the grid; false on any other text.
inline bool parseSeedLine(const std::string &line, const RoutingGrid &g, SeedLine &out) {
  std::istringstream ls(line);
  std::string dir, extra;
  long long x = -1, y = -1;
  double p = 0;
  if (!(ls >> dir >> x >> y >> p) || (ls >> extra) || !std::isfinite(p) || p < 0 || p > 1e6 || (dir != "H" && dir != "V")) {
    return false;
  }
  const bool h = dir == "H";
  if (x < 0 || y < 0 || x + (h ? 1 : 0) >= g.nx || y + (h ? 0 : 1) >= g.ny) {
    return false;
  }
  out = {h, static_cast<int>(x), static_cast<int>(y), static_cast<float>(p)};
  return true;
}

inline bool loadPriceSeed(const std::string &path, const RoutingGrid &g, std::vector<float> &h, std::vector<float> &v,
                   size_t &listed, std::string &err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  h.assign(static_cast<size_t>(g.ny) * std::max(0, g.nx - 1), 0.0f);
  v.assign(static_cast<size_t>(std::max(0, g.ny - 1)) * g.nx, 0.0f);
  listed = 0;
  std::string line;
  for (size_t lineNo = 1; std::getline(in, line); ++lineNo) {
    if (line.empty() || line[0] == '#') {
      continue;
    }
    SeedLine e;
    if (!parseSeedLine(line, g, e)) {
      err = path + ":" + std::to_string(lineNo) + ": expected 'H|V <x> <y> <price in [0, 1e6]>' on the grid, got '" +
            line + "'";
      return false;
    }
    (e.horizontal ? h[g.hIndex(e.x, e.y, 0)] : v[g.vIndex(e.x, e.y, 0)]) = e.price;
    ++listed;
  }
  return true;
}
std::atomic<long long> gSeedReads{0}; // trace: reads that paid a seeded price (see countRead)
std::atomic<bool> gSeedAny{false};
thread_local unsigned gSeedLocal = 0;
// A trace counter bumped on a hot path (Part 268): one shared atomic on every read makes the threads contend, so each
// thread counts privately and adds whole blocks of 1024; `any` records that at least one read happened (a load of a
// line nobody writes after the first store). countTotal: the blocks counted, or 1 if a read happened but no block
// filled -- evidence the mechanism acted, not an exact count.
inline void countRead(std::atomic<long long> &n, std::atomic<bool> &any, unsigned &local) {
  if (!any.load(std::memory_order_relaxed)) {
    any.store(true, std::memory_order_relaxed);
  }
  if (++local == 1024) {
    n.fetch_add(1024, std::memory_order_relaxed);
    local = 0;
  }
}
inline long long countTotal(const std::atomic<long long> &n, const std::atomic<bool> &any) {
  const long long v = n.load();
  return v > 0 ? v : (any.load() ? 1 : 0);
}

// Part 266: capacity reserved for detailed routing by pin density (PD39ROUTE_PIN_RESERVE=alpha[,p0]; ISPD 2008 only;
// idea #16 of recaps/unexplored-2026-11-26.md, after SPRoute 2.0's soft capacity). Each tile's pin density is the
// number of nets with a pin in it; a 2D edge between tiles a and b is priced against its capacity less
// alpha x max(0, (p_a + p_b) / 2 - p0) tracks (one track = 1 + the first layer's spacing, as the virtual capacity
// counts it), with virtualCap's floor (never below half the real capacity). Price only: overflow, the history
// term and every stop and keep rule still read the real capacity. Reaches every present-demand stage (pattern,
// slow tier, region, reclaim); refinement and layer assignment price on their own.
std::vector<int> gPinResH, gPinResV; // pin reserve: capacity units reserved per 2D edge; empty: off
double gPinResAlpha = 0, gPinResP0 = 0;
std::atomic<long long> gPinResReads{0}; // trace: reads priced against a reserved capacity (see countRead)
std::atomic<bool> gPinResAny{false};
thread_local unsigned gPinResLocal = 0;
double gPinResUnit = 2; // capacity units per track the reservation was counted in (1 + spacing of layer 1)
// The 2024 / 2025 score-aware cost counts capacity C in tracks; `red` is in units of gPinResUnit per track. Never below
// half of C (virtualCap's rule); zero capacity stays zero.
inline double pinResCapTracks(double C, int red, double unit) {
  if (red <= 0 || !(C > 0)) {
    return C;
  }
  return std::max(C - static_cast<double>(red) / unit, 0.5 * C);
}
/// Per tile, the pin density: how many nets have a pin there.
inline std::vector<int> pinDensity(const std::vector<Net> &nets, size_t nx, size_t ny) {
  std::vector<int> dens(nx * ny, 0);
  std::vector<size_t> tiles;
  for (const Net &n : nets) {
    tiles.clear();
    for (const Pin &p : n.pins) {
      tiles.push_back(static_cast<size_t>(p.y) * nx + static_cast<size_t>(p.x));
    }
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    for (size_t t : tiles) {
      ++dens[t];
    }
  }
  return dens;
}

// Fills h / v (2D edges) from the nets' pins; returns the number of edges with a reservation. maxRed: the largest.
inline size_t buildPinReserve(const RoutingGrid &g, const std::vector<Net> &nets, double alpha, double p0,
                       std::vector<int> &h, std::vector<int> &v, int &maxRed) {
  const size_t nx = static_cast<size_t>(std::max(0, g.nx)), ny = static_cast<size_t>(std::max(0, g.ny));
  const std::vector<int> dens = pinDensity(nets, nx, ny);
  const double unit = 1.0 + (g.minSpacing.empty() ? 0 : g.minSpacing[0]);
  gPinResUnit = unit;
  h.assign(ny * (nx > 0 ? nx - 1 : 0), 0);
  v.assign((ny > 0 ? ny - 1 : 0) * nx, 0);
  size_t edges = 0;
  maxRed = 0;
  auto reserve = [&](size_t a, size_t b, int &slot) { // the edge between tiles a and b
    const double excess = std::max(0.0, 0.5 * (dens[a] + dens[b]) - p0);
    slot = static_cast<int>(std::min(1e9, std::floor(alpha * excess * unit + 0.5)));
    edges += slot > 0;
    maxRed = std::max(maxRed, slot);
  };
  for (size_t y = 0; y < ny; ++y) {
    for (size_t x = 0; x + 1 < nx; ++x) {
      reserve(y * nx + x, y * nx + x + 1, h[g.hIndex(static_cast<int>(x), static_cast<int>(y), 0)]);
    }
  }
  for (size_t y = 0; y + 1 < ny; ++y) {
    for (size_t x = 0; x < nx; ++x) {
      reserve(y * nx + x, (y + 1) * nx + x, v[g.vIndex(static_cast<int>(x), static_cast<int>(y), 0)]);
    }
  }
  return edges;
}

// Part 212: PD39ROUTE_SKIP_GIANT=1 (ISPD 2008 only) -- the nets the contest exempts from routing (more than
// kGiantNetPins = 1000 pins; gr_verify and eval2008.pl skip them when their route is empty) are dropped from the design
// right after it is read: never routed, never charged, never written. The router has routed them since its first
// generation (Part 36 found them the worst or second-worst overflow offender on every benchmark it ranked, and made
// them negotiate). NTHU-Route 2.0 leaves them out, and its 2D routes, finished by this router's late stages, took
// bigblue4 to 136 against our 196 (2026-11-16). The ids of the dropped nets: a PD3ROUTE_LA_FROM route that still holds
// them has those blocks skipped.
std::set<long long> gSkippedIds;
inline size_t dropGiantNets(Design &d, std::set<long long> &ids) {
  ids.clear();
  for (const Net &n : d.nets) {
    if (n.pins.size() > kGiantNetPins) {
      ids.insert(n.id);
    }
  }
  d.nets.erase(std::remove_if(d.nets.begin(), d.nets.end(),
                              [](const Net &n) { return n.pins.size() > kGiantNetPins; }),
               d.nets.end());
  return ids.size();
}

// pd38route: a batched slow-tier worker's own usage copy (null: pr.live).
thread_local const Usage *gLiveOverride = nullptr;
inline const Usage *liveOf(const Prices &pr) { return gLiveOverride ? gLiveOverride : pr.live; }

/// The horizontal or the vertical one of a pair of per-direction values, chosen when compiled (Part 290).
template <bool kH, class T> inline const T &byDir(const T &h, const T &v) {
  if constexpr (kH) {
    return h;
  } else {
    return v;
  }
}
template <bool kH, class T> inline T &byDir(T &h, T &v) {
  if constexpr (kH) {
    return h;
  } else {
    return v;
  }
}

/// The parts of the edge cost are compiled into it: the searches price every edge they reach, and as calls of their own
/// the parts cost 2-3% of a run (Part 290).
#define GR_INLINE __attribute__((always_inline))

/// wireCost under the contest's 2024 / 2025 score (gScore2D).
template <bool kH> GR_INLINE inline double scoreWireCost(const Prices &pr, const Usage &lv, size_t e, int amount) {
  const auto &res = byDir<kH>(gPinResH, gPinResV);
  double C = byDir<kH>(gScore2D.capH, gScore2D.capV)[e];
  if (!res.empty() && res[e] > 0) { // Part 269: the pin-density reservation on the 2024 / 2025 cost
    C = pinResCapTracks(C, res[e], gPinResUnit);
    countRead(gPinResReads, gPinResAny, gPinResLocal);
  }
  return score2dCost(byDir<kH>(gScore2D.wlH, gScore2D.wlV)[e], C, byDir<kH>(gScore2D.nH, gScore2D.nV)[e], gScore2D.w,
                     byDir<kH>(lv.h, lv.v)[e], amount, byDir<kH>(pr.pdHistH, pr.pdHistV)[e]);
}

/// The capacity the present-demand cost prices against: the edge's own less the virtual and pin-density reductions.
template <bool kH> GR_INLINE inline int pricedCap(const Prices &pr, const Usage &lv, size_t e) {
  const auto *vred = byDir<kH>(pr.vredH, pr.vredV);
  const auto &res = byDir<kH>(gPinResH, gPinResV);
  int red = vred ? (*vred)[e] : 0;
  if (!res.empty() && res[e] > 0) { // Part 266: the pin-density reservation
    red += res[e];
    countRead(gPinResReads, gPinResAny, gPinResLocal); // trace (per-thread blocks)
  }
  return virtualCap(byDir<kH>(lv.capH, lv.capV)[e], red);
}

/// wireCost under the present-demand price, with the terms that settings add to it.
template <bool kH> GR_INLINE inline double demandWireCost(const Prices &pr, const Usage &lv, size_t e, int amount) {
  const int cap = pricedCap<kH>(pr, lv, e);
  const int use = byDir<kH>(lv.h, lv.v)[e];
  const long long d = pr.overSlack < 0 ? use : overClampDemand(use, byDir<kH>(lv.capH, lv.capV)[e], pr.overSlack); // Part 179
  const double c = presentDemandCost(d, cap, amount, byDir<kH>(pr.pdHistH, pr.pdHistV)[e], pr.pdIter, pr.pdFactor, pdWl(pr));
  const auto *lag = byDir<kH>(pr.lagH, pr.lagV);
  const auto &seed = byDir<kH>(gSeedH, gSeedV);
  const auto *inc = byDir<kH>(pr.incH, pr.incV);
  double t = lag ? c + (*lag)[e] * amount : c;
  if (!seed.empty() && seed[e] > 0.0f) { // Part 210: the price seed
    t = std::min(kForbiddenPrice, t + gSeedScale * seed[e] * amount);
    countRead(gSeedReads, gSeedAny, gSeedLocal); // trace (Part 268: per-thread blocks)
  }
  if (pr.capJump > 0 && use + amount > byDir<kH>(lv.capH, lv.capV)[e]) { // Part 321
    t = std::min(kForbiddenPrice, t + pr.capJump);
  }
  if (inc && (*inc)[e] == pr.incStamp) { // Part 144: damping on the net's previous route
    const double wl = pdWl(pr);
    return wl + (1.0 - pr.incBeta) * (t - wl);
  }
  return t;
}

/// The cost of one more net of width `amount` on horizontal (kH) or vertical edge e.
template <bool kH> GR_INLINE inline double wireCost(const Prices &pr, size_t e, int amount) {
  if (pr.model == CostModel::kLambda) { // first: this price has no live usage (the pointer below is null)
    return edgeCost(byDir<kH>(pr.h, pr.v)[e], byDir<kH>(pr.histH, pr.histV)[e], amount);
  }
  const Usage &lv = *liveOf(pr);
  if (pr.model == CostModel::kRefine) {
    return refineCost(byDir<kH>(lv.h, lv.v)[e], byDir<kH>(lv.capH, lv.capV)[e], amount);
  }
  return gScore2D.on ? scoreWireCost<kH>(pr, lv, e, amount) : demandWireCost<kH>(pr, lv, e, amount);
}

/// wireCost of horizontal edge e.
inline double wireCostH(const Prices &pr, size_t e, int amount) { return wireCost<true>(pr, e, amount); }
/// wireCost of vertical edge e.
inline double wireCostV(const Prices &pr, size_t e, int amount) { return wireCost<false>(pr, e, amount); }

// A* multiplies its Manhattan heuristic by a lower bound on any one edge's
// cost, which keeps it admissible and consistent. kLambda: every edge costs
// hist * (1 + lambda * amount) >= 1, so 1.0 -- exactly the inherited
// heuristic (x * 1.0 == x in IEEE arithmetic, so byte parity holds).
// kPresentDemand: cost = wl + hist * cong^5 > wl (hist >= 1, cong > 0), and
// kForbiddenPrice >= wl, so the WL term. It decays toward 0 as the factor
// does, and A* degrades toward plain Dijkstra with it -- the runtime price
// of NTHU's schedule, measured rather than assumed away.
inline double heuristicScale(const Prices &pr) {
  if (pr.heuristicScaleOverride >= 0.0) {
    return pr.heuristicScaleOverride;
  }
  if (pr.model == CostModel::kRefine) {
    return kRefineEps; // every refinement edge costs >= kRefineEps
  }
  if (pr.model == CostModel::kPresentDemand && gScore2D.on) {
    return gScore2D.minWl; // pd34route: every score edge costs >= its wl >= the smallest
  }
  return pr.model == CostModel::kLambda ? 1.0 : pdWl(pr);
}

inline void configureCostModel(Prices &pr, const Usage &u, const CostSettings &cs) {
  pr.model = cs.model;
  pr.pdWlFloor = cs.wlFloor;
  if (cs.model == CostModel::kPresentDemand) {
    pr.live = &u;
    pr.pdHistH.assign(u.h.size(), 1);
    pr.pdHistV.assign(u.v.size(), 1);
    pr.pdIter = 1;
    pr.pdFactor = pdFactorForIter(1);
  }
}

// Round boundary under kPresentDemand (called right after updateHistory at
// all three of route()'s round boundaries; a no-op under kLambda): every
// edge overflowed in the settled state gains 1 history, then the iteration
// counter and its WL factor advance. NTHU's pre_evaluate_congestion_cost
// does the same at the start of each iteration.
// pd39route (Part 135): one subgradient step of the region stage's Lagrangian multipliers -- each edge's
// lambda moves by alpha x its relative excess, (usage - capacity) / capacity, and never below 0: it grows
// while the edge stays over capacity and gives the price back once nets leave it (unlike the history
// term, which only grows). LMgr reached zero on newblue1 with multipliers (BEST_RESULTS_PLAN.md B3).
inline void advanceLagrange(std::vector<double> &lam, const std::vector<int> &use, const std::vector<int> &cap,
                     double alpha) {
  for (size_t i = 0; i < lam.size(); ++i) {
    const double excess = static_cast<double>(use[i] - cap[i]) / static_cast<double>(std::max(1, cap[i]));
    lam[i] = std::max(0.0, lam[i] + alpha * excess);
  }
}

inline void advancePresentDemand(Prices &pr, const Usage &u) {
  if (pr.model != CostModel::kPresentDemand) {
    return;
  }
  for (size_t i = 0; i < u.h.size(); ++i) {
    if (u.h[i] > u.capH[i]) {
      ++pr.pdHistH[i];
    }
  }
  for (size_t i = 0; i < u.v.size(); ++i) {
    if (u.v[i] > u.capV[i]) {
      ++pr.pdHistV[i];
    }
  }
  ++pr.pdIter;
  pr.pdFactor = pdFactorForIter(pr.pdIter);
}

// Parses PD1ROUTE_COST (pd | lambda; unset = pd) and PD1ROUTE_WL_FLOOR (a
// finite number >= 0; unset = 0). Fails loudly on anything else.
// pd39route (Part 133): "a,b,c" -> {a, b, c}; every entry a finite number.
inline bool parseDoubleList(const char *v, std::vector<double> &out) {
  out.clear();
  if (!v || !*v) {
    return false;
  }
  const char *p = v;
  while (true) {
    char *end = nullptr;
    double x = std::strtod(p, &end);
    if (end == p || !std::isfinite(x)) {
      return false;
    }
    out.push_back(x);
    if (*end == '\0') {
      return true;
    }
    if (*end != ',') {
      return false;
    }
    p = end + 1;
  }
}

inline bool parseCostSettings(const char *model, const char *floor, CostSettings &out, std::string &err) {
  CostSettings c;
  c.model = CostModel::kPresentDemand;
  if (model) {
    std::string m(model);
    if (m == "pd") {
      c.model = CostModel::kPresentDemand;
    } else if (m == "lambda") {
      c.model = CostModel::kLambda;
    } else {
      err = "PD1ROUTE_COST must be pd or lambda (got '" + m + "')";
      return false;
    }
  }
  if (floor) {
    char *end = nullptr;
    double f = std::strtod(floor, &end);
    if (end == floor || *end != '\0' || !std::isfinite(f) || f < 0.0) {
      err = std::string("PD1ROUTE_WL_FLOOR must be a finite number >= 0 (got '") + floor + "')";
      return false;
    }
    c.wlFloor = f;
  }
  out = c;
  return true;
}

/// The permanent term itself. `usage` must be the settled, whole-grid usage
/// snapshot at a round boundary -- never a mid-round, single-net delta, or
/// this stops meaning "has this edge been over capacity for a while" and
/// starts meaning something round-schedule-dependent and noisy. Called once
/// per round (see the three call sites in route()): after phase A's fast
/// tier, after the cleanup pass, and after each phase B slow-tier round.
///
/// Zero (or negative, from a malformed .gr adjustment) capacity edges are
/// skipped outright, same as negotiateWire's own kForbiddenPrice branch --
/// they are already maximally deterred, and "usage_e / capacity_e" is
/// exactly the kind of division CLAUDE.md's arithmetic-edge-case section
/// warns about when capacity_e == 0. There is no division here (a plain
/// usage > capacity comparison), but the *reason* to skip is the same one:
/// nothing meaningful to accumulate against an edge that was never usable
/// in the first place. See testHistoryIgnoresZeroCapacityEdges.
enum class HistMode { kAdditive, kMultiplicative, kRatio };

constexpr double kHistoryCap = 1e6; // defensive ceiling; never reached in
                                     // practice at realistic round counts,
                                     // but a formula that can only grow
                                     // needs a stated bound per this
                                     // project's own arithmetic-edge-case
                                     // discipline, the same reasoning
                                     // negotiateWire's kForbiddenPrice
                                     // clamp already applies to lambda.

// `streakThreshold` (VROUTE_HIST_STREAK, default 1): an edge must be over
// capacity for this many *consecutive* round boundaries before growth is
// applied at all -- not merely "was over capacity this round," which is
// what every call site did before this parameter existed. Threshold 1
// reproduces that exact prior behavior (every over-capacity round grows
// immediately), so this is a strict generalization, never a behavior
// change at its default. Below threshold, the streak counter still
// advances -- it just doesn't unlock growth yet.
//
// `scaleByOverflow` (VROUTE_HIST_SCALE=overflow): instead of a flat step
// (or a flat factor) applied uniformly to every over-capacity edge
// regardless of how far over it is, scale by the current round's
// usage/capacity ratio -- an edge at 3x capacity accumulates history three
// times as fast as one just barely over. This is the one asymmetry between
// history's update and lambda's own: lambda already scales with
// usage/capacity via priceExponentTerm; history previously did not. Ratio
// is computed from THIS round's usage even when growth is gated by a
// multi-round streak, matching "how bad is it right now that finally
// triggered growth," not an average over the streak.
// `relaxEnabled` (VROUTE_HIST_RELAX, default true): when an edge is over
// capacity, the growth applied this round is pushed onto that edge's
// histOps stack as well as applied to histH -- exactly what was applied,
// not the nominal step/factor, so a clamp against kHistoryCap still undoes
// cleanly. When an edge is *not* over capacity and its stack is non-empty,
// the single most-recently-pushed operation is popped and undone (additive:
// subtract; multiplicative: divide), clamped at the 1.0 floor as a defensive
// guard against floating-point drift after many push/pop cycles -- by
// construction this should never actually bind (each push and its eventual
// pop are exact inverses), but the guard costs nothing and this project's
// own arithmetic-edge-case discipline (CLAUDE.md) asks for a stated bound on
// any quantity that changes over many rounds. `relaxEnabled=false`
// reproduces iroute's exact permanent, non-decreasing behavior.
/// How updateHistory grows an edge's history.
struct HistGrowth {
  double step = 0.05; ///< the additive step
  HistMode mode = HistMode::kAdditive; ///< the growth mode: add, mult or ratio
  double factor = 1.1; ///< the factor in mult mode
  int streakThreshold = 1; ///< the streak of over-capacity rounds before it grows
  bool scaleByOverflow = false; ///< whether each step is scaled by the overflow
  bool relaxEnabled = true; ///< whether growth is undone (relaxed) once an edge is no longer overflowed
  double ratioExponent = 1.0; ///< the exponent in ratio mode
  double exponentEscalation = 0.0; ///< the exponent's escalation per round
};

/// Grows an overflowed edge's history by one round, and records what was applied when relaxation can undo it.
inline void growHistory(double &hist, OpStacks &ops, const HistGrowth &hg, size_t i, int use, int cap) {
  const double ratio = hg.scaleByOverflow ? static_cast<double>(use) / cap : 1.0;
  const double before = hist;
  if (hg.mode == HistMode::kAdditive) {
    hist = std::min(kHistoryCap, hist + hg.step * ratio);
  } else if (hg.mode == HistMode::kMultiplicative) {
    hist = std::min(kHistoryCap, hist * (1.0 + (hg.factor - 1.0) * ratio));
  } else {
    const double effExponent = hg.ratioExponent + hg.exponentEscalation * static_cast<double>(ops.size(i));
    hist = std::min(kHistoryCap, hist * detmath::pow(static_cast<double>(use) / cap, effExponent));
  }
  if (hg.relaxEnabled) {
    const bool additive = hg.mode == HistMode::kAdditive;
    ops.push(i, {additive ? hist - before : hist / before, !additive});
  }
}

/// Relaxes the history: undoes the last growth of an edge that is no longer overflowed.
inline void relaxHistory(double &hist, OpStacks &ops, size_t i) {
  if (ops.empty(i)) {
    return;
  }
  const HistOp op = ops.pop(i);
  hist = std::max(1.0, op.multiplicative ? hist / op.amountOrFactor : hist - op.amountOrFactor);
}

/// updateHistory for the horizontal (kH) or the vertical edges.
template <bool kH> void updateHistoryDir(Prices &pr, const Usage &u, const HistGrowth &hg) {
  const std::vector<int> &use = byDir<kH>(u.h, u.v), &cap = byDir<kH>(u.capH, u.capV);
  std::vector<int> &streak = byDir<kH>(pr.streakH, pr.streakV);
  std::vector<double> &hist = byDir<kH>(pr.histH, pr.histV);
  OpStacks &ops = byDir<kH>(pr.histOpsH, pr.histOpsV);
  for (size_t i = 0; i < use.size(); ++i) {
    if (cap[i] <= 0) {
      continue;
    }
    if (use[i] > cap[i]) {
      if (++streak[i] >= hg.streakThreshold) {
        growHistory(hist[i], ops, hg, i, use[i], cap[i]);
      }
    } else {
      streak[i] = 0;
      if (hg.relaxEnabled) {
        relaxHistory(hist[i], ops, i);
      }
    }
  }
}

inline void updateHistory(Prices &pr, const Usage &u, const HistGrowth &hg) {
  updateHistoryDir<true>(pr, u, hg);
  updateHistoryDir<false>(pr, u, hg);
}

/// This file's own new mechanism: the 2D collapse means there is exactly
/// one synthetic "layer" -- index 0 -- shared by both the H and V edge
/// arrays (which are already separate, so no real ambiguity), standing in
/// for "the 2D plane" rather than any real physical layer. Every call site
/// that asks "is layer l horizontal/vertical" (bestHLayer/bestVLayer,
/// boundedDijkstra, multiSourceDijkstra) is only ever asked about l == 0,
/// and a 2D node must be able to relax in *both* directions from the same
/// synthetic layer (unlike a real layer, which is exclusively one
/// direction) -- hence isH/isV both always true, unconditionally, rather
/// than looked up from vroute's own per-layer hCapLayer/vCapLayer scan.
struct LayerPlan {
  std::vector<int> hLayers{0}, vLayers{0}; ///< the layers of each direction: the one collapsed layer, 0
  /// The layer plan of the 2D stage, the same for every grid.
  explicit LayerPlan(const RoutingGrid &) {}
  /// Whether the layer is horizontal: the collapsed one is both.
  bool isH(int /*layer*/) const { return true; }
  /// Whether the layer is vertical: the collapsed one is both.
  bool isV(int /*layer*/) const { return true; }
};

#include "point_tree_shared.h"

// ---------------------------------------------------------------------------
// The Manhattan distance, then this file's own new mechanism: cheap, local Steinerization of the plain
// MST, applied once per net at construction time. See the file header
// for the full derivation (Ho-Vijayan-Wong style, scoped to degree-2
// nodes only, since the exact optimal Steiner point for exactly 3
// terminals is the well-known coordinate-wise median -- degree >= 3
// branch points would need the more complex Hanan-grid Steiner DP FLUTE
// actually solves, deliberately deferred).
// ---------------------------------------------------------------------------

inline int manhattan(const Point &a, const Point &b) {
  return std::abs(a.x - b.x) + std::abs(a.y - b.y);
}
