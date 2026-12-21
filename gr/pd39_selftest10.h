// pd39_selftest10.h -- part 10 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// testLowMemFallbackMatchesLambdaRun: the body of the helper run of testLowMemFallbackMatches.
template <class T0, class T1, class T2, class T3> auto testLowMemFallbackMatchesLambdaRun(T0 &gr, T1 &region, T2 &refine, T3 &rs, bool lowMem, long long aMax, FallbackReport &fr, std::vector<std::vector<Seg>> &out) {
  bool saved = gLowMem;
  gLowMem = lowMem;
  Design d = parse("pd35route_selftest_lowmem.gr", gr);
  std::vector<RoutedNet> nets(4);
  for (int i = 0; i < 4; ++i) {
    nets[i].net = &d.nets[i];
  }
  nets[0].segs = {{0, 1, 0, 0, 0, 0}, {0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 1, 0}};
  nets[1].segs = {{10, 1, 0, 10, 0, 0}, {10, 0, 0, 15, 0, 0}, {15, 0, 0, 15, 1, 0}};
  nets[2].segs = {{10, 3, 0, 15, 3, 0}};
  nets[3].segs = {{10, 3, 0, 15, 3, 0}};
  prepareFor2DRefine(d, nets);
  fr = reclaimWithFallback(d, nets, rs, region, refine, false, false, aMax);
  out.clear();
  for (const RoutedNet &rn : nets) {
    out.push_back(rn.segs);
  }
  gLowMem = saved;
}

// testLowMemFallbackMatches, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void testLowMemFallbackMatchesPart4(T0 &run, T1 &sameSegs, T2 &f0, T3 &f1, T4 &s0, T5 &s1) {
  run(false, 0, f0, s0);
  run(true, 0, f1, s1);
  check(f1.ranB && f1.tookB == f0.tookB && f1.overflowA == f0.overflowA && f1.wireB == f0.wireB && sameSegs(s0, s1),
        "low-memory fallback, B runs: same choice and the same kept routes");
}

// testLowMemFallbackMatchesLambdaRunRow: the body of the helper runRow of testLowMemFallbackMatches.
template <class T0, class T1, class T2, class T3> auto testLowMemFallbackMatchesLambdaRunRow(T0 &region, T1 &refine, T2 &rs, T3 &row, bool lowMem, FallbackReport &fr, std::vector<std::vector<Seg>> &out) {
  bool saved = gLowMem;
  gLowMem = lowMem;
  Design d = parse("pd35route_selftest_lowmem_row.gr", row);
  std::vector<RoutedNet> nets(3);
  for (int i = 0; i < 3; ++i) {
    nets[i].net = &d.nets[i];
    nets[i].segs = {{0, 0, 0, 7, 0, 0}};
  }
  prepareFor2DRefine(d, nets);
  fr = reclaimWithFallback(d, nets, rs, region, refine, false, false, 10);
  out.clear();
  for (const RoutedNet &rn : nets) {
    out.push_back(rn.segs);
  }
  gLowMem = saved;
}

// testLowMemFallbackMatches, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void testLowMemFallbackMatchesPart5(T0 &sameSegs, T1 &s0, T2 &s1, T3 &runRow, T4 &g0, T5 &g1) {
  runRow(false, g0, s0);
  runRow(true, g1, s1);
  check(!g1.ranB && !g1.tookB && g1.overflowA == g0.overflowA && g1.overflowA > 10 && sameSegs(s0, s1),
        "low-memory fallback, A above the threshold: B never runs, the same A kept");
}

// testLowMemFallbackMatches, part 6: the next statements of the test
void testLowMemFallbackMatchesPart6() {
  gPortfolio = {"lagr=0.2", "rounds=3"};
}

// testLowMemFallbackMatches, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void testLowMemFallbackMatchesPart7(T0 &sameSegs, T1 &s0, T2 &s1, T3 &runRow, T4 &p0, T5 &p1, T6 &p2, T7 &p3, T8 &s2, T9 &s3) {
  gPortfolioAfter = false;
  runRow(false, p0, s0);
  runRow(true, p1, s1);
  gPortfolioAfter = true;
  runRow(false, p2, s2);
  runRow(true, p3, s3);
  check(p1.portfolio.size() == 3 && p0.portfolio.size() == 3 && p1.portfolioPick == p0.portfolioPick &&
            p1.overflowA == p0.overflowA && sameSegs(s0, s1),
        "low-memory fallback with a portfolio: every variant runs, the same pick and routes");
}

// testLowMemFallbackMatches, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void testLowMemFallbackMatchesPart8(T0 &sameSegs, T1 &s0, T2 &p0, T3 &p2, T4 &p3, T5 &s2, T6 &s3, T7 &sameRes) {
  for (size_t i = 0; sameRes && i < 3; ++i) {
    sameRes = p2.portfolio[i].overflow == p0.portfolio[i].overflow && p2.portfolio[i].wire == p0.portfolio[i].wire &&
              p3.portfolio[i].overflow == p0.portfolio[i].overflow && p3.portfolio[i].wire == p0.portfolio[i].wire;
  }
  check(sameRes && p2.portfolioPick == p0.portfolioPick && p3.portfolioPick == p0.portfolioPick &&
            !p2.portfolioSkipped && sameSegs(s0, s2) && sameSegs(s0, s3),
        "gated portfolio, A above the threshold: the same variant results, pick and routes as always-on");
}

// testLowMemFallbackMatches, part 9: Part 168: the speculative portfolio -- variants started beside path A -- gives the gated portfolio's
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void testLowMemFallbackMatchesPart9(T0 &run, T1 &q0, T2 &q1, T3 &q2, T4 &t0, T5 &t1, T6 &t2) {
  gPortfolio = {};
  run(false, 0, q0, t0);
  gPortfolio = {"lagr=0.2", "rounds=3"};
  run(false, 0, q1, t1);
  run(true, 0, q2, t2);
  // Part 168: the speculative portfolio -- variants started beside path A -- gives the gated portfolio's
  // results exactly: above the threshold the same variant results, pick and routes; at it, the variants are
  // cancelled and the no-portfolio routes kept.
  gPortfolioSpec = true;
}

// testLowMemFallbackMatches, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void testLowMemFallbackMatchesPart10(T0 &run, T1 &runRow, T2 &v0, T3 &v1, T4 &w1, T5 &w2, T6 &sv0, T7 &sv1, T8 &tw1, T9 &tw2) {
  runRow(false, v0, sv0);
  runRow(true, v1, sv1);
  run(false, 0, w1, tw1);
  run(true, 0, w2, tw2);
  gPortfolioSpec = false;
}

// testLowMemFallbackMatches, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void testLowMemFallbackMatchesPart11(T0 &sameSegs, T1 &s0, T2 &p0, T3 &q0, T4 &t0, T5 &v0, T6 &v1, T7 &w1, T8 &w2, T9 &sv0, T10 &sv1, T11 &tw1, T12 &tw2, T13 &sameSpec) {
  for (size_t i = 0; sameSpec && i < 3; ++i) {
    sameSpec = v0.portfolio[i].overflow == p0.portfolio[i].overflow && v0.portfolio[i].wire == p0.portfolio[i].wire &&
               v1.portfolio[i].overflow == p0.portfolio[i].overflow && v1.portfolio[i].wire == p0.portfolio[i].wire;
  }
  check(sameSpec && v0.portfolioPick == p0.portfolioPick && v1.portfolioPick == p0.portfolioPick &&
            !v0.portfolioSkipped && !v0.portfolioCancelled && sameSegs(s0, sv0) && sameSegs(s0, sv1),
        "speculative portfolio, A above the threshold: the same variant results, pick and routes as gated");
  check(w1.portfolioSkipped && w1.portfolioCancelled && w2.portfolioCancelled && w1.portfolio.empty() && w1.ranB &&
            w1.tookB == q0.tookB && sameSegs(t0, tw1) && sameSegs(t0, tw2),
        "speculative portfolio, A at the threshold: the variants cancelled, B runs, the no-portfolio routes kept");
}

// testLowMemFallbackMatches, part 12: Part 168: while path A's own variant runs it keeps its full thread share; the variants beside it split the rest.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void testLowMemFallbackMatchesPart12(T0 &run, T1 &sameSegs, T2 &s0, T3 &runRow, T4 &savedPf, T5 &savedAfter, T6 &p0, T7 &q0, T8 &q1, T9 &q2, T10 &t0, T11 &t1, T12 &t2, T13 &sameDelay) {
  for (const double delay : {1e9, 1e-9}) {
    gPortfolioSpec = true;
    gPortfolioDelay = delay;
    FallbackReport x0, x1, y1, y2;
    std::vector<std::vector<Seg>> sx0, sx1, ty1, ty2;
    runRow(false, x0, sx0);
    runRow(true, x1, sx1);
    run(false, 0, y1, ty1);
    run(true, 0, y2, ty2);
    gPortfolioSpec = false;
    gPortfolioDelay = 0.0;
    bool same = x0.portfolio.size() == 3 && x1.portfolio.size() == 3;
    for (size_t i = 0; same && i < 3; ++i) {
      same = x0.portfolio[i].overflow == p0.portfolio[i].overflow && x0.portfolio[i].wire == p0.portfolio[i].wire &&
             x1.portfolio[i].overflow == p0.portfolio[i].overflow && x1.portfolio[i].wire == p0.portfolio[i].wire;
    }
    same = same && x0.portfolioPick == p0.portfolioPick && x1.portfolioPick == p0.portfolioPick &&
           sameSegs(s0, sx0) && sameSegs(s0, sx1) && (delay > 1.0 ? x0.portfolioStartedAt < 0.0 : true);
    const bool atThr = delay > 1.0 ? y1.portfolioNotStarted && y2.portfolioNotStarted && !y1.portfolioCancelled
                                   : y1.portfolioSkipped && (y1.portfolioCancelled || y1.portfolioNotStarted);
    same = same && atThr && y1.portfolio.empty() && y1.ranB && y1.tookB == q0.tookB && sameSegs(t0, ty1) &&
           sameSegs(t0, ty2);
    sameDelay = sameDelay && same;
  }
  check(sameDelay, "PD39ROUTE_PORTFOLIO_DELAY: variants started late or after path A give the same results, pick "
                   "and routes; at the threshold within the delay they never start");
  gPortfolio = savedPf;
  gPortfolioAfter = savedAfter;
  check(q1.portfolioSkipped && q2.portfolioSkipped && q1.portfolio.empty() && q1.ranB && q1.tookB == q0.tookB &&
            sameSegs(t0, t1) && sameSegs(t0, t2),
        "gated portfolio, A at the threshold: no variants run, B runs, the no-portfolio routes kept");
  // Part 168: while path A's own variant runs it keeps its full thread share; the variants beside it split the rest.
  {
    ThreadShare share;
    share.running.store(4);
    share.primary.store(1);
    ThreadShare *const savedShare = tShare;
    tShare = &share;
    tPrimary = true;
    const int own = batchThreads();
    tPrimary = false;
    const int other = batchThreads();
    share.primary.store(0);
    share.running.store(3);
    const int after = batchThreads();
    tShare = savedShare;
    const int cores = shareCores();
    check(own == std::max(1, std::min(gThreads, cores)) &&
              other == std::max(1, std::min(gThreads, (cores - own) / 3)) &&
              after == std::max(1, std::min(gThreads, cores / 3)),
          "thread share: path A's own variant keeps its share beside speculative variants, which split the rest");
  }
}

void testLowMemFallbackMatches() {
  const char *gr = "grid 16 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 4\n"
                   "nA 0 2 1\n5 15 1\n55 15 1\n"
                   "nD 1 2 1\n105 15 1\n155 15 1\n"
                   "nB 2 2 1\n105 35 1\n155 35 1\n"
                   "nC 3 2 1\n105 35 1\n155 35 1\n0\n";
  RegionSettings region;
  testLowMemFallbackMatchesPart1(region);
  RefineSettings refine;
  testLowMemFallbackMatchesPart2(refine);
  ReclaimSettings rs;
  testLowMemFallbackMatchesPart3(rs);
  auto run = [&](bool lowMem, long long aMax, FallbackReport &fr, std::vector<std::vector<Seg>> &out) { return testLowMemFallbackMatchesLambdaRun(gr, region, refine, rs, lowMem, aMax, fr, out); };
  auto sameSegs = [](const std::vector<std::vector<Seg>> &a, const std::vector<std::vector<Seg>> &b) {
    if (a.size() != b.size()) {
      return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i].size() != b[i].size()) {
        return false;
      }
      for (size_t k = 0; k < a[i].size(); ++k) {
        if (a[i][k].x1 != b[i][k].x1 || a[i][k].y1 != b[i][k].y1 || a[i][k].x2 != b[i][k].x2 ||
            a[i][k].y2 != b[i][k].y2 || a[i][k].l1 != b[i][k].l1 || a[i][k].l2 != b[i][k].l2) {
          return false;
        }
      }
    }
    return true;
  };
  FallbackReport f0, f1;
  std::vector<std::vector<Seg>> s0, s1;
  testLowMemFallbackMatchesPart4(run, sameSegs, f0, f1, s0, s1);
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  auto runRow = [&](bool lowMem, FallbackReport &fr, std::vector<std::vector<Seg>> &out) { return testLowMemFallbackMatchesLambdaRunRow(region, refine, rs, row, lowMem, fr, out); };
  FallbackReport g0, g1;
  testLowMemFallbackMatchesPart5(sameSegs, s0, s1, runRow, g0, g1);
  const std::vector<std::string> savedPf = gPortfolio;
  const bool savedAfter = gPortfolioAfter;
  testLowMemFallbackMatchesPart6();
  FallbackReport p0, p1, p2, p3;
  std::vector<std::vector<Seg>> s2, s3;
  testLowMemFallbackMatchesPart7(sameSegs, s0, s1, runRow, p0, p1, p2, p3, s2, s3);
  bool sameRes = p2.portfolio.size() == 3 && p3.portfolio.size() == 3;
  testLowMemFallbackMatchesPart8(sameSegs, s0, p0, p2, p3, s2, s3, sameRes);
  FallbackReport q0, q1, q2;
  std::vector<std::vector<Seg>> t0, t1, t2;
  testLowMemFallbackMatchesPart9(run, q0, q1, q2, t0, t1, t2);
  FallbackReport v0, v1, w1, w2;
  std::vector<std::vector<Seg>> sv0, sv1, tw1, tw2;
  testLowMemFallbackMatchesPart10(run, runRow, v0, v1, w1, w2, sv0, sv1, tw1, tw2);
  bool sameSpec = v0.portfolio.size() == 3 && v1.portfolio.size() == 3;
  testLowMemFallbackMatchesPart11(sameSegs, s0, p0, q0, t0, v0, v1, w1, w2, sv0, sv1, tw1, tw2, sameSpec);
  bool sameDelay = true;
  testLowMemFallbackMatchesPart12(run, sameSegs, s0, runRow, savedPf, savedAfter, p0, q0, q1, q2, t0, t1, t2, sameDelay);
}

// pd36route: the incremental pattern-stage refresh gives exactly the routes
// of a full refresh before every batch. 40 x 40 grid, one track per edge,
// 300 pseudo-random 2-pin nets: congested enough that later batches in a
// round see earlier ones' usage -- a stale refresh (no update after the
// round's first batch) must route differently, or the fixture proves
// nothing.
void testPatternIncrementalRefreshIsExact() {
  std::string gr = "grid 40 40 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 300\n";
  unsigned st = 12345;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  for (int i = 0; i < 300; ++i) {
    int x1 = rnd(40), y1 = rnd(40), x2 = rnd(40), y2 = rnd(40);
    gr += "n" + std::to_string(i) + " " + std::to_string(i) + " 2 1\n" + std::to_string(x1 * 10 + 5) + " " +
          std::to_string(y1 * 10 + 5) + " 1\n" + std::to_string(x2 * 10 + 5) + " " + std::to_string(y2 * 10 + 5) +
          " 1\n";
  }
  gr += "0\n";
  auto run = [&](int mode, long long &overflow, int cell = 0, bool dag = false, int threads = 1) {
    Design d = parse("pd36route_selftest_refresh.gr", gr.c_str());
    CostSettings cs;
    cs.model = CostModel::kPresentDemand;
    PatternStageSettings ps;
    ps.rounds = 5;
    if (cell > 0) {
      ps.cell = cell;
    }
    gPatternRefreshTest = mode;
    const bool savedDag = gPatternDag;
    const int savedT = gThreads;
    gPatternDag = dag;
    gThreads = threads;
    RunReport rep = route(d, 60, 0, 0.02, 0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0, true, true,
                          true, 8, BoxGrowth{}, cs, AcceptMode::kKeep, false, -1, &ps);
    gPatternDag = savedDag;
    gThreads = savedT;
    gPatternRefreshTest = 0;
    overflow = rep.bestOverflow;
    std::vector<std::vector<Seg>> segs;
    for (const RoutedNet &rn : rep.nets) {
      segs.push_back(rn.segs);
    }
    return segs;
  };
  auto same = [](const std::vector<std::vector<Seg>> &a, const std::vector<std::vector<Seg>> &b) {
    if (a.size() != b.size()) {
      return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i].size() != b[i].size()) {
        return false;
      }
      for (size_t j = 0; j < a[i].size(); ++j) {
        const Seg &p = a[i][j], &q = b[i][j];
        if (p.x1 != q.x1 || p.y1 != q.y1 || p.l1 != q.l1 || p.x2 != q.x2 || p.y2 != q.y2 || p.l2 != q.l2) {
          return false;
        }
      }
    }
    return true;
  };
  long long ovInc = 0, ovFull = 0, ovStale = 0;
  auto inc = run(0, ovInc), full = run(1, ovFull), stale = run(2, ovStale);
  check(ovFull > 0, "refresh fixture is congested (2D overflow " + std::to_string(ovFull) + " after 5 rounds)");
  check(same(inc, full) && ovInc == ovFull, "incremental refresh: the same routes as a full refresh per batch");
  check(!same(stale, full), "stale costs route differently: the fixture exercises the per-batch refresh");
  // pd38route: PD38ROUTE_PATTERN_DAG -- the batches on the dependency graph,
  // with 4-tile coarse cells so many pieces run at once: exactly the batch
  // loop's routes, at 1 and at 4 threads.
  long long ovB = 0, ovD1 = 0, ovD4 = 0;
  auto bl = run(0, ovB, 4), d1 = run(0, ovD1, 4, true, 1), d4 = run(0, ovD4, 4, true, 4);
  check(same(bl, d1) && ovB == ovD1, "pattern stage on the dependency graph, 1 thread: the batch loop's routes");
  check(same(bl, d4) && ovB == ovD4, "pattern stage on the dependency graph, 4 threads: the batch loop's routes");
}

// pd36route: the local-sum CPU pattern backend returns exactly the
// reference backend's choices and costs, on random grids (costs up to 2^20
// and some at kCostMax) and random batches of straight, L and Z pieces.
void testLocalPatternBackendMatchesReference() {
  unsigned st = 777;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  bool same = true;
  size_t pieces = 0;
  for (int t = 0; t < 40 && same; ++t) {
    gpu::PatternGrid pg;
    pg.nx = 2 + rnd(60);
    pg.ny = 2 + rnd(60);
    pg.h.resize(static_cast<size_t>(pg.nx - 1) * pg.ny);
    pg.v.resize(static_cast<size_t>(pg.nx) * (pg.ny - 1));
    for (auto &c : pg.h) {
      c = rnd(50) == 0 ? gpu::kCostMax : rnd(1 << 20);
    }
    for (auto &c : pg.v) {
      c = rnd(50) == 0 ? gpu::kCostMax : rnd(1 << 20);
    }
    gpu::PatternBatch pb;
    for (int i = 0; i < 200; ++i) {
      pb.x1.push_back(rnd(pg.nx));
      pb.y1.push_back(rnd(pg.ny));
      pb.x2.push_back(rnd(pg.nx));
      pb.y2.push_back(rnd(pg.ny));
    }
    gpu::CpuPatternBackend ref;
    gpu::CpuLocalPatternBackend loc;
    gpu::PatternResult a, b;
    ref.solve(pg, pb, a);
    loc.solve(pg, pb, b);
    same = a.best == b.best && a.cost == b.cost;
    pieces += pb.size();
  }
  check(same && pieces == 8000, "local pattern backend: the reference's choices and costs on 8000 random pieces");
}

// pd37route: the bitset batch coloring equals pd36route's first-fit scan,
// on 40000 random coarse boxes over 20 x 20 cells (enough to need more than
// 256 batches, so the bitsets grow), and on a few hand cases.
void testPatternColorBatchesMatchesFirstFit() {
  unsigned st = 31337;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  std::vector<PatternCellBox> bx;
  for (int i = 0; i < 40000; ++i) {
    int x = rnd(20), y = rnd(20);
    bx.push_back({x, y, std::min(19, x + rnd(6)), std::min(19, y + rnd(6))});
  }
  auto a = patternColorFirstFit(bx, 20, 20), b = patternColorBatches(bx, 20, 20);
  check(a.size() > 256, "pattern batch coloring fixture: more than 256 batches (" + std::to_string(a.size()) + ")");
  check(a == b, "pattern batch coloring: bitsets = first-fit scan");
  std::vector<PatternCellBox> hand = {{0, 0, 1, 1}, {1, 1, 2, 2}, {3, 3, 3, 3}, {0, 0, 0, 0}, {2, 2, 3, 3}};
  check(patternColorBatches(hand, 4, 4) == patternColorFirstFit(hand, 4, 4) &&
            patternColorBatches(hand, 4, 4) == std::vector<std::vector<int>>{{0, 2}, {1, 3}, {4}},
        "pattern batch coloring: hand case {0,2} {1,3} {4}");
}

// pd37route (Part 117): emitNetSolutionFast writes emitNetSolution's text
// and counts, on 3000 random nets: random pins (1-6, 1-3 access points),
// random straight wires and vias, some zero-length or bent pieces (dropped),
// some unrouted nets, pins left uncovered (fixed by a via).
void testEmitNetSolutionFastMatches() {
  g24::Resources r;
  r.nLayers = 6;
  unsigned st = 2024;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  bool same = true;
  g24::SolutionReport ra, rb;
  for (int t = 0; t < 3000 && same; ++t) {
    g24::Net n;
    n.name = "n" + std::to_string(t);
    int np = 1 + rnd(6);
    for (int k = 0; k < np; ++k) {
      std::vector<g24::Access> p;
      int na = 1 + rnd(3);
      for (int a = 0; a < na; ++a) {
        p.push_back({rnd(8), rnd(8), rnd(6)});
      }
      n.pins.push_back(p);
    }
    std::vector<g24::Seg> segs;
    int ns = rnd(10) == 0 ? 0 : rnd(12);
    for (int k = 0; k < ns; ++k) {
      int x = rnd(8), y = rnd(8), z = rnd(6), kind = rnd(5);
      if (kind == 0) {
        segs.push_back({x, y, z, std::min(7, x + rnd(5)), y, z});
      } else if (kind == 1) {
        segs.push_back({x, y, z, x, std::min(7, y + rnd(5)), z});
      } else if (kind == 2) {
        segs.push_back({x, y, std::min(z, 4), x, y, std::min(5, z + 1 + rnd(3))});
      } else if (kind == 3) {
        segs.push_back({x, y, z, x, y, z}); // zero-length
      } else {
        segs.push_back({x, y, 1, std::min(7, x + 1), y, 2}); // not straight
      }
    }
    std::ostringstream oa;
    g24::emitNetSolution(r, n, segs, oa, ra);
    std::string ob;
    g24::emitNetSolutionFast(r, n, segs, ob, rb);
    same = oa.str() == ob;
  }
  same = same && ra.nets == rb.nets && ra.wires == rb.wires && ra.vias == rb.vias && ra.droppedZero == rb.droppedZero &&
         ra.pinFixes == rb.pinFixes && ra.unroutedNets == rb.unroutedNets;
  check(same && ra.pinFixes > 0 && ra.unroutedNets > 0 && ra.droppedZero > 0,
        "fast net emitter: emitNetSolution's text and counts on 3000 random nets");
}

// pd37route (Part 117): the fast readers give the iostream readers' values
// on a .cap and .net with mixed whitespace (tabs, CRLF, runs of blanks),
// decimals in several spellings, signed and padded integers, and a last
// line with no newline.
void testFastReadersMatchIostream() {
  const std::string cap = "pd37route_selftest_fast.cap", net = "pd37route_selftest_fast.net";
  {
    std::ofstream c(cap);
    c << "3 4 3\r\n0.5\t4  5 1e1 +2.25\n1000 2000 1500\n3000 007\n"
         "Metal1 0 0\n1 2 3 4\n0 0 0 0\n9.5 .5 5. 2e-1\n"
         "Metal2   1\t100.0\r\n2 2 2 2\n1.25 1.5 1.75 2\n3 3 3 3\n"
         "Metal3 0 0.25\n6.15 9.78571 10 0\n1E2 0.001 12.5 -0\n7 7 7 7";
  }
  {
    std::ofstream n(net);
    n << "net_alpha\r\n(\n[(0, 1, 2), (1,2,2)]\n[( 0 ,3 ,1 ) ]  \n)\n"
         "b2\n(\n\t[(2, 0, 0), (+1, 1, 1), (0, 3, 2)]\r\n[(0,0,0)]\n)\n"
         "c3\n(\n[(1, 2, 1)]\n[(2, 3, 2), (1, 0, 0)]\n)";
  }
  g24::Resources ra, rb;
  std::string ea, eb;
  std::ifstream ci(cap);
  bool okA = g24::readResources(ci, ra, ea);
  g24::FastText cf;
  bool okB = cf.open(cap) && g24::readResourcesFast(cf, rb, eb);
  bool sameCap = okA && okB && ra.nLayers == rb.nLayers && ra.xSize == rb.xSize && ra.ySize == rb.ySize &&
                 ra.unitLength == rb.unitLength && ra.unitVia == rb.unitVia && ra.overflowCost == rb.overflowCost &&
                 ra.xPitch == rb.xPitch && ra.yPitch == rb.yPitch && ra.cap.size() == rb.cap.size();
  for (size_t i = 0; sameCap && i < ra.cap.size(); ++i) {
    sameCap = std::memcmp(&ra.cap[i], &rb.cap[i], sizeof(double)) == 0;
  }
  for (int z = 0; sameCap && z < ra.nLayers; ++z) {
    sameCap = ra.layers[z].name == rb.layers[z].name && ra.layers[z].dir == rb.layers[z].dir &&
              ra.layers[z].minLength == rb.layers[z].minLength;
  }
  check(sameCap, "fast .cap reader: the iostream reader's values, bit for bit (" + ea + eb + ")");
  std::ifstream ni(net);
  g24::NetStream sa(ni);
  g24::FastText nf;
  nf.open(net);
  g24::FastNetStream sb(nf);
  g24::Net na, nb;
  bool sameNet = true;
  int count = 0;
  while (true) {
    bool a = sa.next(na, ea), b = sb.next(nb, eb);
    if (a != b) {
      sameNet = false;
      break;
    }
    if (!a) {
      break;
    }
    ++count;
    sameNet = sameNet && na.name == nb.name && na.pins.size() == nb.pins.size();
    for (size_t p = 0; sameNet && p < na.pins.size(); ++p) {
      sameNet = na.pins[p].size() == nb.pins[p].size();
      for (size_t q = 0; sameNet && q < na.pins[p].size(); ++q) {
        sameNet = na.pins[p][q].x == nb.pins[p][q].x && na.pins[p][q].y == nb.pins[p][q].y &&
                  na.pins[p][q].z == nb.pins[p][q].z;
      }
    }
  }
  check(sameNet && count == 3 && ea == eb, "fast .net reader: the same 3 nets, names and access points");
  std::remove(cap.c_str());
  std::remove(net.c_str());
}

// Part 131: per-net time. A clock inside another on the same thread counts
// nothing; the outer one counts the whole span in its own kind; a net
// outside the table and a null net are ignored; with the table off, clocks
// do nothing at all.
void testNetClock() {
  std::vector<Net> fake(3);
  const Net *savedBase = gNetBase;
  std::vector<std::array<float, 4>> saved;
  saved.swap(gNetTime);
  // Part 133: spin for 2 ms of this thread's CPU time (an elapsed-time spin can get less CPU than that on
  // a loaded machine, now that the clock counts CPU time)
  auto spin = [] { const double t = threadCpuSeconds(); while (threadCpuSeconds() - t < 0.002) {} };
  { NetClock off(&fake[0], kNtMaze); spin(); }
  bool offOk = gNetTime.empty();
  gNetBase = fake.data();
  gNetTime.assign(fake.size(), std::array<float, 4>{0, 0, 0, 0});
  {
    NetClock outer(&fake[1], kNtLayer);
    spin();
    { NetClock inner(&fake[2], kNtMaze); spin(); }
  }
  { NetClock none(nullptr, kNt3D); spin(); }
  addNetTime(&fake[0], kNtPattern, 0.5);
  bool ok = gNetTime[1][kNtLayer] >= 0.004f && gNetTime[2][kNtMaze] == 0.0f && gNetTime[0][kNtPattern] == 0.5f &&
            gNetTime[0][kNtMaze] == 0.0f && tNetClockDepth == 0;
  gNetTime.swap(saved);
  gNetBase = savedBase;
  // Part 133: CPU time, not elapsed -- 50 ms asleep inside a clock records
  // (nearly) nothing; the old elapsed-time clock recorded 0.05 s
  gNetBase = fake.data();
  saved.swap(gNetTime);
  gNetTime.assign(fake.size(), std::array<float, 4>{0, 0, 0, 0});
  { NetClock nap(&fake[0], kNtMaze); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
  bool cpuOnly = gNetTime[0][kNtMaze] < 0.01f;
  gNetTime.swap(saved);
  gNetBase = savedBase;
  check(offOk, "per-net time: with the table off a clock records nothing");
  check(ok, "per-net time: the outer clock counts both spans in its kind, the nested one nothing; explicit shares add");
  check(cpuOnly, "per-net time is thread CPU time: 50 ms asleep records under 10 ms");
}

// Part 127: concurrent work runs on the persistent pool. runOnThreads calls
// every index exactly once; a call made while the pool is busy (from one of
// its own tasks) runs inline rather than deadlocking; tryRun reports busy.
void testWorkerPoolReuse() {
  int saved = gThreads;
  gThreads = 4;
  std::vector<std::atomic<int>> hits(4);
  for (auto &h : hits) {
    h.store(0);
  }
  runOnThreads(4, [&](size_t t) { hits[t].fetch_add(1); });
  bool once = true;
  for (auto &h : hits) {
    once = once && h.load() == 1;
  }
  std::atomic<int> inner{0}, refused{0};
  workerPool().run(4, [&](size_t) {
    if (!workerPool().tryRun(2, [](size_t) {}, 1)) {
      refused.fetch_add(1);
    }
    workerPool().run(3, [&](size_t) { inner.fetch_add(1); }); // nested: inline
    runOnThreads(2, [&](size_t) { inner.fetch_add(1); });      // busy pool: fresh threads
  });
  std::atomic<int> after{0};
  runOnThreads(4, [&](size_t) { after.fetch_add(1); });
  gThreads = saved;
  check(once, "worker pool: runOnThreads(4) calls each of the 4 indices exactly once");
  check(refused.load() == 4 && inner.load() == 4 * (3 + 2) && after.load() == 4,
        "worker pool: busy pool refuses tryRun, nested calls run inline or on fresh threads, then it is free again");
}

// Part 125: the ISPD 2025 additions to the 2024 format (g24_io.h). The
// .cap's second line ends with the four PPA weights; a pin line starts
// with the pin's name and a timing value; a 2025 solution is in DEF units
// with layer names and one-layer vias. A 2024 file reads as before.
// testIspd25Format, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void testIspd25FormatPart1(T0 &body, T1 &c24, T2 &c25, T3 &cBad) {
  {
    std::ofstream(c24) << "3 4 3\n0.5 4 5 1e1 2.25\n" << body;
    std::ofstream(c25) << "3 4 3 \n0.5 4 5 1e1 2.25 -10 -100 300 0.0000003\n" << body;
    std::ofstream(cBad) << "3 4 3\n0.5 4 5 1e1 2.25 -10 -100\n" << body;
  }
}

// testIspd25Format, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void testIspd25FormatPart2(T0 &a24, T1 &b24, T2 &a25, T3 &b25, T4 &e5, T5 &e6, T6 &rBad, T7 &sameCaps) {
  check(sameCaps && !a24.ppa && !b24.ppa && a24.gcellDbu == 0,
        "2025 .cap: the same capacities as the 2024 file; the 2024 file has no weights");
  check(a25.ppa && b25.ppa && a25.ppaWeight[0] == -10 && a25.ppaWeight[1] == -100 && a25.ppaWeight[2] == 300 &&
            a25.ppaWeight[3] == 0.0000003 && b25.ppaWeight[3] == a25.ppaWeight[3] && a25.gcellDbu == 4200 &&
            b25.gcellDbu == 4200,
        "2025 .cap: the four PPA weights (both readers), GCells of 4200 units");
  check(!rBad.first && !rBad.second && e5.find("4 PPA weights") != std::string::npos && e5 == e6,
        "2025 .cap: two extra values on the cost line rejected by both readers (" + e5 + ")");
}

// testIspd25Format, part 3: the next statements of the test
template <class T0> void testIspd25FormatPart3(T0 &net) {
  std::ofstream(net) << "n_alpha\n( \nu1/Z, -2.91964e-10, [(0, 1, 2), (1,2,2)]\n"
                        "bus\\[3\\]/A, 7.26732e-10, [( 0 ,3 ,1 ) ]\n) \nb2\n(\n[(2, 0, 0), (1, 1, 1)]\n)\n";
}

// testIspd25Format, part 4: the next statements of the test
template <class T0, class T1> void testIspd25FormatPart4(T0 &net, T1 &nf) {
  nf.open(net);
}

// testIspd25Format, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void testIspd25FormatPart5(T0 &na, T1 &nb, T2 &ma, T3 &mb, T4 &okNets, T5 &pinsAre, T6 &alpha, T7 &beta) {
  check(okNets && na.name == "n_alpha" && nb.name == "n_alpha" && pinsAre(na, alpha) && pinsAre(nb, alpha) &&
            ma.name == "b2" && pinsAre(ma, beta) && pinsAre(mb, beta),
        "2025 .net: pin names and timing values skipped, access points as in 2024 (both readers; escaped brackets)");
  check(na.timing.size() == 2 && nb.timing == na.timing && na.timing[0] == -2.91964e-10f &&
            na.timing[1] == 7.26732e-10f && ma.timing.empty() && mb.timing.empty(),
        "2025 .net: each pin's timing value kept; a 2024 pin line gives none");
}

// testIspd25Format, part 6: the next statements of the test
template <class T0> void testIspd25FormatPart6(T0 &w) {
  w.name = "w";
  w.pins = {{{0, 0, 1}}, {{1, 0, 0}}};
}

// testIspd25Format, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testIspd25FormatPart7(T0 &a25, T1 &w, T2 &segs, T3 &fr, T4 &fast) {
  g24::emitNetSolutionFast(a25, w, segs, fast, fr);
}

// testIspd25Format, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testIspd25FormatPart8(T0 &a25, T1 &w, T2 &segs, T3 &sr, T4 &slow) {
  g24::emitNetSolution(a25, w, segs, slow, sr);
}

// testIspd25Format, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testIspd25FormatPart9(T0 &fr, T1 &sr, T2 &fast, T3 &slow, T4 &want) {
  check(fast == want && slow.str() == want && fr.wires == 1 && fr.vias == 2 && sr.vias == 2 && fr.layer0Wires == 0,
        "2025 solution: GCell centres in DEF units, layer names, the via split into one-layer steps (both writers)");
}

// testIspd25Format, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testIspd25FormatPart10(T0 &a24, T1 &w, T2 &segs, T3 &f24, T4 &r24rep) {
  g24::emitNetSolutionFast(a24, w, segs, f24, r24rep);
  check(f24 == "w\n(\n0 0 1 2 0 1\n1 0 0 1 0 2\n)\n", "2024 solution text unchanged (GCell indices, one via line)");
}

// testIspd25Format, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void testIspd25FormatPart11(T0 &c24, T1 &c25, T2 &cBad, T3 &a25, T4 &net, T5 &w, T6 &l0, T7 &l0rep) {
  g24::emitNetSolutionFast(a25, w, {{0, 0, 0, 1, 0, 0}, {0, 0, 0, 0, 0, 1}, {1, 0, 0, 1, 0, 1}}, l0, l0rep);
  check(l0rep.layer0Wires == 1, "2025 solution: a wire on the bottom layer is counted (the evaluator rejects it)");
  for (const std::string &f : {c24, c25, cBad, net}) {
    std::remove(f.c_str());
  }
}

void testIspd25Format() {
  const std::string body = "4200 4200 4200\n4200 4200\n"
                           "Metal1 0 0\n1 2 3 4\n0 0 0 0\n9.5 .5 5. 2e-1\n"
                           "Metal2 1 100\n2 2 2 2\n1.25 1.5 1.75 2\n3 3 3 3\n"
                           "Metal3 0 0.25\n6.15 9.78571 10 0\n1E2 0.001 12.5 -0\n7 7 7 7\n";
  const std::string c24 = "pd39route_selftest_24.cap", c25 = "pd39route_selftest_25.cap", cBad = "pd39route_selftest_bad.cap";
  testIspd25FormatPart1(body, c24, c25, cBad);
  auto both = [](const std::string &f, g24::Resources &a, g24::Resources &b, std::string &ea, std::string &eb) {
    std::ifstream in(f);
    bool okA = g24::readResources(in, a, ea);
    g24::FastText t;
    bool okB = t.open(f) && g24::readResourcesFast(t, b, eb);
    return std::make_pair(okA, okB);
  };
  g24::Resources a24, b24, a25, b25, aBad, bBad;
  std::string e1, e2, e3, e4, e5, e6;
  auto r24 = both(c24, a24, b24, e1, e2), r25 = both(c25, a25, b25, e3, e4), rBad = both(cBad, aBad, bBad, e5, e6);
  bool sameCaps = r24.first && r24.second && r25.first && r25.second && a24.cap == a25.cap && b24.cap == b25.cap &&
                  a25.cap == b25.cap && a24.overflowCost == a25.overflowCost && a25.xPitch == a24.xPitch;
  testIspd25FormatPart2(a24, b24, a25, b25, e5, e6, rBad, sameCaps);
  const std::string net = "pd39route_selftest_25.net";
  testIspd25FormatPart3(net);
  std::ifstream ni(net);
  g24::NetStream sa(ni);
  g24::FastText nf;
  testIspd25FormatPart4(net, nf);
  g24::FastNetStream sb(nf);
  g24::Net na, nb, ma, mb;
  std::string ea, eb;
  bool okNets = sa.next(na, ea) && sb.next(nb, eb) && sa.next(ma, ea) && sb.next(mb, eb);
  auto pinsAre = [](const g24::Net &n, const std::vector<std::vector<int>> &want) {
    if (n.pins.size() != want.size()) {
      return false;
    }
    for (size_t p = 0; p < want.size(); ++p) {
      if (n.pins[p].size() * 3 != want[p].size()) {
        return false;
      }
      for (size_t q = 0; q < n.pins[p].size(); ++q) {
        if (n.pins[p][q].z != want[p][3 * q] || n.pins[p][q].x != want[p][3 * q + 1] ||
            n.pins[p][q].y != want[p][3 * q + 2]) {
          return false;
        }
      }
    }
    return true;
  };
  std::vector<std::vector<int>> alpha = {{0, 1, 2, 1, 2, 2}, {0, 3, 1}}, beta = {{2, 0, 0, 1, 1, 1}};
  testIspd25FormatPart5(na, nb, ma, mb, okNets, pinsAre, alpha, beta);
  g24::Net w;
  testIspd25FormatPart6(w);
  std::vector<g24::Seg> segs = {{0, 0, 1, 2, 0, 1}, {1, 0, 0, 1, 0, 2}};
  g24::SolutionReport fr, sr;
  std::string fast;
  testIspd25FormatPart7(a25, w, segs, fr, fast);
  std::ostringstream slow;
  testIspd25FormatPart8(a25, w, segs, sr, slow);
  const std::string want = "w\n(\n2100 2100 Metal2 10500 2100 Metal2\n6300 2100 Metal1 6300 2100 Metal2\n"
                           "6300 2100 Metal2 6300 2100 Metal3\n)\n";
  testIspd25FormatPart9(fr, sr, fast, slow, want);
  std::string f24;
  g24::SolutionReport r24rep;
  testIspd25FormatPart10(a24, w, segs, f24, r24rep);
  std::string l0;
  g24::SolutionReport l0rep;
  testIspd25FormatPart11(c24, c25, cBad, a25, net, w, l0, l0rep);
}

// pd38route: the slow tier on the dependency graph is the same at 1 and 4
// threads, on a congested 40 x 40 fixture (one track per edge, 250 random
// nets) where 40 slow rounds beat the pattern stage's best, so the routes
// kept are the slow tier's.
// testSlowDagSameAtAnyThreadCount, part 1: the next statements of the test
template <class T0, class T1> void testSlowDagSameAtAnyThreadCountPart1(T0 &gr, T1 &rnd) {
  for (int i = 0; i < 250; ++i) {
    int np = 2 + rnd(3), cx = 0 + rnd(40), cy = 0 + rnd(40);
    gr += "n" + std::to_string(i) + " " + std::to_string(i) + " " + std::to_string(np) + " 1\n";
    for (int k = 0; k < np; ++k) {
      int x = std::min(39, std::max(0, cx + rnd(15) - 7)), y = std::min(39, std::max(0, cy + rnd(15) - 7));
      gr += std::to_string(x * 10 + 5) + " " + std::to_string(y * 10 + 5) + " 1\n";
    }
  }
  gr += "0\n";
}

// testSlowDagSameAtAnyThreadCountLambdaRun: the body of the helper run of testSlowDagSameAtAnyThreadCount.
template <class T0> auto testSlowDagSameAtAnyThreadCountLambdaRun(T0 &gr, int threads, long long &overflow, int &escalated, int batch = 0, std::vector<SlowRoundRecord> *history = nullptr) {
  Design d = parse("pd38route_selftest_slow.gr", gr.c_str());
  std::vector<SlowRoundRecord> h;
  gSlowHistory = &h;
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  PatternStageSettings ps;
  ps.rounds = 3;
  int savedT = gThreads;
  bool savedD = gSlowDag;
  gThreads = threads;
  gSlowDag = true;
  int savedB = gSlowBatch;
  gSlowBatch = batch;
  gSlowBatchCheck = batch > 0;
  BoxGrowth bx;
  bx.mode = BoxMode::Round;
  bx.init = 4;
  bx.grow = 2;
  bx.cap = 20;
  RunReport rep = route(d, 60, 40, 0.02, 0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0, true, true, true,
                        8, bx, cs, AcceptMode::kKeep, true, -1, &ps);
  gSlowHistory = nullptr;
  if (history) {
    *history = std::move(h);
  }
  gThreads = savedT;
  gSlowDag = savedD;
  gSlowBatch = savedB;
  gSlowBatchCheck = false;
  overflow = rep.bestOverflow;
  escalated = rep.escalatedCount;
  std::vector<std::vector<Seg>> out;
  for (const RoutedNet &rn : rep.nets) {
    out.push_back(rn.segs);
  }
  return out;
}

// testSlowDagSameAtAnyThreadCount, part 2: the next statements of the test
template <class T0, class T1, class T2> void testSlowDagSameAtAnyThreadCountPart2(T0 &a, T1 &b, T2 &same) {
  for (size_t i = 0; same && i < a.size(); ++i) {
    same = a[i].size() == b[i].size();
    for (size_t j = 0; same && j < a[i].size(); ++j) {
      same = a[i][j].x1 == b[i][j].x1 && a[i][j].y1 == b[i][j].y1 && a[i][j].x2 == b[i][j].x2 &&
             a[i][j].y2 == b[i][j].y2 && a[i][j].l1 == b[i][j].l1 && a[i][j].l2 == b[i][j].l2;
    }
  }
}
