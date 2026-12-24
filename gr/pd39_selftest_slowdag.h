// pd39_selftest_slowdag.h -- the self-test of the slow tier on several threads: on the dependency graph, and in batches; split out of
// pd39_selftest10.h and pd39_selftest11.h in Part 298 (2026-12-23), where it became a structure. Included once, inside namespace
// selftest, by pd39_selftest11.h; not a standalone header.
#pragma once

/// One run of the slow tier.
struct SlowRun {
  std::vector<std::vector<Seg>> routes;  ///< per net: its route
  long long overflow = 0;                ///< the best 2D overflow
  int escalated = 0;                     ///< the nets escalated
  std::vector<SlowRoundRecord> history;  ///< the slow rounds, one by one (the history)
  long long carried = 0;                 ///< the nets the conflict rule carried to a later batch
  long long batches = 0;                 ///< the batches run

  /// Whether another run is the same, round for round and route for route.
  bool same(const SlowRun &o) const {
    return sameSegLists(routes, o.routes) && overflow == o.overflow && escalated == o.escalated && history == o.history;
  }
};

/// pd38route: the slow tier on the dependency graph is the same at 1 and 4 threads, on a congested 40 x 40 fixture (one track per edge,
/// 250 random nets) where 40 slow rounds beat the pattern stage's best, so the routes kept are the slow tier's.
struct SlowThreadsTest {
  std::string gr = "grid 40 40 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 250\n"; ///< the design's text (gr)
  unsigned st = 777;    ///< the random numbers' state (st)
  SlowRun one, batched; ///< the runs one net at a time (one) and batched by 16, both at 1 thread

  /// A random (rnd) number below n.
  int rnd(int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  }

  /// Writes the design's 250 random nets.
  void addNets() {
    for (int i = 0; i < 250; ++i) {
      const int np = 2 + rnd(3), cx = rnd(40), cy = rnd(40);
      gr += "n" + std::to_string(i) + " " + std::to_string(i) + " " + std::to_string(np) + " 1\n";
      for (int k = 0; k < np; ++k) {
        const int x = std::min(39, std::max(0, cx + rnd(15) - 7)), y = std::min(39, std::max(0, cy + rnd(15) - 7));
        gr += std::to_string(x * 10 + 5) + " " + std::to_string(y * 10 + 5) + " 1\n";
      }
    }
    gr += "0\n";
  }

  /// Runs the router on the design with `threads` threads and batches of `batch` nets (0: no batches).
  SlowRun run(int threads, int batch) const {
    Design d = parse("pd38route_selftest_slow.gr", gr.c_str());
    SlowRun out;
    CostSettings cs;
    cs.model = CostModel::kPresentDemand;
    PatternStageSettings ps;
    ps.rounds = 3;
    BoxGrowth bx;
    bx.mode = BoxMode::Round;
    bx.init = 4;
    bx.grow = 2;
    bx.cap = 20;
    const int savedT = std::exchange(gThreads, threads), savedB = std::exchange(gSlowBatch, batch);
    const bool savedD = std::exchange(gSlowDag, true);
    gSlowHistory = &out.history;
    gSlowBatchCheck = batch > 0;
    gSlowBatchCarried = 0;
    gSlowBatchesRun = 0;
    const RunReport rep = route(d, {60, 40, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0}, true, true, true, 8, bx, cs,
                                    AcceptMode::kKeep, true, -1, &ps});
    gSlowHistory = nullptr;
    gThreads = savedT;
    gSlowDag = savedD;
    gSlowBatch = savedB;
    gSlowBatchCheck = false;
    out.carried = gSlowBatchCarried;
    out.batches = gSlowBatchesRun;
    out.overflow = rep.bestOverflow;
    out.escalated = rep.escalatedCount;
    for (const RoutedNet &rn : rep.nets) {
      out.routes.push_back(rn.segs);
    }
    return out;
  }

  /// The slow tier on the dependency graph.
  void onGraph() const {
    const SlowRun a = run(1, 0), b = run(4, 0);
    long long slowBest = std::numeric_limits<long long>::max();
    int kept = 0;
    for (const SlowRoundRecord &r : a.history) {
      slowBest = std::min(slowBest, r.overflow);
      kept += r.accepted;
    }
    check(a.history.size() >= 10 && kept > 20,
          "slow DAG fixture: the slow tier ran (" + std::to_string(a.history.size()) + " rounds, " + std::to_string(kept) +
              " reroutes kept, its best 2D overflow " + std::to_string(slowBest) + "; kept state " + std::to_string(a.overflow) + ", " +
              std::to_string(a.escalated) + " nets escalated)");
    check(a.same(b), "slow tier on the dependency graph: 4 threads = 1 thread, round for round and route for route");
  }

  /// The slow tier in batches of 16: the work order, the conflict rule, and the batches spread over 8x8 tiles.
  void inBatches() {
    batched = run(1, 16);
    const SlowRun c4 = run(4, 16);
    one = run(1, 1);
    gSlowBatchLpt = false;
    const SlowRun plainOrder = run(4, 16);
    gSlowBatchLpt = true;
    check(c4.same(plainOrder), "batched slow tier: biggest-first work order = plain order, round for round");
    gSlowSpread = 8;
    const SlowRun p1 = run(1, 16), p4 = run(4, 16);
    gSlowSpread = 0;
    gSlowConflict = false;
    const SlowRun q1 = run(1, 16), q4 = run(4, 16);
    gSlowConflict = true;
    check(q1.carried == 0 && q1.same(q4), "batched slow tier, no conflict rule: nothing carried, 4 threads = 1 thread");
    check(p1.same(p4), "batched slow tier, spread over 8x8 tiles: 4 threads = 1 thread, round for round");
    check(p1.history != batched.history, "batched slow tier: spreading changes the slow rounds (control)");
    twoEnded();
    quota();
    check(p1.carried < batched.carried, "batched slow tier: spread batches collide less (" + std::to_string(p1.carried) +
                                            " carried vs " + std::to_string(batched.carried) + ")");
    check(nearOne(p1), "batched slow tier, spread: ends near batch 1 (2D overflow " + std::to_string(p1.overflow) + " vs " +
                           std::to_string(one.overflow) + ")");
    checkBatched(c4);
  }

  /// Whether a run ends near batch 1's overflow.
  bool nearOne(const SlowRun &r) const { return r.overflow <= std::max(one.overflow * 3 / 2, one.overflow + 10); }

  /// Checks the plain batches of 16 against c4, the same at 4 threads, and against batch 1.
  void checkBatched(const SlowRun &c4) const {
    check(batched.carried > 0, "batched slow tier: the conflict rule carried nets to the next batch (" +
                                   std::to_string(batched.carried) + ")");
    check(batched.same(c4), "batched slow tier (batch 16): 4 threads = 1 thread, round for round");
    check(batched.history != one.history, "batched slow tier: batch 16 differs from batch 1 (control: batching takes effect)");
    check(nearOne(batched), "batched slow tier: batch 16 ends near batch 1 (2D overflow " + std::to_string(batched.overflow) + " vs " +
                                std::to_string(one.overflow) + ")");
  }

  /// Part 197: the two-ended search in the whole flow -- batched slow tier at 1 and 4 threads, round for round.
  void twoEnded() const {
    const bool saved = std::exchange(gSearchBidir, true);
    const long long before = gBidirSearches.load();
    const SlowRun t1 = run(1, 16);
    const long long searches = gBidirSearches.load() - before;
    const SlowRun t4 = run(4, 16);
    const bool savedPot = std::exchange(gSearchBidirPotentials, true); // Part 199
    const SlowRun v1 = run(1, 16), v4 = run(4, 16);
    gSearchBidir = saved;
    gSearchBidirPotentials = savedPot;
    check(v1.same(v4), "two-ended search with potentials in the batched slow tier: 4 threads = 1 thread, round for round (2D "
                       "overflow " + std::to_string(v1.overflow) + ")");
    check(searches > 1000 && t1.same(t4),
          "two-ended search in the batched slow tier: 4 threads = 1 thread, round for round (" + std::to_string(searches) +
              " searches; 2D overflow " + std::to_string(t1.overflow) + " vs " + std::to_string(batched.overflow) + " one-ended)");
  }

  /// At least 6 searches per batch, and Part 195's overflow gate on that quota: closed throughout (below 0) is the run without a quota,
  /// open from the start (below above any overflow) the ungated quota, both round for round.
  void quota() const {
    const SlowRun r0 = run(1, 4);
    gSlowBatchSearches = 6;
    const SlowRun r1 = run(1, 4), r4 = run(4, 4);
    gSlowBatchSearchesBelow = 0;
    const SlowRun closed = run(1, 4);
    gSlowBatchSearchesBelow = 1000000000;
    const SlowRun open = run(1, 4);
    gSlowBatchSearches = 0;
    gSlowBatchSearchesBelow = std::numeric_limits<long long>::max();
    check(r1.batches < r0.batches, "batched slow tier, at least 6 searches per batch: fewer batches (" + std::to_string(r1.batches) +
                                       " vs " + std::to_string(r0.batches) + ")");
    check(r1.history != r0.history, "batched slow tier: a search quota changes the slow rounds (control)");
    check(r1.same(r4), "batched slow tier, at least 6 searches per batch: 4 threads = 1 thread, round for round (2D overflow " +
                           std::to_string(r1.overflow) + " vs " + std::to_string(r0.overflow) + " without)");
    check(closed.same(r0), "search quota gated below 0 (never open): the slow rounds without a quota");
    check(open.same(r1), "search quota gated above every overflow (open from round 0): the ungated quota");
  }
};

/// The slow tier is the same at any thread count.
inline void testSlowDagSameAtAnyThreadCount() {
  SlowThreadsTest t;
  t.addNets();
  t.onGraph();
  t.inBatches();
}
