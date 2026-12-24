// pd39_selftest11.h -- part 11 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// testSlowDagSameAtAnyThreadCount, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void testSlowDagSameAtAnyThreadCountPart3(T0 &o1, T1 &o4, T2 &e1, T3 &e4, T4 &h1, T5 &h4, T6 &same, T7 &slowBest, T8 &kept) {
  for (const SlowRoundRecord &r : h1) {
    slowBest = std::min(slowBest, r.overflow);
    kept += r.accepted;
  }
  check(h1.size() >= 10 && kept > 20,
        "slow DAG fixture: the slow tier ran (" + std::to_string(h1.size()) + " rounds, " + std::to_string(kept) +
            " reroutes kept, its best 2D overflow " + std::to_string(slowBest) + "; kept state " +
            std::to_string(o1) + ", " + std::to_string(e1) + " nets escalated)");
  check(same && o1 == o4 && e1 == e4 && h1 == h4,
        "slow tier on the dependency graph: 4 threads = 1 thread, round for round and route for route");
}

// testSlowDagSameAtAnyThreadCount, part 4: the next statements of the test
inline void testSlowDagSameAtAnyThreadCountPart4() {
  gSlowBatchCarried = 0;
}

// testSlowDagSameAtAnyThreadCount, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void testSlowDagSameAtAnyThreadCountPart5(T0 &run, T1 &os1, T2 &es1, T3 &hs1) {
  auto s1 = run(1, os1, es1, 1, &hs1);
  gSlowBatchLpt = false;
}

// testSlowDagSameAtAnyThreadCount, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void testSlowDagSameAtAnyThreadCountPart6(T0 &sameRoutes, T1 &ob4, T2 &hc4, T3 &hc4n, T4 &c4, T5 &ob4n, T6 &c4n) {
  gSlowBatchLpt = true;
  check(sameRoutes(c4, c4n) && ob4 == ob4n && hc4 == hc4n,
        "batched slow tier: biggest-first work order = plain order, round for round");
  gSlowSpread = 8;
}

// testSlowDagSameAtAnyThreadCount, part 7: the next statements of the test
inline void testSlowDagSameAtAnyThreadCountPart7() {
  gSlowBatchCarried = 0;
}

// testSlowDagSameAtAnyThreadCount, part 8: the next statements of the test
inline void testSlowDagSameAtAnyThreadCountPart8() {
  gSlowSpread = 0;
  gSlowConflict = false;
}

// testSlowDagSameAtAnyThreadCount, part 9: the next statements of the test
inline void testSlowDagSameAtAnyThreadCountPart9() {
  gSlowBatchCarried = 0;
}

// testSlowDagSameAtAnyThreadCount, part 10: Part 197: the two-ended search in the whole flow -- batched slow tier at 1 and 4 threads, round for round.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void testSlowDagSameAtAnyThreadCountPart10(T0 &run, T1 &sameRoutes, T2 &hc1, T3 &hp1, T4 &hp4, T5 &hq1, T6 &hq4, T7 &sp1, T8 &sp4, T9 &p1, T10 &p4, T11 &nc1, T12 &nc4, T13 &q1, T14 &carriedNone, T15 &q4) {
  gSlowConflict = true;
  check(carriedNone == 0 && sameRoutes(q1, q4) && nc1 == nc4 && hq1 == hq4,
        "batched slow tier, no conflict rule: nothing carried, 4 threads = 1 thread");
  check(sameRoutes(p1, p4) && sp1 == sp4 && hp1 == hp4,
        "batched slow tier, spread over 8x8 tiles: 4 threads = 1 thread, round for round");
  check(hp1 != hc1, "batched slow tier: spreading changes the slow rounds (control)");
  // Part 197: the two-ended search in the whole flow -- batched slow tier at 1 and 4 threads, round for round.
  {
    long long b1 = 0, b4 = 0, u1 = 0;
    int eb1_ = 0, eb4_ = 0, eu1 = 0;
    std::vector<SlowRoundRecord> hb1, hb4, hu1;
    auto plain = run(1, u1, eu1, 16, &hu1);
    const bool savedBidir = gSearchBidir;
    gSearchBidir = true;
    const long long s0 = gBidirSearches.load();
    auto t1 = run(1, b1, eb1_, 16, &hb1);
    const long long searches = gBidirSearches.load() - s0;
    auto t4 = run(4, b4, eb4_, 16, &hb4);
    gSearchBidir = savedBidir;
    {
      const bool savedPot = gSearchBidirPotentials;
      gSearchBidir = true;
      gSearchBidirPotentials = true; // Part 199
      long long c1p = 0, c4p = 0;
      int ec1 = 0, ec4 = 0;
      std::vector<SlowRoundRecord> hp1_, hp4_;
      auto v1 = run(1, c1p, ec1, 16, &hp1_);
      auto v4 = run(4, c4p, ec4, 16, &hp4_);
      gSearchBidir = savedBidir;
      gSearchBidirPotentials = savedPot;
      check(sameRoutes(v1, v4) && c1p == c4p && hp1_ == hp4_,
            "two-ended search with potentials in the batched slow tier: 4 threads = 1 thread, round for round (2D "
            "overflow " + std::to_string(c1p) + ")");
    }
    check(searches > 1000 && sameRoutes(t1, t4) && b1 == b4 && hb1 == hb4,
          "two-ended search in the batched slow tier: 4 threads = 1 thread, round for round (" +
              std::to_string(searches) + " searches; 2D overflow " + std::to_string(b1) + " vs " + std::to_string(u1) +
              " one-ended)");
    (void)plain;
  }
}

// testSlowDagSameAtAnyThreadCount, part 11: Part 195: the overflow gate -- closed throughout (below 0) is the run without a quota, open from the start
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void testSlowDagSameAtAnyThreadCountPart11(T0 &run, T1 &sameRoutes, T2 &ob1, T3 &ob4, T4 &os1, T5 &eb1, T6 &eb4, T7 &hc1, T8 &hc4, T9 &hs1, T10 &c1, T11 &carried1, T12 &c4, T13 &sp1, T14 &carriedSpread) {
  {
    long long k0 = 0, k1 = 0, k4 = 0;
    int ek0 = 0, ek1 = 0, ek4 = 0;
    std::vector<SlowRoundRecord> hk0, hk1, hk4;
    gSlowBatchesRun = 0;
    auto r0 = run(1, k0, ek0, 4, &hk0);
    const long long batches0 = gSlowBatchesRun;
    gSlowBatchSearches = 6;
    gSlowBatchesRun = 0;
    auto r1 = run(1, k1, ek1, 4, &hk1);
    const long long batches1 = gSlowBatchesRun;
    auto r4 = run(4, k4, ek4, 4, &hk4);
    gSlowBatchSearches = 0;
    check(batches1 < batches0, "batched slow tier, at least 6 searches per batch: fewer batches (" +
                                   std::to_string(batches1) + " vs " + std::to_string(batches0) + ")");
    check(hk1 != hk0, "batched slow tier: a search quota changes the slow rounds (control)");
    check(sameRoutes(r1, r4) && k1 == k4 && hk1 == hk4,
          "batched slow tier, at least 6 searches per batch: 4 threads = 1 thread, round for round (2D overflow " +
              std::to_string(k1) + " vs " + std::to_string(k0) + " without)");
    // Part 195: the overflow gate -- closed throughout (below 0) is the run without a quota, open from the start
    // (below above any overflow) the ungated quota, both round for round.
    long long g0 = 0, g1 = 0;
    int eg0 = 0, eg1 = 0;
    std::vector<SlowRoundRecord> hg0, hg1;
    gSlowBatchSearches = 6;
    gSlowBatchSearchesBelow = 0;
    auto q0 = run(1, g0, eg0, 4, &hg0);
    gSlowBatchSearchesBelow = 1000000000;
    auto q1g = run(1, g1, eg1, 4, &hg1);
    gSlowBatchSearches = 0;
    gSlowBatchSearchesBelow = std::numeric_limits<long long>::max();
    check(sameRoutes(q0, r0) && g0 == k0 && hg0 == hk0,
          "search quota gated below 0 (never open): the slow rounds without a quota");
    check(sameRoutes(q1g, r1) && g1 == k1 && hg1 == hk1,
          "search quota gated above every overflow (open from round 0): the ungated quota");
  }
  check(carriedSpread < carried1, "batched slow tier: spread batches collide less (" + std::to_string(carriedSpread) +
                                      " carried vs " + std::to_string(carried1) + ")");
  check(sp1 <= std::max(os1 * 3 / 2, os1 + 10), "batched slow tier, spread: ends near batch 1 (2D overflow " +
                                                    std::to_string(sp1) + " vs " + std::to_string(os1) + ")");
  check(carried1 > 0, "batched slow tier: the conflict rule carried nets to the next batch (" +
                          std::to_string(carried1) + ")");
  check(sameRoutes(c1, c4) && ob1 == ob4 && eb1 == eb4 && hc1 == hc4,
        "batched slow tier (batch 16): 4 threads = 1 thread, round for round");
  check(hc1 != hs1, "batched slow tier: batch 16 differs from batch 1 (control: batching takes effect)");
  check(ob1 <= std::max(os1 * 3 / 2, os1 + 10), "batched slow tier: batch 16 ends near batch 1 (2D overflow " +
                                                    std::to_string(ob1) + " vs " + std::to_string(os1) + ")");
}

inline void testSlowDagSameAtAnyThreadCount() {
  std::string gr = "grid 40 40 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 250\n";
  unsigned st = 777;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  testSlowDagSameAtAnyThreadCountPart1(gr, rnd);
  auto run = [&](int threads, long long &overflow, int &escalated, int batch = 0, std::vector<SlowRoundRecord> *history = nullptr) { return testSlowDagSameAtAnyThreadCountLambdaRun(gr, threads, overflow, escalated, batch, history); };
  long long o1 = 0, o4 = 0;
  int e1 = 0, e4 = 0;
  std::vector<SlowRoundRecord> h1, h4;
  auto a = run(1, o1, e1, 0, &h1), b = run(4, o4, e4, 0, &h4);
  bool same = a.size() == b.size();
  testSlowDagSameAtAnyThreadCountPart2(a, b, same);
  long long slowBest = std::numeric_limits<long long>::max();
  int kept = 0;
  testSlowDagSameAtAnyThreadCountPart3(o1, o4, e1, e4, h1, h4, same, slowBest, kept);
  auto sameRoutes = [](const std::vector<std::vector<Seg>> &x, const std::vector<std::vector<Seg>> &y) {
    bool eq = x.size() == y.size();
    for (size_t i = 0; eq && i < x.size(); ++i) {
      eq = x[i].size() == y[i].size();
      for (size_t j = 0; eq && j < x[i].size(); ++j) {
        eq = x[i][j].x1 == y[i][j].x1 && x[i][j].y1 == y[i][j].y1 && x[i][j].x2 == y[i][j].x2 &&
             x[i][j].y2 == y[i][j].y2 && x[i][j].l1 == y[i][j].l1 && x[i][j].l2 == y[i][j].l2;
      }
    }
    return eq;
  };
  long long ob1 = 0, ob4 = 0, os1 = 0;
  int eb1 = 0, eb4 = 0, es1 = 0;
  testSlowDagSameAtAnyThreadCountPart4();
  std::vector<SlowRoundRecord> hc1, hc4, hs1, hc4n, hp1, hp4, hq1, hq4;
  auto c1 = run(1, ob1, eb1, 16, &hc1);
  long long carried1 = gSlowBatchCarried;
  auto c4 = run(4, ob4, eb4, 16, &hc4);
  testSlowDagSameAtAnyThreadCountPart5(run, os1, es1, hs1);
  long long ob4n = 0;
  int eb4n = 0;
  auto c4n = run(4, ob4n, eb4n, 16, &hc4n);
  testSlowDagSameAtAnyThreadCountPart6(sameRoutes, ob4, hc4, hc4n, c4, ob4n, c4n);
  long long sp1 = 0, sp4 = 0;
  int esp1 = 0, esp4 = 0;
  testSlowDagSameAtAnyThreadCountPart7();
  auto p1 = run(1, sp1, esp1, 16, &hp1);
  long long carriedSpread = gSlowBatchCarried;
  auto p4 = run(4, sp4, esp4, 16, &hp4);
  testSlowDagSameAtAnyThreadCountPart8();
  long long nc1 = 0, nc4 = 0;
  int enc1 = 0, enc4 = 0;
  testSlowDagSameAtAnyThreadCountPart9();
  auto q1 = run(1, nc1, enc1, 16, &hq1);
  long long carriedNone = gSlowBatchCarried;
  auto q4 = run(4, nc4, enc4, 16, &hq4);
  testSlowDagSameAtAnyThreadCountPart10(run, sameRoutes, hc1, hp1, hp4, hq1, hq4, sp1, sp4, p1, p4, nc1, nc4, q1, carriedNone, q4);
  testSlowDagSameAtAnyThreadCountPart11(run, sameRoutes, ob1, ob4, os1, eb1, eb4, hc1, hc4, hs1, c1, carried1, c4, sp1, carriedSpread);
}

// pd37route: the commuting scheduler. Boxes in order: A (0..3, 0..3), B
// overlapping A, C disjoint from both, D overlapping B only, E overlapping
// A, B and D. Expected batches: A and C in 0, B in 1, D in 2, E in 3 -- each
// after every earlier overlapping box, no two overlapping in a batch.
inline void testCommutingBatches() {
  std::vector<NetBox> b = {{0, 0, 3, 3}, {2, 2, 6, 6}, {20, 20, 23, 23}, {6, 6, 9, 9}, {0, 0, 9, 7}};
  std::vector<std::vector<size_t>> got = commutingBatches(b, 32, 32, 1);
  std::vector<std::vector<size_t>> want = {{0, 2}, {1}, {3}, {4}};
  check(got == want, "commuting batches: each box after its earlier overlapping ones (A,C | B | D | E)");
  std::vector<std::vector<size_t>> coarse = commutingBatches(b, 32, 32, 8);
  check(coarse.size() >= got.size() && coarse[0].front() == 0,
        "commuting batches, coarse cells: never fewer batches, conservative");
}

// pd37route: the commuting DAG's order: the dependency graph runs every position after each earlier
// position whose box overlaps it (4 threads; each start and finish takes a
// ticket from one counter), on 300 random boxes; and runs every position.
inline void testCommutingDagOrder() {
  unsigned st = 99;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  std::vector<NetBox> b;
  for (int i = 0; i < 300; ++i) {
    int x = rnd(60), y = rnd(60);
    b.push_back({x, y, std::min(63, x + rnd(10)), std::min(63, y + rnd(10))});
  }
  std::atomic<int> ticket{0};
  std::vector<int> start(b.size(), -1), finish(b.size(), -1);
  runCommutingDag(b, 64, 64, 4, 4, [&](size_t k) {
    start[k] = ticket.fetch_add(1);
    volatile double sink = 0;
    for (int r = 0; r < 2000; ++r) {
      sink = sink + r;
    }
    finish[k] = ticket.fetch_add(1);
  });
  bool all = true, ordered = true;
  for (size_t i = 0; i < b.size(); ++i) {
    all = all && start[i] >= 0 && finish[i] > start[i];
    for (size_t j = i + 1; j < b.size(); ++j) {
      bool overlap = b[i].x0 <= b[j].x1 && b[j].x0 <= b[i].x1 && b[i].y0 <= b[j].y1 && b[j].y0 <= b[i].y1;
      if (overlap) {
        ordered = ordered && finish[i] < start[j];
      }
    }
  }
  check(all, "commuting DAG: every position runs once");
  check(ordered, "commuting DAG: each position starts after every earlier overlapping one finished");
}

// pd39route (Part 133): the timing layer bias. Classes from slack (worst
// -1: -0.8 -> 3, -0.5 -> 2, -0.2 -> 1, -0.05 and positive -> 0, NaN -> 0).
// Then layer assignment under the 2024 score on an 8 x 1 grid, layers H V H V,
// one 2-pin net along the row with both pins on layer 0: unbiased it stays on
// layer 0 (no vias); as a class-3 net with layer 2's resistance 1/100 of
// layer 0's and k = 10, the 7 tiles' delay-weighted length (35 on layer 0)
// outweighs two 2-via stacks (16), so it climbs to layer 2.
// testTimingLayerBiasPicksUpperMetal, part 1: the next statements of the test
inline void testTimingLayerBiasPicksUpperMetalPart1() {
  gTiming = TimingLayerModel{};
  gTiming.on = true;
  gTiming.slack = {-1.0f, -0.8f, -0.5f, -0.2f, -0.05f, 0.3f, std::numeric_limits<float>::quiet_NaN()};
  gTiming.relR = {1.0, 1.0, 0.01, 0.01};
  gTiming.k[1] = 1;
  gTiming.k[2] = 5;
  gTiming.k[3] = 10;
}

// testTimingLayerBiasPicksUpperMetal, part 2: the next statements of the test
template <class T0> void testTimingLayerBiasPicksUpperMetalPart2(T0 &worst) {
  check(worst == -1.0 && gTiming.cls == std::vector<uint8_t>({3, 3, 2, 1, 0, 0, 0}),
        "timing classes: slack / worst >= 0.7, 0.4, 0.1 -> 3, 2, 1; near-zero, positive, none -> 0");
  check(gTiming.bias[3][2] == 10 * 0.01 && gTiming.bias[1][0] == 1.0 && gTiming.bias[0][0] == 0.0,
        "timing bias table: k[class] x R_l / R_max");
}

// testTimingLayerBiasPicksUpperMetal, part 3: the next statements of the test
template <class T0> void testTimingLayerBiasPicksUpperMetalPart3(T0 &g) {
  gScore = ScoreModel{};
  gScore.on = true;
  gScore.w = {1, 1, 1, 1};
  gScore.unitVia = 4;
  gScore.unitLength = 0.5;
  gScore.capH.assign(g.hCount(), 5.0);
  gScore.capV.assign(g.vCount(), 5.0);
  gScore.xPitch.assign(g.nx - 1, 1);
  gScore.yPitch.assign(std::max(1, g.ny - 1), 1);
}

// testTimingLayerBiasPicksUpperMetal, part 4: the next statements of the test
template <class T0, class T1> void testTimingLayerBiasPicksUpperMetalPart4(T0 &legs, T1 &t) {
  splitToUnitEdges(legs, t);
}

// testTimingLayerBiasPicksUpperMetal, part 5: the next statements of the test
template <class T0, class T1> void testTimingLayerBiasPicksUpperMetalPart5(T0 &t, T1 &pr) {
  for (size_t u = 0; u < t.nodes.size(); ++u) {
    if (t.nodes[u].x == 0 || t.nodes[u].x == 7) {
      pr[u] = {0, 0};
    }
  }
}

// testTimingLayerBiasPicksUpperMetal, part 6: the gate: layer 2 full (10 half tracks used of 2 x 5 on every tile)
template <class T0, class T1, class T2, class T3, class T4> void testTimingLayerBiasPicksUpperMetalPart6(T0 &g, T1 &ru, T2 &t, T3 &built, T4 &assign) {
  check(built && t.edges.size() == 7, "timing fixture: a 7-edge row (sanity)");
  check(assign(nullptr) == std::set<int>{0}, "timing bias off: the net stays on its pins' layer 0");
  check(assign(gTiming.bias[3].data()) == std::set<int>{2},
        "timing bias, class 3: the net climbs to the low-resistance layer 2");
  check(assign(gTiming.bias[1].data()) == std::set<int>{0},
        "timing bias, class 1 (k = 1: 3.5 on layer 0 < 16 in vias): it stays on layer 0");
  // the gate: layer 2 full (10 half tracks used of 2 x 5 on every tile)
  for (int x = 0; x < 7; ++x) {
    ru.h[g.hIndex(x, 0, 2)] = 10;
  }
  tLayerBiasMax = gTiming.k[3];
  check(assign(gTiming.bias[3].data()) == std::set<int>{2},
        "timing bias, ungated: class 3 still climbs onto the full layer 2 (overflow)");
  gTiming.gate = true;
  tLayerBiasMax = gTiming.k[3];
  check(assign(gTiming.bias[3].data()) == std::set<int>{0},
        "timing bias, gated: no resistance advantage on a full edge, so it stays on layer 0");
  for (int x = 0; x < 7; ++x) {
    ru.h[g.hIndex(x, 0, 2)] = 0;
  }
  check(assign(gTiming.bias[3].data()) == std::set<int>{2}, "timing bias, gated, layer 2 with room: it climbs");
  tLayerBiasMax = 0;
  gTiming.gate = false;
}

// testTimingLayerBiasPicksUpperMetal, part 7: class 3: timing 10 x R, power 2 x C. Net 0 (x 0.375): 3.75 + 2, 0.0375 + 1; net 3 (x 8): 80 + 2, 0.8 + 1
inline void testTimingLayerBiasPicksUpperMetalPart7() {
  { // Part 205: the benefit weight -- per classed net, the timing term only, bounded, median net unchanged
    TimingLayerModel tb;
    tb.on = true;
    tb.slack = {-1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 0.5f};
    tb.relR = {1.0, 0.01};
    tb.relC = {1.0, 0.5};
    tb.k[1] = 1, tb.k[2] = 5, tb.k[3] = 10;
    tb.kp = 2;
    tb.classify();
    tb.hpwl = {0, 4, 10, 40, 4000, 1000};
    tb.sinks = {1, 1, 1, 4, 60, 30};
    tb.benefitG = 1, tb.benefitM = 8, tb.benefitP = 6, tb.benefitQ = 0.5;
    tb.setBenefit(); // W = 6, 10, 16, 256, 261600 (the unclassed net has none); median (of five) 16
    check(tb.mult.size() == 6 && tb.benefitRef == 16 && tb.mult[2] == 1.0f && std::fabs(tb.mult[0] - 0.375f) < 1e-6 &&
              tb.mult[3] == 8.0f && tb.mult[4] == 8.0f && tb.mult[5] == 1.0f && tb.benefitHi == 2 && tb.benefitLo == 0,
          "benefit weight: (W / median)^g within [1/M, M] for classed nets, 1 for the rest");
    {
      TimingLayerModel u = tb;
      u.benefitQ = -1;
      u.setBenefit();
      double sum = 0, len = 0;
      for (size_t i = 0; i < 5; ++i) {
        sum += u.mult[i] * (u.hpwl[i] + 1.0);
        len += u.hpwl[i] + 1.0;
      }
      check(std::fabs(sum / len - 1.0) < 1e-4 && u.mult[0] < 1.0f && u.mult[4] > u.mult[0] && u.mult[5] == 1.0f,
            "benefit weight at an unchanged total pull: the wire-weighted mean multiplier is 1 (" +
                std::to_string(sum / len) + "), short nets below 1");
    }
    TimingLayerModel keep = gTiming;
    gTiming = tb;
    Net a, b;
    a.id = 0;
    b.id = 3;
    double ra0, ra1, rb0, rb1;
    {
      LayerBiasScope sa(&a);
      ra0 = tLayerBias[0], ra1 = tLayerBias[1];
    }
    {
      LayerBiasScope sb(&b);
      rb0 = tLayerBias[0], rb1 = tLayerBias[1];
    }
    // class 3: timing 10 x R, power 2 x C. Net 0 (x 0.375): 3.75 + 2, 0.0375 + 1; net 3 (x 8): 80 + 2, 0.8 + 1
    check(std::fabs(ra0 - 5.75) < 1e-9 && std::fabs(ra1 - 1.0375) < 1e-9 && std::fabs(rb0 - 82.0) < 1e-9 &&
              std::fabs(rb1 - 1.8) < 1e-9,
          "benefit weight: a net's row is its multiplier x the timing term plus the unscaled power term");
    gTiming.benefitG = 0;
    gTiming.setBenefit();
    {
      LayerBiasScope sb(&b);
      check(gTiming.mult.empty() && tLayerBias == gTiming.bias[3].data(), "benefit weight off: the class's own row");
    }
    gTiming = keep;
  }
}

// testTimingLayerBiasPicksUpperMetal, part 8: timing term unchanged; a net with its own row (PD39ROUTE_TIMING_ROWS) keeps that row; off: the class's own row
inline void testTimingLayerBiasPicksUpperMetalPart8() {
  { // Part 245: PD39ROUTE_POWER_MULT -- the power term of a net's class row times its multiplier (0 allowed), the
    // timing term unchanged; a net with its own row (PD39ROUTE_TIMING_ROWS) keeps that row; off: the class's own row
    TimingLayerModel tp;
    tp.on = true;
    tp.slack = {-1.0f, 0.5f, 0.5f, 0.5f};
    tp.relR = {1.0, 0.01};
    tp.relC = {1.0, 0.5};
    tp.k[3] = 10;
    tp.kp = 2;
    tp.classify(); // net 0 class 3 (10 x R + 2 x C), nets 1-3 class 0 (2 x C)
    TimingLayerModel keep = gTiming;
    gTiming = tp;
    Net n0, n1, n2, n3;
    n0.id = 0, n1.id = 1, n2.id = 2, n3.id = 3;
    auto rowOf = [](const Net &n, double &r0, double &r1, double &mx) {
      LayerBiasScope s(&n);
      r0 = tLayerBias ? tLayerBias[0] : -1, r1 = tLayerBias ? tLayerBias[1] : -1, mx = tLayerBiasMax;
    };
    double a0, a1, am, b0, b1, bm, c0, c1, cm;
    {
      LayerBiasScope s(&n1);
      check(tLayerBias == gTiming.bias[0].data(), "power multiplier off: the class's own row");
    }
    std::vector<float> pm;
    size_t listed = 0;
    std::string err;
    const std::string pf = "/tmp/pd39_selftest_pmult_" + std::to_string(static_cast<long>(getpid())) + ".txt";
    {
      std::ofstream f(pf);
      f << "# net multiplier\n0 0.5\n1 0\n2 3\n";
    }
    check(loadTimingMult(pf, 4, pm, listed, err, true) && listed == 3 && pm[1] == 0.0f && pm[3] == 1.0f,
          "power multiplier file: 0 accepted, an unlisted net keeps 1");
    {
      std::vector<float> tm;
      // Load first, then build the message: in one call, the order the two arguments are evaluated is unspecified
      // (g++ built the message before the load filled err, clang after), and the error names a per-process temp path.
      const bool refused = !loadTimingMult(pf, 4, tm, listed, err);
      check(refused, "the timing multiplier file still refuses 0" + (refused ? std::string() : " (" + err + ")"));
      std::ofstream f(pf);
      f << "0 -1\n";
    }
    check(!loadTimingMult(pf, 4, pm, listed, err, true), "power multiplier file: a negative multiplier is refused");
    std::remove(pf.c_str());
    gTiming.pmult = {0.5f, 0.0f, 3.0f, 1.0f};
    rowOf(n0, a0, a1, am);
    rowOf(n1, b0, b1, bm);
    rowOf(n2, c0, c1, cm);
    // net 0: 10 + 0.5 x 2 x 1 = 11, 0.1 + 0.5 x 2 x 0.5 = 0.6; net 1: 0, 0; net 2: 6, 3
    check(std::fabs(a0 - 11.0) < 1e-9 && std::fabs(a1 - 0.6) < 1e-9 && std::fabs(am - 11.0) < 1e-9 && b0 == 0.0 &&
              b1 == 0.0 && bm == 0.0 && std::fabs(c0 - 6.0) < 1e-9 && std::fabs(c1 - 3.0) < 1e-9 && cm == 6.0,
          "power multiplier: a net's row is its timing term plus multiplier x kp x C_l / max C");
    {
      LayerBiasScope s(&n3);
      check(tLayerBias == gTiming.bias[0].data(), "power multiplier 1: the class's own row");
    }
    gTiming.rowOf = {-1, -1, 0, -1};
    gTiming.rowVals = {7.0, 8.0};
    gTiming.rowL = 2;
    rowOf(n2, c0, c1, cm);
    check(c0 == 7.0 && c1 == 8.0, "power multiplier: a net with its own row keeps it as given");
    gTiming = keep;
  }
}

// testTimingLayerBiasPicksUpperMetal, part 9: the next statements of the test
inline void testTimingLayerBiasPicksUpperMetalPart9() {
  gTiming.slack = {-100.0f, -1.0f, -0.95f, -0.85f, -0.75f, -0.65f, -0.5f, -0.45f, -0.35f, -0.25f, -0.15f, 0.5f};
  gTiming.refQ = -1;
  gTiming.classify();
  check(gTiming.counts[1] + gTiming.counts[2] == 0 && gTiming.counts[3] == 1,
        "timing classes against the worst: an outlier leaves every other net unclassed");
  gTiming.refQ = 0.1;
}

// testTimingLayerBiasPicksUpperMetal, part 10: the power term: an unclassed net, layer 2's capacitance 0.3 of the
template <class T0, class T1> void testTimingLayerBiasPicksUpperMetalPart10(T0 &assign, T1 &ref) {
  check(ref == -1.0 && gTiming.cls[0] == 3 && gTiming.cls[1] == 3 && gTiming.cls[4] == 3 && gTiming.cls[5] == 2 &&
            gTiming.cls[7] == 2 && gTiming.cls[8] == 1 && gTiming.cls[10] == 1 && gTiming.cls[11] == 0,
        "timing classes against the 0.1 quantile (-1): -0.75 and worse 3, -0.65 .. -0.45 2, -0.35 .. -0.15 1");
  // the power term: an unclassed net, layer 2's capacitance 0.3 of the
  // most; kp = 10 makes 7 tiles of layer 0 cost 35 more vs 10.5 more on
  // layer 2, 24.5 > the vias' 16: it climbs; kp = 2 (4.9 < 16) it stays
  gTiming.refQ = -1;
  gTiming.relR.clear();
  gTiming.relC = {1.0, 1.0, 0.3, 0.3};
  gTiming.k[1] = gTiming.k[2] = gTiming.k[3] = 0;
  gTiming.slack = {0.5f};
  gTiming.kp = 10;
  gTiming.classify();
  check(gTiming.rowOn[0] && gTiming.bias[0][2] == 3.0, "power term: every net's row is k_p x C_l / max C");
  check(assign(gTiming.bias[0].data()) == std::set<int>{2}, "power term, kp 10: an unclassed net moves to low-C layer 2");
  gTiming.kp = 2;
  gTiming.classify();
  check(assign(gTiming.bias[0].data()) == std::set<int>{0}, "power term, kp 2: it stays on layer 0");
  // the calibration floor: k3 9.8 -> 50, the classes scaled together; k3
  // already above the floor, or no timing bias, untouched
  gTiming.k[1] = 2.45, gTiming.k[2] = 4.9, gTiming.k[3] = 9.8;
  gTiming.kMin = 50;
  gTiming.applyFloor();
}

// testTimingLayerBiasPicksUpperMetal, part 11: the next statements of the test
template <class T0, class T1, class T2> void testTimingLayerBiasPicksUpperMetalPart11(T0 &saved, T1 &savedS, T2 &floorOk) {
  gTiming.k[1] = 40, gTiming.k[2] = 80, gTiming.k[3] = 160;
  gTiming.applyFloor();
  floorOk = floorOk && gTiming.k[3] == 160;
  gTiming.k[1] = gTiming.k[2] = gTiming.k[3] = 0;
  gTiming.applyFloor();
  floorOk = floorOk && gTiming.k[3] == 0;
  check(floorOk, "timing floor: k3 below the floor is raised to it (classes together); above it, or zero, unchanged");
  gTiming = saved;
  gScore = savedS;
}

inline void testTimingLayerBiasPicksUpperMetal() {
  TimingLayerModel saved = gTiming;
  ScoreModel savedS = gScore;
  testTimingLayerBiasPicksUpperMetalPart1();
  double worst = gTiming.classify();
  testTimingLayerBiasPicksUpperMetalPart2(worst);
  Design d = parse("pd39route_selftest_timing.gr", "grid 8 1 4\nvertical capacity 0 10 0 10\n"
                                                    "horizontal capacity 10 0 10 0\nminimum width 1 1 1 1\n"
                                                    "minimum spacing 0 0 0 0\nvia spacing 0 0 0 0\n0 0 10 10\n"
                                                    "num net 1\nn0 0 2 1\n5 5 1\n75 5 1\n0\n");
  const RoutingGrid &g = d.grid;
  testTimingLayerBiasPicksUpperMetalPart3(g);
  RealLayerPlan lp(g);
  RealUsage ru(g);
  RealViaUsage rvu(g);
  std::vector<int> viaCap = viaCapacityPerLayerPair(g);
  std::vector<Seg> segs = {{0, 0, 0, 7, 0, 0}};
  NetTree legs, t;
  bool built = buildNetTree(segs, legs);
  testTimingLayerBiasPicksUpperMetalPart4(legs, t);
  std::vector<std::pair<int, int>> pr(t.nodes.size(), {-1, -1});
  testTimingLayerBiasPicksUpperMetalPart5(t, pr);
  auto assign = [&](const double *bias) {
    tLayerBias = bias;
    std::vector<int> edgeLayer;
    int rootLayer = 0;
    std::vector<std::pair<int, int>> nsr;
    bool ok = layerAssignDP({g, ru, rvu, viaCap, lp, 1, t, 1.0, nullptr, nullptr, nullptr,
                            /*nthuCost=*/true, &pr}, {edgeLayer, rootLayer, nsr});
    tLayerBias = nullptr;
    std::set<int> layers(edgeLayer.begin(), edgeLayer.end());
    return ok ? layers : std::set<int>{-1};
  };
  testTimingLayerBiasPicksUpperMetalPart6(g, ru, t, built, assign);
  testTimingLayerBiasPicksUpperMetalPart7();
  testTimingLayerBiasPicksUpperMetalPart8();
  testTimingLayerBiasPicksUpperMetalPart9();
  double ref = gTiming.classify();
  testTimingLayerBiasPicksUpperMetalPart10(assign, ref);
  bool floorOk = std::fabs(gTiming.k[3] - 50) < 1e-9 && std::fabs(gTiming.k[1] - 12.5) < 1e-9;
  testTimingLayerBiasPicksUpperMetalPart11(saved, savedS, floorOk);
}

// pd39route (Part 135): the Lagrangian step (over capacity: up by alpha x relative excess; under: down,
// never below 0), its cost term (lambda x demand, nothing without multipliers), the portfolio's variant
// parser and pick (least overflow, then wire, then earliest), and on the three-nets-on-one-row fixture:
// the region stage with multipliers still reaches zero with every net connected, and a portfolio of
// variants keeps the best of what each variant reaches on its own.
// testLagrangeAndPortfolio, part 1: the next statements of the test
template <class T0, class T1, class T2> void testLagrangeAndPortfolioPart1(T0 &lam, T1 &use, T2 &cap) {
  advanceLagrange(lam, use, cap, 1.0);
  check(std::fabs(lam[0] - 0.2) < 1e-12 && lam[1] == 0.0 && lam[2] == 0.0,
        "Lagrangian step: +0.2 on an edge 20% over; down to 0 (not below) on edges under capacity");
}

// testLagrangeAndPortfolio, part 2: the next statements of the test
template <class T0, class T1> void testLagrangeAndPortfolioPart2(T0 &rs, T1 &err) {
  check(applyRegionVariant("vcap=0,boxcap=150,lagr=0.5,rounds=40", rs, err) && rs.vcapTracks == 0 &&
            rs.boxCap == 150 && rs.lagrange == 0.5 && rs.rounds == 40,
        "portfolio variant parse: vcap, boxcap, lagr, rounds");
  check(!applyRegionVariant("vcap=-1", rs, err) && !applyRegionVariant("bogus=1", rs, err) &&
            !applyRegionVariant("rounds=0", rs, err) && !applyRegionVariant("vcap", rs, err) &&
            !applyRegionVariant("boxinit=1.5", rs, err),
        "portfolio variant parse: negative, unknown key, zero rounds, missing value, fractional integer refused");
}

// testLagrangeAndPortfolio, part 3: Part 165: a variant's batched rounds take the machine's cores over the variants still running, at most
template <class T0> void testLagrangeAndPortfolioPart3(T0 &pr) {
  pr[0].overflow = 5, pr[0].wire = 100;
  pr[1].overflow = 3, pr[1].wire = 120;
  pr[2].overflow = 3, pr[2].wire = 110;
  check(pickPortfolio(pr) == 2, "portfolio pick: least overflow, then least wire");
  pr[2].wire = 120;
  check(pickPortfolio(pr) == 1, "portfolio pick: a full tie goes to the earliest");
  {
    // Part 165: a variant's batched rounds take the machine's cores over the variants still running, at most
    // PD37ROUTE_THREADS, and get more as the others finish; outside a portfolio, PD37ROUTE_THREADS.
    const int savedT = gThreads;
    gThreads = 8;
    ThreadShare sh;
    ThreadShare *const savedS = tShare;
    const int none = batchThreads();
    tShare = &sh;
    sh.running.store(3);
    const int three = batchThreads();
    sh.running.store(1);
    const int one = batchThreads();
    tShare = savedS;
    gThreads = savedT;
    const int c = shareCores();
    check(none == 8 && three == std::max(1, std::min(8, c / 3)) && one == std::min(8, c) && one >= three,
          "portfolio thread share: cores / variants running, at most the thread setting, more as variants finish");
  }
}

// testLagrangeAndPortfolio, part 4: the next statements of the test
template <class T0> void testLagrangeAndPortfolioPart4(T0 &lr) {
  lr.enabled = true;
  lr.lagrange = 0.5;
}

// testLagrangeAndPortfolio, part 5: the next statements of the test
template <class T0, class T1, class T2> void testLagrangeAndPortfolioPart5(T0 &nl, T1 &rl, T2 &conn) {
  for (const RoutedNet &rn : nl) {
    conn = conn && segsConnected(rn.segs);
  }
  check(rl.after == 0 && conn, "region stage with multipliers: zero overflow, every net connected");
}

// testLagrangeAndPortfolio, part 6: the next statements of the test
template <class T0> void testLagrangeAndPortfolioPart6(T0 &one) {
  one.enabled = true;
  one.rounds = 1;
}

// testLagrangeAndPortfolio, part 7: the next statements of the test
template <class T0> void testLagrangeAndPortfolioPart7(T0 &noRefine) {
  noRefine.enabled = false;
}

// testLagrangeAndPortfolio, part 8: the next statements of the test
inline void testLagrangeAndPortfolioPart8() {
  gPortfolio = {"rounds=60"};
}

// testLagrangeAndPortfolio, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void testLagrangeAndPortfolioPart9(T0 &d, T1 &one, T2 &noRefine, T3 &ra, T4 &saved, T5 &np, T6 &fr) {
  runPathA(d, np, one, noRefine, false, fr);
  gPortfolio = saved;
  check(fr.portfolio.size() == 2 && fr.portfolio[0].overflow == ra.after &&
            fr.portfolioPick == (ra.after > 0 ? 1u : 0u) &&
            totalOverflow(d.grid, usageFromCharges(d.grid, np)) == fr.portfolio[fr.portfolioPick].overflow,
        "portfolio: variant 0 matches the stage run alone, and the kept routes are the best variant's");
}

inline void testLagrangeAndPortfolio() {
  std::vector<double> lam = {0.0, 0.5, 0.1};
  std::vector<int> use = {12, 5, 5}, cap = {10, 10, 10};
  testLagrangeAndPortfolioPart1(lam, use, cap);
  RegionSettings rs;
  std::string err;
  testLagrangeAndPortfolioPart2(rs, err);
  std::vector<PortfolioResult> pr(3);
  testLagrangeAndPortfolioPart3(pr);
  Design d = parse("pd39route_selftest_lagrange.gr", kThreeOnOneRowGr);
  auto fresh = [&]() {
    std::vector<RoutedNet> nets(3);
    for (int i = 0; i < 3; ++i) {
      nets[i].net = &d.nets[i];
      nets[i].segs = {{0, 1, 0, 7, 1, 0}};
    }
    prepareFor2DRefine(d, nets);
    return nets;
  };
  RegionSettings lr;
  testLagrangeAndPortfolioPart4(lr);
  std::vector<RoutedNet> nl = fresh();
  RegionReport rl = regionNegotiate(d, nl, lr, false);
  bool conn = true;
  testLagrangeAndPortfolioPart5(nl, rl, conn);
  RegionSettings one;
  testLagrangeAndPortfolioPart6(one);
  RefineSettings noRefine;
  testLagrangeAndPortfolioPart7(noRefine);
  std::vector<RoutedNet> alone = fresh();
  RegionReport ra = regionNegotiate(d, alone, one, false);
  std::vector<std::string> saved = gPortfolio;
  testLagrangeAndPortfolioPart8();
  std::vector<RoutedNet> np = fresh();
  FallbackReport fr;
  testLagrangeAndPortfolioPart9(d, one, noRefine, ra, saved, np, fr);
}

// pd39route (Part 134): the routed-slack file: listed nets get their value, the rest none; a bad
// index, a non-number or a trailing field is refused.
inline void testSlackOverrideFile() {
  const std::string path = "pd39route_selftest_slack.txt";
  auto write = [&](const char *text) {
    std::ofstream f(path);
    f << text;
  };
  std::vector<float> v;
  std::string err;
  write("# routed slack\n0 -2.5e-10\n3 1e-11\n");
  bool ok = loadSlackOverride(path, 4, v, err) && v.size() == 4 && v[0] == -2.5e-10f && v[1] != v[1] &&
            v[2] != v[2] && v[3] == 1e-11f;
  write("4 -1e-10\n");
  bool badIdx = !loadSlackOverride(path, 4, v, err);
  write("1 x\n");
  bool badNum = !loadSlackOverride(path, 4, v, err);
  write("1 -1e-10 extra\n");
  bool badExtra = !loadSlackOverride(path, 4, v, err);
  std::remove(path.c_str());
  check(ok, "routed slack file: listed nets get their slack, unlisted none");
  check(badIdx && badNum && badExtra, "routed slack file: an index out of range, a non-number, a trailing field refused");
}

// Part 210: the price-seed file: listed edges get their price, the rest 0; a bad direction, an edge off the grid,
// a negative or non-finite price, or a trailing field is refused; a seeded edge's present-demand cost rises by
// scale x price x amount, an unseeded one is unchanged.
inline void testPriceSeed() {
  RoutingGrid g;
  g.nx = 4;
  g.ny = 3;
  g.nLayers = 1;
  const std::string path = "pd39route_selftest_seed.txt";
  auto write = [&](const char *text) {
    std::ofstream f(path);
    f << text;
  };
  std::vector<float> h, v;
  std::string err;
  size_t listed = 0;
  write("# seed\nH 2 1 0.5\nV 3 1 2\n");
  bool ok = loadPriceSeed(path, g, h, v, listed, err) && h.size() == 9 && v.size() == 8 && listed == 2 &&
            h[g.hIndex(2, 1, 0)] == 0.5f && v[g.vIndex(3, 1, 0)] == 2.0f && h[0] == 0.0f;
  bool bad = true;
  for (const char *text : {"H 3 0 1\n", "V 0 2 1\n", "D 0 0 1\n", "H 0 0 -1\n", "H 0 0 nan\n", "H 0 0 1 x\n",
                           "H -1 0 1\n", "H 0 0\n"}) {
    write(text);
    bad = bad && !loadPriceSeed(path, g, h, v, listed, err);
  }
  std::remove(path.c_str());
  check(ok, "price seed file: listed edges get their price, the rest 0");
  check(bad, "price seed file: off-grid edges, a bad direction, a negative / NaN price, a trailing or missing field refused");
  // the cost seam: a seeded edge pays scale x price x amount more, an unseeded one nothing
  Design d = parse("pd1route_selftest_basic.gr", kBasicGr);
  const RoutingGrid &gb = d.grid;
  Prices pr(gb);
  Usage u(gb);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  const size_t eh = gb.hIndex(1, 0, 0), eh2 = gb.hIndex(0, 0, 0), ev = gb.vIndex(0, 0, 0);
  const double h0 = wireCostH(pr, eh, 2), h20 = wireCostH(pr, eh2, 2), v0 = wireCostV(pr, ev, 2);
  gSeedH.assign(u.h.size(), 0.0f);
  gSeedV.assign(u.v.size(), 0.0f);
  gSeedH[eh] = 0.25f;
  gSeedV[ev] = 1.0f;
  gSeedScale = 4.0;
  const long long reads = gSeedReads.load();
  const double h1 = wireCostH(pr, eh, 2), h21 = wireCostH(pr, eh2, 2), v1 = wireCostV(pr, ev, 2);
  // the trace counts in per-thread blocks of 1024 and flags any read (Part 268)
  const bool counted = gSeedAny.load() && gSeedReads.load() >= reads && countTotal(gSeedReads, gSeedAny) > 0;
  gSeedH.clear();
  gSeedV.clear();
  gSeedScale = 1.0;
  check(std::fabs(h1 - (h0 + 2.0)) < 1e-12 && std::fabs(v1 - (v0 + 8.0)) < 1e-12 && h21 == h20 && counted,
        "price seed: a seeded edge's cost rises by scale x price x amount (h +2, v +8), an unseeded one is unchanged");
  check(wireCostH(pr, eh, 2) == h0, "price seed off: the cost is the inherited one exactly");
}

// pd39route (Part 212): PD39ROUTE_SKIP_GIANT -- dropGiantNets removes exactly the nets above kGiantNetPins and
// records their ids, and a PD3ROUTE_LA_FROM route that still holds a dropped net has that block skipped (not a
// failure) while every other net is read as before.
// Part 264: the dynamic programs' covered-layer masks are 64 bits, so a design with more layers stops at input
// (a broken input that must fail), and one at the limit passes.
inline void testLayerCountLimit() {
  RoutingGrid g;
  g.nLayers = kMaxLayers;
  bool okAtLimit = true;
  bool refused = false;
  std::string msg;
  const bool was = gr_io::failThrows();
  gr_io::failThrows() = true;
  try {
    checkLayerCount(g);
  } catch (const gr_io::Failure &) {
    okAtLimit = false;
  }
  g.nLayers = kMaxLayers + 1;
  try {
    checkLayerCount(g);
  } catch (const gr_io::Failure &e) {
    refused = true;
    msg = e.what();
  }
  gr_io::failThrows() = was;
  check(okAtLimit && refused && msg.find("65 layers") != std::string::npos,
        "layer count: 64 layers accepted, 65 refused at input (" + msg + ")");
}
