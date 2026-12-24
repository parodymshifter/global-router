// pd39_slow_tier.h -- the slow tier: rounds of supervised maze reroutes of the escalated nets; split out of pd39_core13.h in Part 298
// (2026-12-23), where it became two structures instead of functions passing its variables along. Included once, by pd39_route.h; not a
// standalone header.

#pragma once

/// One reroute's result in the slow tier (slow out).
struct SlowOut {
  int accepted = 0, rejected = 0, keptWorse = 0, margin = -1; ///< pieces accepted, rejected, kept though worse; and the search margin, or -1
  bool ran = false, deferred = false; ///< whether the net was rerouted (ran), or deferred to a later turn
};

/// A slow round's counts and times (its tally).
struct SlowTally {
  int accepted = 0, rejected = 0, keptWorse = 0; ///< pieces accepted, rejected, and kept though worse
  long long marginSum = 0;                       ///< the search margins' sum
  int marginCount = 0, atCap = 0;                ///< the count of margins, and of those at the cap
  int deferred = 0;                              ///< nets deferred to after the graph
  double tDag = 0, tDeferred = 0;                ///< trace: the seconds of the graph (dag) or batches, and of the deferred nets
  SlowBatchReport batches = {};                  ///< the batches' report

  /// Adds one reroute's result.
  void add(const SlowOut &o, int cap) {
    accepted += o.accepted;
    rejected += o.rejected;
    keptWorse += o.keptWorse;
    if (o.ran && o.margin >= 1) {
      marginSum += o.margin;
      ++marginCount;
      atCap += o.margin >= cap;
    }
  }
};

/// One slow round: which nets it reroutes, and in what order.
struct SlowRound {
  RouteRun &s;                  ///< route()'s state
  const int round;              ///< the round's number
  const bool quotaOn;           ///< Part 195: whether batches hold a quota of nets that need a search (is on)
  SlowTally tally = {};         ///< the round's tally
  std::vector<size_t> cand = {}; ///< the candidates (cand): the escalated nets
  std::vector<SlowOut> outs = {}; ///< per candidate: its result (outs)
  std::mutex saveM = {};        ///< the mutex that guards the saved best state

  /// The job of each reroute: what it reads.
  SlowReroute job() const {
    return SlowReroute{s.g, s.prices, s.lp, s.set.box, s.set.accept, s.set.epsilon, round, s.set.useMSMV, s.set.slowPieces};
  }

  /// Runs the round: in batches, as a dependency graph, or net by net.
  void run() {
    if (gSlowBatch > 0) {
      runBatches();
    } else if (gSlowDag) {
      runGraph();
    } else {
      runInOrder();
    }
    for (const SlowOut &o : outs) {
      tally.add(o, s.set.box.cap);
    }
  }

  /// Whether a net needs its reroute now: every one in round 0, then the overflowed ones.
  bool needsSearch(const Usage &u, const RoutedNet &rn) const { return round == 0 || netOverflowed(s.g, u, rn); }

  /// Runs in order, net by net, each net escalated as soon as it is seen overflowed.
  void runInOrder() {
    for (size_t i = 0; i < s.nets.size(); ++i) {
      RoutedNet &rn = s.nets[i];
      if (rn.giant) {
        continue;
      }
      if (!rn.escalated && netOverflowed(s.g, s.usage, rn)) {
        s.saveBest(i);
        rn.escalated = true;
      }
      if (rn.escalated && needsSearch(s.usage, rn)) { // else the fast tier, or an earlier round, already has it legal
        s.saveBest(i);
        SlowOut o;
        slowRerouteNet(job(), s.usage, s.region, rn, o, false);
        tally.add(o, s.set.box.cap);
      }
    }
  }

  /// Lists the escalated nets as candidates.
  void listCandidates() {
    s.escalateOverflowed();
    for (size_t i = 0; i < s.nets.size(); ++i) {
      if (!s.nets[i].giant && s.nets[i].escalated) {
        cand.push_back(i);
      }
    }
  }

  /// The search margin a net will get this round, or `fixed` when the box does not grow.
  int marginOf(const RoutedNet &rn, int fixed) const {
    const BoxGrowth &box = s.set.box;
    return box.mode == BoxMode::Round    ? boxMarginForRound(box, round)
           : box.mode == BoxMode::PerNet ? (rn.boxMargin < 1 ? box.init : rn.boxMargin)
                                         : fixed;
  }

  /// pd38route (PD38ROUTE_SLOW_BATCH): the candidates in batches, searched on several threads and committed in order.
  void runBatches() {
    if (s.prices.model == CostModel::kLambda) {
      fail("PD38ROUTE_SLOW_BATCH needs a present-demand cost (lambda prices are not read through the live usage)");
    }
    listCandidates();
    if (gSlowSpread > 0) {
      cand = spreadByTile(s.g, s.nets, cand, gSlowSpread);
    }
    std::vector<double> wt; // work estimate: the search box's area
    for (size_t i : cand) {
      const int m = marginOf(s.nets[i], 6);
      const NetBox b = netBoxOf(s.g, s.nets[i]);
      wt.push_back(static_cast<double>(b.x1 - b.x0 + 1 + 2 * m) * (b.y1 - b.y0 + 1 + 2 * m));
    }
    const auto t0 = std::chrono::steady_clock::now();
    const std::function<bool(size_t)> needs = [&](size_t i) { return needsSearch(s.usage, s.nets[i]); };
    gSlowTaskRound = round; // Part 192 trace
    tally.batches = runSlowBatched(
        {s.g, s.nets, cand, s.usage},
        {gThreads, static_cast<size_t>(gSlowBatch), gSlowBatchLpt ? &wt : nullptr, nullptr, quotaOn ? &needs : nullptr}, outs,
        [&](Usage &u, SearchRegion &reg, RoutedNet &rn, SlowOut &o) { rerouteInBatch(u, reg, rn, o); },
        [&](size_t i) { s.saveBest(i); });
    gSlowTaskRound = -1; // Part 192 trace
    if (gSlowTaskDump) {
      std::fflush(gSlowTaskDump);
    }
    tally.tDag = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (gFrames.on) {
      paintBatches();
    }
  }

  /// One reroute of a batch, on usage u.
  void rerouteInBatch(Usage &u, SearchRegion &reg, RoutedNet &rn, SlowOut &o) const {
    if (!needsSearch(u, rn)) {
      return;
    }
    /// Part 197 (trace): this thread is in a slow-tier task until the task returns
    struct Mark {
      /// Marks this thread as inside a slow task of round r.
      explicit Mark(int r) { gSlowTaskRoundHere = r; }
      /// Clears the mark.
      ~Mark() { gSlowTaskRoundHere = -1; }
    } mark(round);
    slowRerouteNet(job(), u, reg, rn, o, false);
  }

  /// pd38route: paints the batches (video trace) -- search boxes and conflicts this round.
  void paintBatches() const {
    for (size_t k = 0; k < cand.size(); ++k) {
      if (outs[k].ran) {
        const NetBox b = netBoxOf(s.g, s.nets[cand[k]]);
        const int m = std::max(0, outs[k].margin);
        gFrames.paint(gFrames.chSearch, s.g, b.x0 - m, b.y0 - m, b.x1 + m, b.y1 + m);
      }
    }
    for (size_t i : tally.batches.carriedNets) {
      const NetBox b = netBoxOf(s.g, s.nets[i]);
      gFrames.paint(gFrames.chConflict, s.g, b.x0, b.y0, b.x1, b.y1);
    }
  }

  /// pd38route (PD38ROUTE_SLOW_DAG): the candidates as a dependency graph over the boxes they may read; a search that wants out of its
  /// box is deferred until after the graph.
  void runGraph() {
    listCandidates();
    outs.resize(cand.size());
    static const int envMaxMargin = [] {
      const char *m = settings::get("VROUTE_MAX_MARGIN");
      return m ? settings::intValue("VROUTE_MAX_MARGIN", m) : 6;
    }();
    std::vector<NetBox> regionOf;
    for (size_t i : cand) {
      const int m = marginOf(s.nets[i], -1), me = m >= 1 ? m : std::max(6, envMaxMargin);
      const NetBox b = netBoxOf(s.g, s.nets[i]);
      regionOf.push_back({std::max(0, b.x0 - me), std::max(0, b.y0 - me), std::min(s.g.nx - 1, b.x1 + me),
                          std::min(s.g.ny - 1, b.y1 + me)});
    }
    auto t = std::chrono::steady_clock::now();
    runCommutingDag(regionOf, s.g.nx, s.g.ny, gCommuteCell, gThreads, [&](size_t k) { rerouteInBox(k, regionOf[k]); });
    tally.tDag = PatternTimes::lap(t);
    for (size_t k = 0; k < cand.size(); ++k) {
      if (outs[k].deferred) {
        ++tally.deferred;
        outs[k] = SlowOut{};
        rerouteLive(cand[k], s.region, outs[k]); // no limit: the search may retry as before
      }
    }
    tally.tDeferred = PatternTimes::lap(t);
  }

  /// Reroutes net i on the live usage, if it still needs it.
  void rerouteLive(size_t i, SearchRegion &reg, SlowOut &o) {
    RoutedNet &rn = s.nets[i];
    if (!needsSearch(s.usage, rn)) {
      return;
    }
    {
      std::lock_guard<std::mutex> lk(saveM);
      s.saveBest(i);
    }
    slowRerouteNet(job(), s.usage, reg, rn, o, true);
  }

  /// Reroutes candidate k with its searches limited to box rb; a search that wanted out puts the net back and defers it.
  void rerouteInBox(size_t k, const NetBox &rb) {
    RoutedNet &rn = s.nets[cand[k]];
    static thread_local SearchRegion reg;
    RoutedNet snap = rn;
    gSearchLimitX0 = rb.x0;
    gSearchLimitY0 = rb.y0;
    gSearchLimitX1 = rb.x1;
    gSearchLimitY1 = rb.y1;
    gSearchLimitOn = true;
    gSearchWantedOut = false;
    rerouteLive(cand[k], reg, outs[k]);
    gSearchLimitOn = false;
    if (!gSearchWantedOut) {
      return;
    }
    // put the net back exactly as it was; it runs after the graph
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(s.g, s.usage, c);
    }
    rn = std::move(snap);
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(s.g, s.usage, c);
    }
    gSearchWantedOut = false;
    outs[k] = SlowOut{};
    outs[k].deferred = true;
  }
};

#include "pd39_slow_rounds.h"
