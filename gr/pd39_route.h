// pd39_route.h -- route(): the trees, the pattern stage or the fast tier, then the slow tier; split out of pd39_core12.h and
// pd39_core13.h in Part 298 (2026-12-23), where it became one structure instead of functions passing its variables along. Included
// once, by pd39_core13.h, at the place the code used to stand; not a standalone header.

#pragma once

/// What route() is asked to do.
struct RouteSettings {
  int maxFastRounds = 0;           ///< the most (max) fast-tier rounds
  int maxSlowRounds = 0;           ///< the most (max) slow-tier rounds
  double epsilon = 0.0;            ///< the lambda price's step (epsilon)
  HistGrowth hist = {};            ///< how the history cost grows (hist)
  bool useMSMV = true;             ///< whether the slow tier grows mazes (use MSMV)
  bool useSteinerize = true;       ///< whether trees get cheap Steiner points (use steinerize)
  bool useExactSteiner = true;     ///< whether small nets get exact Steiner trees (use exact Steiner)
  int maxExactPins = 8;            ///< the most (max) pins an exact tree is built for
  BoxGrowth box = {};              ///< how the slow tier's search box grows
  CostSettings cost = {};          ///< the cost model
  AcceptMode accept = AcceptMode::kRevert; ///< whether worse reroutes are kept or put back (the accept rule)
  bool slowPieces = false;         ///< whether the slow tier reroutes piece by piece
  long long stopAt = -1;           ///< the slow tier stops at this 2D overflow; -1: never
  const PatternStageSettings *pattern = nullptr; ///< the pattern stage's settings, or null
};

/// One run of route(): its state, and its stages up to the slow tier.
struct RouteRun {
  const Design &d;                    ///< the design
  RouteSettings set;                  ///< the settings
  const RoutingGrid &g = d.grid;      ///< the grid
  const bool trace = settings::get("VROUTE_TRACE") != nullptr; ///< whether to write the trace
  const bool patternOn = set.pattern && set.pattern->enabled;  ///< whether the pattern stage runs (is on)
  RunReport rep = {};                 ///< the report (rep), with the final nets
  Prices prices{g};                   ///< the prices
  Usage usage{g};                     ///< the live usage
  LayerPlan lp{g};                    ///< the 2D layer plan (lp)
  SearchRegion region = {};           ///< the searches' scratch region
  std::vector<RoutedNet> nets = {};   ///< the nets being routed
  /// The best state as a delta: the routes changed since. pd35route (memory): used after the pattern stage; without it the best state
  /// is a full copy in rep.nets.
  NetDelta slowBest = {};
  int sinceImprovement = 0;           ///< rounds since the last improvement
  SlowProbe *probe = nullptr;         ///< Part 321: the slow tier's probe, or null

  /// Prepares the run: builds every net's tree and routes the giant nets.
  void prepare() {
    configureCostModel(prices, usage, set.cost);
    for (const Net &n : d.nets) {
      RoutedNet rn;
      rn.net = &n;
      rn.pts = n.pins.size() < 2 ? std::vector<Point>() : distinctPins(n);
      if (rn.pts.size() >= 2) {
        nets.push_back(std::move(rn));
      }
    }
    const bool timed = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
    auto t = std::chrono::steady_clock::now();
    workerPool().run(nets.size(), [&](size_t i) { buildTree(nets[i]); });
    if (timed) {
      std::cerr << "route trace: net setup + trees " << PatternTimes::lap(t) << " s\n";
    }
    for (RoutedNet &rn : nets) {
      if (rn.giant) {
        routeGiantNet(g, usage, lp, rn);
      }
    }
    if (timed) {
      std::cerr << "route trace: giant nets " << PatternTimes::lap(t) << " s\n";
    }
  }

  /// Builds a net's tree. Small nets are solved exactly by the
  /// Dreyfus-Wagner Steiner-tree DP (FR4ROUTE_EXACT_STEINER=0 disables
  /// it); nets above the degree cap, or with the exact solve disabled,
  /// fall through to fr3route's own inherited cheap Steinerization
  /// (FR3ROUTE_STEINERIZE=0 disables that too, reproducing fr1route's
  /// exact plain-MST topology) -- the same layered "each switch
  /// reproduces its parent" pattern every prior mechanism uses.
  void buildTree(RoutedNet &rn) const {
    std::vector<std::pair<int, int>> plainMst = mstEdges(rn.pts);
    rn.giant = rn.net->pins.size() > kGiantNetPins;
    const bool exact = set.useExactSteiner && rn.pts.size() >= 3 && rn.pts.size() <= static_cast<size_t>(set.maxExactPins);
    if (!exact && !set.useSteinerize) {
      rn.mst = std::move(plainMst);
      return;
    }
    SteinerResult sr = exact ? exactSteinerTree(rn.pts) : steinerizeTree(rn.pts, plainMst);
    rn.pts = std::move(sr.pts);
    rn.mst = std::move(sr.edges);
  }

  /// The pattern stage, which takes the fast tier's place.
  void runPattern() {
    const PatternStageReport psr = patternStage2D(g, nets, usage, prices, *set.pattern, trace);
    std::cerr << "pattern stage (" << psr.backend << "): " << psr.pieces << " pieces, " << psr.rounds << " rounds, 2D overflow "
              << psr.overflow << "\n";
    rep.bestOverflow = psr.overflow;
    rep.roundsRun = psr.rounds;
    detourTrace("pattern stage", nets);
    gStages.mark("pattern stage", &nets, psr.overflow, std::numeric_limits<double>::quiet_NaN(),
                 std::to_string(psr.pieces) + " pieces, " + std::to_string(psr.rounds) + " rounds");
  }

  /// The fast tier's rounds; true when one reached zero overflow (its routes are then in rep.nets).
  bool runFastTier() {
    const char *v = settings::get("NV3ROUTE_GIANT_FAST_TIER"); // read once (Part 215, review F5)
    const bool giantFastTier = v == nullptr || std::string(v) != "0";
    for (int round = 0; round < set.maxFastRounds && sinceImprovement < kFastPatience; ++round) {
      for (RoutedNet &rn : nets) {
        if ((!rn.giant || giantFastTier) && (round == 0 || netOverflowed(g, usage, rn))) {
          routeNetFast(g, prices, usage, lp, set.epsilon, defaultThreshold(), rn);
        }
      }
      endFastRound(round);
      if (rep.bestOverflow == 0) {
        rep.convergedToZero = true;
        return true;
      }
    }
    return false;
  }

  /// Ends a fast round: the settled, whole-grid usage snapshot for this round
  /// is final now (every net that was going to move this round already
  /// has). This is the one place per fast-tier round where updateHistory
  /// may run -- never mid-round, never per-net, so "over capacity" always
  /// means "over capacity in the fully negotiated state of this round,"
  /// not a transient partial-round reading.
  void endFastRound(int round) {
    updateHistory(prices, usage, set.hist);
    advancePresentDemand(prices, usage);
    const long long overflow = totalOverflow(g, usage);
    rep.roundsRun = round + 1;
    if (trace) {
      std::cerr << "fast round " << round << " overflow " << overflow;
      printNextPrice();
      std::cerr << "\n";
    }
    if (overflow < rep.bestOverflow) {
      rep.bestOverflow = overflow;
      rep.bestRound = round;
      rep.nets = nets;
      sinceImprovement = 0;
    } else {
      ++sinceImprovement;
    }
  }

  /// The trace's note on the present-demand price of the next round.
  void printNextPrice() const {
    if (prices.model == CostModel::kPresentDemand) {
      std::cerr << " (pd next iter " << prices.pdIter << ", wl " << pdWl(prices) << ")";
    }
  }

  /// Settles the run: goes back to the best state and cleans it up; true when nothing overflows any more (the routes are then in rep.nets).
  bool settle() {
    if (!patternOn && rep.nets.empty()) {
      rep.nets = nets; // never improved on the initial max; still need output
    }
    // Rebuild usage/nets to match the fast tier's best snapshot before the
    // cleanup pass and escalation touch anything -- the loop may have ended
    // on a later, worse round than its best (see mroute.cpp's identical note).
    rebuildFromBest();
    if (!patternOn) {
      relaxedCleanup(g, prices, usage, lp, set.epsilon, rep);
      rebuildFromBest();
    }
    // The cleanup pass is its own round boundary -- it can move many nets
    // across its (default 30) internal supervised passes, and the usage
    // array above is its final settled state, so history advances once here
    // too rather than either 30 times (noisy, mid-cleanup) or not at all
    // (would let a net that the fast tier never resolved but cleanup also
    // couldn't fix sit at history 1.0 right up to escalation).
    updateHistory(prices, usage, set.hist);
    advancePresentDemand(prices, usage);
    if (rep.bestOverflow != 0) {
      return false;
    }
    rep.convergedToZero = true;
    if (patternOn) {
      rep.nets = std::move(nets);
    }
    return true;
  }

  /// Takes the best state's nets (already in place after the pattern stage) and rebuilds the usage from their charges.
  void rebuildFromBest() {
    if (!patternOn) {
      nets = rep.nets;
    }
    usage = Usage(g);
    for (const RoutedNet &rn : nets) {
      for (const ChargeRecord &c : rn.charges) {
        addCharge2D(g, usage, c);
      }
    }
  }

  /// Escalates to the slow tier every net that is overflowed now.
  void escalateOverflowed() {
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!nets[i].giant && !nets[i].escalated && netOverflowed(g, usage, nets[i])) {
        saveBest(i);
        nets[i].escalated = true;
      }
    }
  }

  /// Saves net i's route as part of the best state, before it changes.
  void saveBest(size_t i) {
    if (patternOn) {
      slowBest.save(nets, i);
    }
  }
};

#include "pd39_slow_tier.h"

inline RunReport route(const Design &d, const RouteSettings &set) {
  RouteRun run{d, set};
  run.prepare();
  if (run.patternOn) {
    run.runPattern();
  } else if (run.runFastTier()) {
    return std::move(run.rep);
  }
  if (run.settle()) {
    return std::move(run.rep);
  }
  SlowTier tier{run};
  tier.run();
  tier.finish();
  return std::move(run.rep);
}
