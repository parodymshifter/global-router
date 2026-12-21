// pd39_selftest9.h -- part 9 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


void testWallAwareHeuristic() {
  std::string gr = "grid 40 40 2\nvertical capacity 0 20\nhorizontal capacity 20 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nn0 0 2 1\n5 5 1\n15 5 1\n0\n";
  Design d = parse("pd39route_selftest_coarseh.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  LayerPlan lp(g);
  SearchRegion region;
  int same = 0, cases = 0, consistentBad = 0;
  long long popsPlain = 0, popsCoarse = 0;
  testWallAwareHeuristicPart1(g, lp, region, same, cases, consistentBad, popsPlain, popsCoarse);
  testWallAwareHeuristicPart2(g, same, cases, consistentBad, popsPlain, popsCoarse);
}

// Part 197: the two-ended search (PD39ROUTE_SEARCH_BIDIR) against the one-ended one, search by search.
// R4 (2026-12-17): the trace writers that flush from a destructor must not end the program when the flush throws. A normal flush runs once, an
// exception of either kind (std::exception, anything else) and an empty function are each caught, and each failure names what it was writing.
void testGuardedFlushSurvivesAThrowingFlush() {
  int ran = 0;
  check(guardedFlush([&] { ++ran; }, "a counter", false) && ran == 1, "guardedFlush runs the flush once and reports success");
  const bool a = guardedFlush([] { throw std::runtime_error("disk full"); }, "a trace", false);
  const bool b = guardedFlush([] { throw 7; }, "a trace", false);
  const bool c = guardedFlush(std::function<void()>{}, "an unset flush", false);
  check(!a && !b && !c, "guardedFlush returns false, and does not end the program, when the flush throws, throws a non-exception, or is empty");
}

// testBidirSearchPart1Case, part 1: the next statements of the test
template <class T0, class T1, class T2> void testBidirSearchPart1CasePart1(T0 &u, T1 &pr, T2 &cs) {
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
}

// testBidirSearchPart1Case, part 2: the next statements of the test
template <class T0, class T1> void testBidirSearchPart1CasePart2(T0 &pr, T1 &zero) {
  pr.pdIter = zero ? 600 : 40;
  pr.pdFactor = pdFactorForIter(pr.pdIter);
}

// testBidirSearchPart1Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testBidirSearchPart1CasePart3(T0 &g, T1 &f, T2 &kind, T3 &src, T4 &snk) {
  if (kind == 1) { // the real case (Part 196): a short connection in a box many times its span
    snk[0] = {src[0].x + 7 + f % 3, std::min(g.ny - 2, std::max(1, src[0].y + f % 5 - 2))};
  }
  if (f % 5 == 0) { // a tree as the source set, one tile listed twice
    for (int k = 1; k <= 4; ++k) {
      src.push_back({src[0].x + k, src[0].y, 0});
    }
    src.push_back(src[1]);
  }
  if (f % 7 == 0) { // several sinks, one tile listed twice
    snk.push_back({30, (snk[0].y + 9) % 38 + 1});
    snk.push_back({snk[0].x, snk[0].y});
  }
}

// testBidirSearchPart1CaseLambdaPocket: the body of the helper pocket of testBidirSearchPart1Case.
template <class T0, class T1, class T2, class T3> auto testBidirSearchPart1CaseLambdaPocket(T0 &g, T1 &f, T2 &u, T3 &pr, int cx, int cy, int r) {
  for (int y = std::max(0, cy - r); y <= std::min(g.ny - 1, cy + r); ++y) {
    for (int x = std::max(0, cx - r); x <= std::min(g.nx - 1, cx + r); ++x) {
      if (x + 1 < g.nx) {
        const size_t e = g.hIndex(x, y, 0);
        u.h[e] = u.capH[e] * (5 + (x + f) % 3) / 4;
        pr.pdHistH[e] = 1 + (x + 2 * y + f) % 8;
      }
      if (y + 1 < g.ny) {
        const size_t e = g.vIndex(x, y, 0);
        u.v[e] = u.capV[e] * (5 + (y + f) % 3) / 4;
        pr.pdHistV[e] = 1 + (2 * x + y + f) % 8;
      }
    }
  }
}

// testBidirSearchPart1Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void testBidirSearchPart1CasePart4(T0 &g, T1 &f, T2 &u, T3 &pr, T4 &kind, T5 &src, T6 &snk, T7 &pocket) {
  if (kind == 0) {
    const int wx = 16 + f % 6, gap = 3 + (f * 7) % 33;
    for (int y = 0; y < g.ny; ++y) {
      for (int x = wx; x < wx + 3; ++x) {
        if (f % 2 == 1 || std::abs(y - gap) > 1) {
          const size_t e = g.hIndex(x, y, 0);
          u.h[e] = u.capH[e] * (5 + f % 3) / 4;
          pr.pdHistH[e] = 1 + (x + y + f) % 8;
        }
      }
    }
  } else {
    pocket(snk[0].x, snk[0].y, 2 + f % 3);
    if (kind == 2) {
      pocket(src[0].x, src[0].y, 2);
    }
  }
}

// testBidirSearchPart1CaseLambdaWellFormed: the body of the helper wellFormed of testBidirSearchPart1Case.
template <class T0, class T1, class T2> auto testBidirSearchPart1CaseLambdaWellFormed(T0 &snk, T1 &isSrc, T2 &isSnk, const MSMVResult &r) {
  if (!r.found || r.path.empty() || r.sinkIndex < 0 || r.sinkIndex >= static_cast<int>(snk.size())) {
    return false;
  }
  const PathNode &last = r.path.back();
  bool ok = isSrc(r.path.front()) && snk[r.sinkIndex].x == last.x && snk[r.sinkIndex].y == last.y;
  for (size_t k = 0; ok && k + 1 < r.path.size(); ++k) {
    ok = std::abs(r.path[k].x - r.path[k + 1].x) + std::abs(r.path[k].y - r.path[k + 1].y) == 1;
    ok = ok && !isSnk(r.path[k]) && (k == 0 || !isSrc(r.path[k]));
    for (size_t m = 0; ok && m < k; ++m) {
      ok = r.path[m].x != r.path[k].x || r.path[m].y != r.path[k].y;
    }
  }
  return ok;
}

// testBidirSearchPart1Case, part 5: the next statements of the test
void testBidirSearchPart1CasePart5() {
  gSearchBidir = false;
}

// testBidirSearchPart1Case, part 6: the next statements of the test
void testBidirSearchPart1CasePart6() {
  gSearchBidir = true;
  gSearchBidirPotentials = false;
}

// testBidirSearchPart1Case, part 7: the next statements of the test
void testBidirSearchPart1CasePart7() {
  gSearchBidirPotentials = true; // Part 199
}

// testBidirSearchPart1Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void testBidirSearchPart1CasePart8(T0 &saved, T1 &savedPot, T2 &cases, T3 &sameFound, T4 &zeroCases, T5 &potOk, T6 &popsPot, T7 &zero, T8 &costOf, T9 &wellFormed, T10 &a, T11 &b, T12 &p2, T13 &c, T14 &p3) {
  gSearchBidir = saved;
  gSearchBidirPotentials = savedPot;
  potOk += a.found == c.found && c.found && wellFormed(c) &&
           std::abs(costOf(a) - costOf(c)) <= 1e-9 * std::max(1.0, costOf(a));
  popsPot += p3 - p2;
  ++cases;
  zeroCases += zero;
  sameFound += a.found == b.found;
}

// testBidirSearchPart1Case, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void testBidirSearchPart1CasePart9(T0 &sameCost, T1 &valid, T2 &pocketCases, T3 &popsOne, T4 &popsTwo, T5 &pocketOne, T6 &pocketTwo, T7 &firstBad, T8 &f, T9 &kind, T10 &margin, T11 &p0, T12 &p1, T13 &p2, T14 &ca, T15 &cb, T16 &same, T17 &wf) {
  sameCost += same;
  valid += wf;
  if ((!same || !wf) && firstBad.empty()) {
    firstBad = "fixture " + std::to_string(f) + ": cost " + std::to_string(ca) + " vs " + std::to_string(cb) +
               (wf ? "" : ", route not a simple source-to-sink path");
  }
  popsOne += p1 - p0;
  popsTwo += p2 - p1;
  if (kind == 1 && margin == 60) {
    ++pocketCases;
    pocketOne += p1 - p0;
    pocketTwo += p2 - p1;
  }
}

// testBidirSearchPart1Case: one pass of the loop over f.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void testBidirSearchPart1Case(T0 &g, T1 &lp, T2 &region, T3 &saved, T4 &savedPot, T5 &cases, T6 &sameCost, T7 &valid, T8 &sameFound, T9 &zeroCases, T10 &pocketCases, T11 &potOk, T12 &popsOne, T13 &popsTwo, T14 &pocketOne, T15 &pocketTwo, T16 &popsPot, T17 &firstBad, int f) {
  Usage u = usageFromCharges(g, std::vector<RoutedNet>{});
  Prices pr(g);
  CostSettings cs;
  testBidirSearchPart1CasePart1(u, pr, cs);
  const bool zero = f % 4 == 3; // the WL term underflowed to 0: free edges cost exactly nothing
  testBidirSearchPart1CasePart2(pr, zero);
  const int kind = f % 3; // 0: a wall (with or without a gap); 1: the sink in a pocket; 2: both ends in pockets
  std::vector<PathNode> src = {{3 + f % 5, 5 + (f * 3) % 30, 0}};
  std::vector<Point> snk = {{34 + f % 4, 4 + (f * 11) % 32}};
  testBidirSearchPart1CasePart3(g, f, kind, src, snk);
  auto pocket = [&](int cx, int cy, int r) { return testBidirSearchPart1CaseLambdaPocket(g, f, u, pr, cx, cy, r); };
  testBidirSearchPart1CasePart4(g, f, u, pr, kind, src, snk, pocket);
  const int margin = f % 6 == 5 ? 6 : 60; // a small box now and then (some of its sides can grow)
  const int amount = 1 + g.minSpacing[0];
  auto costOf = [&](const MSMVResult &r) {
    double c = 0;
    for (size_t k = 0; k + 1 < r.path.size(); ++k) {
      const PathNode &a = r.path[k], &b = r.path[k + 1];
      c += a.y == b.y ? wireCostH(pr, g.hIndex(std::min(a.x, b.x), a.y, 0), amount)
                      : wireCostV(pr, g.vIndex(a.x, std::min(a.y, b.y), 0), amount);
    }
    return c;
  };
  auto isSrc = [&](const PathNode &n) {
    for (const PathNode &q : src) {
      if (q.x == n.x && q.y == n.y) {
        return true;
      }
    }
    return false;
  };
  auto isSnk = [&](const PathNode &n) {
    for (const Point &q : snk) {
      if (q.x == n.x && q.y == n.y) {
        return true;
      }
    }
    return false;
  };
  auto wellFormed = [&](const MSMVResult &r) { return testBidirSearchPart1CaseLambdaWellFormed(snk, isSrc, isSnk, r); };
  testBidirSearchPart1CasePart5();
  const long long p0 = gSearchPops;
  MSMVResult a = multiSourceDijkstra(g, pr, lp, region, src, snk, 1, margin);
  const long long p1 = gSearchPops;
  testBidirSearchPart1CasePart6();
  MSMVResult b = multiSourceDijkstra(g, pr, lp, region, src, snk, 1, margin);
  const long long p2 = gSearchPops;
  testBidirSearchPart1CasePart7();
  MSMVResult c = multiSourceDijkstra(g, pr, lp, region, src, snk, 1, margin);
  const long long p3 = gSearchPops;
  testBidirSearchPart1CasePart8(saved, savedPot, cases, sameFound, zeroCases, potOk, popsPot, zero, costOf, wellFormed, a, b, p2, c, p3);
  const double ca = a.found ? costOf(a) : -1, cb = b.found ? costOf(b) : -2;
  const bool same = a.found && b.found && std::abs(ca - cb) <= 1e-9 * std::max(1.0, ca);
  const bool wf = wellFormed(b);
  testBidirSearchPart1CasePart9(sameCost, valid, pocketCases, popsOne, popsTwo, pocketOne, pocketTwo, firstBad, f, kind, margin, p0, p1, p2, ca, cb, same, wf);
}

// testBidirSearch, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void testBidirSearchPart1(T0 &g, T1 &lp, T2 &region, T3 &saved, T4 &savedPot, T5 &cases, T6 &sameCost, T7 &valid, T8 &sameFound, T9 &zeroCases, T10 &pocketCases, T11 &potOk, T12 &popsOne, T13 &popsTwo, T14 &pocketOne, T15 &pocketTwo, T16 &popsPot, T17 &firstBad) {
  for (int f = 0; f < 120; ++f) {
    testBidirSearchPart1Case(g, lp, region, saved, savedPot, cases, sameCost, valid, sameFound, zeroCases, pocketCases, potOk, popsOne, popsTwo, pocketOne, pocketTwo, popsPot, firstBad, f);
  }
}

// testBidirSearch, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void testBidirSearchPart2(T0 &cases, T1 &sameCost, T2 &valid, T3 &sameFound, T4 &zeroCases, T5 &potOk, T6 &popsOne, T7 &popsTwo, T8 &popsPot, T9 &firstBad) {
  check(cases == 120 && sameFound == 120 && sameCost == 120,
        "two-ended search: the one-ended search's cost on 120 fixtures (" + std::to_string(sameCost) + "/120; " +
            std::to_string(zeroCases) + " with free edges at cost 0)" + (firstBad.empty() ? "" : " -- " + firstBad));
  check(valid == 120, "two-ended search: every route a simple path from a source tile to its sink (" +
                          std::to_string(valid) + "/120)");
  check(potOk == 120, "two-ended search with potentials (value 2): the same cost and a simple source-to-sink path on " +
                          std::to_string(potOk) + "/120 fixtures (" + std::to_string(popsPot) + " expansions; value 1 " +
                          std::to_string(popsTwo) + ", one-ended " + std::to_string(popsOne) + ")");
}

// testBidirSearch, part 3: open ground, the heuristic at full strength (the early rounds): the potentials must take back what the
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void testBidirSearchPart3(T0 &g, T1 &lp, T2 &region, T3 &saved, T4 &savedPot, T5 &pocketCases, T6 &popsOne, T7 &popsTwo, T8 &pocketOne, T9 &pocketTwo) {
  {
    // open ground, the heuristic at full strength (the early rounds): the potentials must take back what the
    // heuristic-free search loses to one-ended A* there
    long long one = 0, two = 0, pot = 0;
    int ok = 0;
    for (int f = 0; f < 30; ++f) {
      Usage u = usageFromCharges(g, std::vector<RoutedNet>{});
      Prices pr(g);
      CostSettings cs;
      cs.model = CostModel::kPresentDemand;
      configureCostModel(pr, u, cs);
      pr.pdIter = 1;
      pr.pdFactor = pdFactorForIter(pr.pdIter);
      std::vector<PathNode> src = {{2 + f % 7, 3 + (f * 5) % 33, 0}};
      std::vector<Point> snk = {{22 + (f * 3) % 16, 2 + (f * 13) % 36}};
      const int amount = 1 + g.minSpacing[0];
      auto costOf = [&](const MSMVResult &r) {
        double c = 0;
        for (size_t k = 0; k + 1 < r.path.size(); ++k) {
          const PathNode &a = r.path[k], &b = r.path[k + 1];
          c += a.y == b.y ? wireCostH(pr, g.hIndex(std::min(a.x, b.x), a.y, 0), amount)
                          : wireCostV(pr, g.vIndex(a.x, std::min(a.y, b.y), 0), amount);
        }
        return c;
      };
      gSearchBidir = false;
      const long long q0 = gSearchPops;
      MSMVResult a = multiSourceDijkstra(g, pr, lp, region, src, snk, 1, 60);
      const long long q1 = gSearchPops;
      gSearchBidir = true;
      gSearchBidirPotentials = false;
      MSMVResult b = multiSourceDijkstra(g, pr, lp, region, src, snk, 1, 60);
      const long long q2 = gSearchPops;
      gSearchBidirPotentials = true;
      MSMVResult c = multiSourceDijkstra(g, pr, lp, region, src, snk, 1, 60);
      const long long q3 = gSearchPops;
      gSearchBidir = saved;
      gSearchBidirPotentials = savedPot;
      ok += a.found && b.found && c.found && std::abs(costOf(a) - costOf(c)) <= 1e-9 * std::max(1.0, costOf(a)) &&
            std::abs(costOf(a) - costOf(b)) <= 1e-9 * std::max(1.0, costOf(a));
      one += q1 - q0;
      two += q2 - q1;
      pot += q3 - q2;
    }
    check(ok == 30 && pot * 2 < two && pot < one * 2,
          "two-ended search with potentials: on open ground under half of value 1's expansions and under twice "
          "one-ended A*'s (" + std::to_string(pot) + " vs " + std::to_string(two) + " vs " + std::to_string(one) + ")");
  }
  check(pocketCases > 20 && pocketTwo * 4 < pocketOne,
        "two-ended search: a sink in a pocket takes under a quarter of the expansions (" + std::to_string(pocketTwo) +
            " vs " + std::to_string(pocketOne) + " on " + std::to_string(pocketCases) + " fixtures; all 120: " +
            std::to_string(popsTwo) + " vs " + std::to_string(popsOne) + ")");
}

// testBidirSearch, part 4: the box-limit proof: a wall whose only gap is outside a margin-6 box -> limited; the whole grid -> never
template <class T0, class T1, class T2, class T3> void testBidirSearchPart4(T0 &g, T1 &lp, T2 &region, T3 &saved) {
  {
    // the box-limit proof: a wall whose only gap is outside a margin-6 box -> limited; the whole grid -> never
    Usage u = usageFromCharges(g, std::vector<RoutedNet>{});
    Prices pr(g);
    CostSettings cs;
    cs.model = CostModel::kPresentDemand;
    configureCostModel(pr, u, cs);
    pr.pdIter = 40;
    pr.pdFactor = pdFactorForIter(pr.pdIter);
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 18; x < 21; ++x) {
        if (y < 30) {
          const size_t e = g.hIndex(x, y, 0);
          u.h[e] = u.capH[e] * 2;
          pr.pdHistH[e] = 8;
        }
      }
    }
    std::vector<PathNode> src = {{10, 10, 0}};
    std::vector<Point> snk = {{30, 10}};
    gSearchBidir = true;
    MSMVResult narrow = multiSourceDijkstra(g, pr, lp, region, src, snk, 1, 6);
    MSMVResult whole = multiSourceDijkstra(g, pr, lp, region, src, snk, 1, 60);
    gSearchBidir = saved;
    check(narrow.found && narrow.boxLimited && whole.found && !whole.boxLimited,
          "two-ended search: box-limited when the wall's gap lies outside a margin-6 box, never with the whole grid");
  }
}

void testBidirSearch() {
  std::string gr = "grid 40 40 2\nvertical capacity 0 20\nhorizontal capacity 20 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nn0 0 2 1\n5 5 1\n15 5 1\n0\n";
  Design d = parse("pd39route_selftest_bidir.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  LayerPlan lp(g);
  SearchRegion region;
  const bool saved = gSearchBidir;
  const bool savedPot = gSearchBidirPotentials;
  int cases = 0, sameCost = 0, valid = 0, sameFound = 0, zeroCases = 0, pocketCases = 0, potOk = 0;
  long long popsOne = 0, popsTwo = 0, pocketOne = 0, pocketTwo = 0, popsPot = 0;
  std::string firstBad;
  testBidirSearchPart1(g, lp, region, saved, savedPot, cases, sameCost, valid, sameFound, zeroCases, pocketCases, potOk, popsOne, popsTwo, pocketOne, pocketTwo, popsPot, firstBad);
  testBidirSearchPart2(cases, sameCost, valid, sameFound, zeroCases, potOk, popsOne, popsTwo, popsPot, firstBad);
  testBidirSearchPart3(g, lp, region, saved, savedPot, pocketCases, popsOne, popsTwo, pocketOne, pocketTwo);
  testBidirSearchPart4(g, lp, region, saved);
}

// Part 148: the slow tier's plateau stop. Three nets on a one-row, one-track grid: the overflow is forced, so
// the slow tier's best never falls. With the stop (window 3, any gain, floor 1) it ends early with the same
// best and the same routes as the full slow budget; with the floor above the best it runs the full budget.
void testSlowPlateauStop() {
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  Design d = parse("pd39route_selftest_slowplateau.gr", row);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  auto run = [&](int window, long long floor) {
    const SlowPlateau saved = gSlowPlateau;
    gSlowPlateau = SlowPlateau{window, 0.01, floor};
    RunReport r = route(d, 2, 30, 0.02, 1.0, HistMode::kAdditive, 1.0, 1, false, true, 1.0, 0.0, true, true, true, 8,
                        BoxGrowth{}, cs, AcceptMode::kKeep, false, -1);
    gSlowPlateau = saved;
    return r;
  };
  RunReport full = run(0, 0), stop = run(3, 1), high = run(3, 1000000);
  bool same = full.nets.size() == stop.nets.size();
  for (size_t i = 0; same && i < full.nets.size(); ++i) {
    same = full.nets[i].segs.size() == stop.nets[i].segs.size();
    for (size_t k = 0; same && k < full.nets[i].segs.size(); ++k) {
      same = full.nets[i].segs[k].x1 == stop.nets[i].segs[k].x1 && full.nets[i].segs[k].y1 == stop.nets[i].segs[k].y1 &&
             full.nets[i].segs[k].x2 == stop.nets[i].segs[k].x2 && full.nets[i].segs[k].y2 == stop.nets[i].segs[k].y2;
    }
  }
  check(!full.slowPlateaued && stop.slowPlateaued && !high.slowPlateaued && stop.roundsRun < full.roundsRun &&
            stop.bestOverflow == full.bestOverflow && full.bestOverflow > 0 && same,
        "slow-tier plateau stop: a flat best stops early (" + std::to_string(stop.roundsRun) + " vs " +
            std::to_string(full.roundsRun) + " rounds) with the same best and routes; not below its floor");
}

// Part 173: the slow tier's capacity cut. A one-row grid, 3 nets on 1 track per edge: full cut (1 track, floored at
// half of 2 units -> 1): an edge at capacity beside an overflowed one counts as overflowed, price only it does not.
// Through route(): the reported best and the returned routes are real overflow, cut or not, in both modes.
void testSlowCut() {
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 4 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 5\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\nnD 3 2 1\n5 5 1\n75 5 1\nnE 4 2 1\n5 5 1\n75 5 1\n0\n";
  Design d = parse("pd39route_selftest_slowcut.gr", row);
  const RoutingGrid &g = d.grid;
  const SlowCutSettings saved = gSlowCut;
  const size_t hot = g.hIndex(3, 0, 0), side = g.hIndex(4, 0, 0), far = g.hIndex(0, 0, 0);
  auto boundary = [&](bool full, int every, long long below) {
    gSlowCut = SlowCutSettings{1, 1, below, every, full};
    Usage u(g);
    Prices pr(g);
    u.h[hot] = u.capH[hot] + 2; // overflowed
    u.h[side] = u.capH[side];   // at capacity, legal
    u.h[far] = u.capH[far];     // at capacity, outside the zone
    SlowCut c;
    const int realSide = u.capH[side], realFar = u.capH[far];
    c.step(g, u, pr, 0, 2, false);
    bool started = c.on() && c.startRound() == 0;
    bool capsFull = u.capH[side] == virtualCap(realSide, 2) && u.capH[side] < realSide && u.capH[far] == realFar;
    bool capsPrice = u.capH[side] == realSide && pr.vredH != nullptr;
    long long real = c.realOverflow(g, u);
    bool sideOver = u.h[side] > u.capH[side];
    return std::make_tuple(started, capsFull, capsPrice, real, sideOver);
  };
  auto [sf, capsF, unusedF, realF, overF] = boundary(true, 0, 10);
  auto [sp, unusedP, capsP, realP, overP] = boundary(false, 0, 10);
  (void)unusedF;
  (void)unusedP;
  auto [sn, a1, a2, a3, a4] = boundary(true, 0, 1); // 2 > below: not yet
  (void)a1;
  (void)a2;
  (void)a3;
  (void)a4;
  check(sf && capsF && realF == 2 && overF, "slow cut, full: a zone edge at capacity counts as overflowed, an edge "
                                            "outside keeps its capacity, and real overflow stays 2");
  check(sp && capsP && realP == 2 && !overP, "slow cut, price only: capacities untouched, the cost seam set");
  check(!sn, "slow cut: does not start above `below`");
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  auto run = [&](const SlowCutSettings &c) {
    gSlowCut = c;
    return route(d, 2, 12, 0.02, 1.0, HistMode::kAdditive, 1.0, 1, false, true, 1.0, 0.0, true, true, true, 8,
                 BoxGrowth{}, cs, AcceptMode::kKeep, false, -1);
  };
  RunReport none = run(SlowCutSettings{});
  RunReport price = run(SlowCutSettings{1, 1, 1000000, 0, false});
  RunReport full = run(SlowCutSettings{1, 1, 1000000, 2, true});
  gSlowCut = saved;
  check(none.slowCutRound == -1 && price.slowCutRound == 0 && full.slowCutRound == 0, "slow cut: starts at the first boundary");
  check(none.bestOverflow > 0 && price.bestOverflow == totalOverflow(g, usageFromCharges(g, price.nets)) &&
            full.bestOverflow == totalOverflow(g, usageFromCharges(g, full.nets)) && full.bestOverflow == none.bestOverflow,
        "slow cut: the best reported is the returned routes' real overflow (" + std::to_string(full.bestOverflow) + ")");
}

// Part 186: the slow tier's over-capacity cost. The row fixture of testSlowCut (5 nets on 2 tracks: overflow is
// forced): with no gate it prices from round 0; gated below the forced overflow it never starts and the routes are
// the run without it, net for net; on, the best reported is the returned routes' real overflow.
void testSlowOver() {
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 4 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 5\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\nnD 3 2 1\n5 5 1\n75 5 1\nnE 4 2 1\n5 5 1\n75 5 1\n0\n";
  Design d = parse("pd39route_selftest_slowover.gr", row);
  const RoutingGrid &g = d.grid;
  const SlowOverSettings saved = gSlowOver;
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  auto run = [&](const SlowOverSettings &o) {
    gSlowOver = o;
    return route(d, 2, 12, 0.02, 1.0, HistMode::kAdditive, 1.0, 1, false, true, 1.0, 0.0, true, true, true, 8,
                 BoxGrowth{}, cs, AcceptMode::kKeep, false, -1);
  };
  RunReport none = run(SlowOverSettings{});
  RunReport on = run(SlowOverSettings{0, LLONG_MAX});
  RunReport gated = run(SlowOverSettings{0, 1});
  gSlowOver = saved;
  bool same = none.nets.size() == gated.nets.size();
  for (size_t i = 0; same && i < none.nets.size(); ++i) {
    same = none.nets[i].segs.size() == gated.nets[i].segs.size();
    for (size_t k = 0; same && k < none.nets[i].segs.size(); ++k) {
      same = none.nets[i].segs[k].x1 == gated.nets[i].segs[k].x1 && none.nets[i].segs[k].y1 == gated.nets[i].segs[k].y1 &&
             none.nets[i].segs[k].x2 == gated.nets[i].segs[k].x2 && none.nets[i].segs[k].y2 == gated.nets[i].segs[k].y2;
    }
  }
  check(none.slowOverRound == -1 && on.slowOverRound == 0 && gated.slowOverRound == -1,
        "slow over-capacity cost: from round 0 ungated, never above its gate, never when off");
  check(none.bestOverflow > 0 && same && gated.bestOverflow == none.bestOverflow,
        "slow over-capacity cost: gated off, the run is the run without it");
  check(on.bestOverflow == totalOverflow(g, usageFromCharges(g, on.nets)),
        "slow over-capacity cost: the best reported is the returned routes' real overflow (" +
            std::to_string(on.bestOverflow) + ")");
}

// Part 147: annealed refinement. The acceptance rule: off -> a worse reroute is always reverted; on at a
// very high temperature nearly always kept, at a very low one never; a better or equal reroute is never
// reverted; the same seed draws the same decisions. The stage with annealing on the row fixture still ends
// at its best state (no worse than its start), every net connected, and repeats exactly.
// testAnnealedRefinement, part 1: the next statements of the test
void testAnnealedRefinementPart1() {
  gAnneal = AnnealState{};
}

// testAnnealedRefinement, part 2: the next statements of the test
void testAnnealedRefinementPart2() {
  gAnneal.on = true;
  gAnneal.rng = 42;
  gAnneal.T = 1e9;
}

// testAnnealedRefinement, part 3: the next statements of the test
template <class T0> void testAnnealedRefinementPart3(T0 &keptHot) {
  for (int i = 0; i < 1000; ++i) {
    keptHot += !revertReroute(AcceptMode::kRevert, 3, 5);
  }
  gAnneal.T = 1e-9;
}

// testAnnealedRefinement, part 4: the next statements of the test
template <class T0> void testAnnealedRefinementPart4(T0 &keptCold) {
  for (int i = 0; i < 1000; ++i) {
    keptCold += !revertReroute(AcceptMode::kRevert, 3, 5);
  }
  gAnneal.T = 1.0; // exp(-2) ~ 0.135
  gAnneal.rng = 7;
}

// testAnnealedRefinement, part 5: the next statements of the test
template <class T0, class T1> void testAnnealedRefinementPart5(T0 &d1, T1 &d2) {
  for (int i = 0; i < 2000; ++i) {
    d1.push_back(revertReroute(AcceptMode::kRevert, 3, 5));
  }
  gAnneal.rng = 7;
  for (int i = 0; i < 2000; ++i) {
    d2.push_back(revertReroute(AcceptMode::kRevert, 3, 5));
  }
}

// testAnnealedRefinement, part 6: the next statements of the test
template <class T0, class T1> void testAnnealedRefinementPart6(T0 &d1, T1 &keptMid) {
  for (bool r : d1) {
    keptMid += !r;
  }
}

// testAnnealedRefinement, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void testAnnealedRefinementPart7(T0 &saved, T1 &offReverts, T2 &keptHot, T3 &keptCold, T4 &d1, T5 &d2, T6 &keptMid, T7 &betterKept) {
  gAnneal = saved;
  check(offReverts && keptHot >= 999 && keptCold == 0 && betterKept,
        "annealing acceptance: off reverts worse; very hot keeps worse (" + std::to_string(keptHot) +
            "/1000), very cold keeps none; better is never reverted");
  check(d1 == d2 && keptMid > 200 && keptMid < 340,
        "annealing acceptance: seeded and reproducible; at T 1 a 2-unit worse reroute kept " +
            std::to_string(keptMid) + "/2000 times (exp(-2) ~ 270)");
}

// testAnnealedRefinementLambdaRunRow: the body of the helper runRow of testAnnealedRefinement.
auto testAnnealedRefinementLambdaRunRow(std::vector<std::vector<Seg>> &out, RefineReport &rr) {
  Design d = parse("pd39route_selftest_anneal.gr", kThreeOnOneRowGr);
  std::vector<RoutedNet> nets(3);
  for (int i = 0; i < 3; ++i) {
    nets[i].net = &d.nets[i];
    nets[i].segs = {{0, 1, 0, 7, 1, 0}};
  }
  prepareFor2DRefine(d, nets);
  RefineSettings rs;
  rs.accept = AcceptMode::kRevert;
  rs.pieces = true;
  rs.annealT0 = 2.0;
  rs.annealAlpha = 0.8;
  rr = refine2D(d, nets, rs, false);
  out.clear();
  bool conn = true;
  for (const RoutedNet &rn : nets) {
    out.push_back(rn.segs);
    conn = conn && segsConnected(rn.segs);
  }
  if (!conn) {
    out.clear();
  }
}

// testAnnealedRefinement, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testAnnealedRefinementPart8(T0 &runRow, T1 &a, T2 &b, T3 &ra, T4 &rb) {
  runRow(a, ra);
  runRow(b, rb);
}

// testAnnealedRefinement, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testAnnealedRefinementPart9(T0 &a, T1 &b, T2 &ra, T3 &rb, T4 &same) {
  for (size_t i = 0; same && i < a.size(); ++i) {
    same = a[i].size() == b[i].size();
    for (size_t k = 0; same && k < a[i].size(); ++k) {
      same = a[i][k].x1 == b[i][k].x1 && a[i][k].y1 == b[i][k].y1 && a[i][k].x2 == b[i][k].x2 &&
             a[i][k].y2 == b[i][k].y2;
    }
  }
  check(same && ra.after <= ra.before && ra.after == rb.after && !gAnneal.on,
        "annealed refinement: ends at its best (" + std::to_string(ra.after) + " from " + std::to_string(ra.before) +
            "), every net connected, the same routes twice, annealing off afterwards");
}

void testAnnealedRefinement() {
  const AnnealState saved = gAnneal;
  testAnnealedRefinementPart1();
  bool offReverts = revertReroute(AcceptMode::kRevert, 3, 5) && !revertReroute(AcceptMode::kRevert, 5, 5) &&
                    !revertReroute(AcceptMode::kRevert, 5, 3) && !revertReroute(AcceptMode::kKeep, 3, 5);
  testAnnealedRefinementPart2();
  int keptHot = 0;
  testAnnealedRefinementPart3(keptHot);
  int keptCold = 0;
  testAnnealedRefinementPart4(keptCold);
  std::vector<bool> d1, d2;
  testAnnealedRefinementPart5(d1, d2);
  int keptMid = 0;
  testAnnealedRefinementPart6(d1, keptMid);
  const bool betterKept = !revertReroute(AcceptMode::kRevert, 5, 3);
  testAnnealedRefinementPart7(saved, offReverts, keptHot, keptCold, d1, d2, keptMid, betterKept);
  auto runRow = [&](std::vector<std::vector<Seg>> &out, RefineReport &rr) { return testAnnealedRefinementLambdaRunRow(out, rr); };
  std::vector<std::vector<Seg>> a, b;
  RefineReport ra, rb;
  testAnnealedRefinementPart8(runRow, a, b, ra, rb);
  bool same = !a.empty() && a.size() == b.size();
  testAnnealedRefinementPart9(a, b, ra, rb, same);
}

// Part 146: the region stage's early stop. A start above the threshold that is not beaten by the round limit
// stops there with its start back (the round count and the aborted flag say so); below the threshold, or
// with the stop off, the stage runs as before, with the same routes.
void testRegionAbort() {
  // Three nets on a one-row grid with one track: the overflow is forced, so no round can beat the start.
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  Design d = parse("pd39route_selftest_abort.gr", row);
  auto fresh = [&]() {
    std::vector<RoutedNet> nets(3);
    for (int i = 0; i < 3; ++i) {
      nets[i].net = &d.nets[i];
      nets[i].segs = {{0, 0, 0, 7, 0, 0}};
    }
    prepareFor2DRefine(d, nets);
    return nets;
  };
  auto segsOf = [](const std::vector<RoutedNet> &ns) {
    std::vector<std::vector<Seg>> out;
    for (const RoutedNet &rn : ns) {
      out.push_back(rn.segs);
    }
    return out;
  };
  auto same = [](const std::vector<std::vector<Seg>> &a, const std::vector<std::vector<Seg>> &b) {
    if (a.size() != b.size()) {
      return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i].size() != b[i].size()) {
        return false;
      }
      for (size_t k = 0; k < a[i].size(); ++k) {
        if (a[i][k].x1 != b[i][k].x1 || a[i][k].y1 != b[i][k].y1 || a[i][k].x2 != b[i][k].x2 ||
            a[i][k].y2 != b[i][k].y2) {
          return false;
        }
      }
    }
    return true;
  };
  RegionSettings rs;
  rs.enabled = true;
  rs.rounds = 30;
  std::vector<RoutedNet> a = fresh(), b = fresh(), c = fresh();
  RegionReport off = regionNegotiate(d, b, rs, false);
  RegionSettings ab = rs;
  ab.abortAbove = 1;
  ab.abortRounds = 3;
  RegionReport on = regionNegotiate(d, a, ab, false);
  RegionSettings hi = ab;
  hi.abortAbove = 1000000; // the start is below this threshold: no stop
  RegionReport below = regionNegotiate(d, c, hi, false);
  check(off.after == off.before && off.roundsRun > 3, "region abort fixture: forced overflow, no round beats the start");
  check(on.aborted && on.roundsRun == 3 && on.after == on.before && same(segsOf(a), segsOf(b)),
        "region abort: a start above the threshold, not beaten by round 3, stops there with the same routes");
  check(!below.aborted && below.roundsRun == off.roundsRun && same(segsOf(c), segsOf(b)),
        "region abort: below the threshold the stage runs exactly as with the stop off");
}

// Part 144: damping. The route-change discount scales only the congestion part of a stamped edge's cost (the
// WL term, the heuristic's floor, stays whole); unstamped edges are unchanged. With either damping setting the
// region stage still clears the three-nets-on-one-row fixture; the portfolio keys parse.
void testRegionDamping() {
  Design d = parse("pd39route_selftest_damp.gr", kThreeOnOneRowGr);
  const RoutingGrid &g = d.grid;
  Usage u = usageFromCharges(g, std::vector<RoutedNet>{});
  u.h[g.hIndex(2, 1, 0)] = 4; // over capacity 2: a large congestion term
  Prices pr(g);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  const size_t e = g.hIndex(2, 1, 0), f = g.hIndex(3, 1, 0);
  const double ce = wireCostH(pr, e, 2), cf = wireCostH(pr, f, 2), wl = pdWl(pr);
  std::vector<uint32_t> incH(u.h.size(), 0), incV(u.v.size(), 0);
  incH[e] = 7;
  pr.incH = &incH;
  pr.incV = &incV;
  pr.incStamp = 7;
  pr.incBeta = 0.5;
  const double de = wireCostH(pr, e, 2), df = wireCostH(pr, f, 2);
  check(std::abs(de - (wl + 0.5 * (ce - wl))) < 1e-9 * ce && df == cf && de >= heuristicScale(pr) && de < ce,
        "region damping: a stamped edge pays the WL term plus half its congestion term; others unchanged");
  bool ok = true;
  for (int mode = 0; mode < 2; ++mode) {
    std::vector<RoutedNet> nets(3);
    for (int i = 0; i < 3; ++i) {
      nets[i].net = &d.nets[i];
      nets[i].segs = {{0, 1, 0, 7, 1, 0}};
    }
    prepareFor2DRefine(d, nets);
    RegionSettings rs;
    rs.enabled = true;
    if (mode == 0) {
      rs.damp = 0.5;
    } else {
      rs.cooldown = 1;
    }
    RegionReport rr = regionNegotiate(d, nets, rs, false);
    bool conn = true;
    for (const RoutedNet &rn : nets) {
      conn = conn && segsConnected(rn.segs);
    }
    ok = ok && rr.after == 0 && conn;
  }
  check(ok, "region stage with damping 0.5, and with a 1-round cooldown: zero overflow, every net connected");
  RegionSettings v;
  std::string err;
  check(applyRegionVariant("damp=0.3,cool=2", v, err) && v.damp == 0.3 && v.cooldown == 2 &&
            !applyRegionVariant("damp=1.5", v, err) && !applyRegionVariant("cool=0.5", v, err),
        "portfolio variant parse: damp (0-1) and cool (an integer)");
}

// Part 141: the reclaim path's own region box cap (RegionSettings::boxCapB): on testLowMemFallbackMatches'
// fixture (A at 0 <= the threshold, so B runs), path A's last margin stays within boxCap and B's within
// boxCapB; boxCapB unset (-1) gives B the same cap as A.
void testReclaimPathBoxCap() {
  const char *gr = "grid 16 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 4\n"
                   "nA 0 2 1\n5 15 1\n55 15 1\n"
                   "nD 1 2 1\n105 15 1\n155 15 1\n"
                   "nB 2 2 1\n105 35 1\n155 35 1\n"
                   "nC 3 2 1\n105 35 1\n155 35 1\n0\n";
  RefineSettings refine;
  refine.iters = 5;
  ReclaimSettings rs;
  rs.ratio = 1.2;
  rs.minExcess = 2;
  auto run = [&](int capB) {
    RegionSettings region;
    region.enabled = true;
    region.rounds = 20;
    region.expand = 0;
    region.boxInit = 5; // round 0's margin is min(5, cap): the cap shows from the first round
    region.boxGrow = 1;
    region.boxCap = 2;
    region.boxCapB = capB;
    Design d = parse("pd39route_selftest_capb.gr", gr);
    std::vector<RoutedNet> nets(4);
    for (int i = 0; i < 4; ++i) {
      nets[i].net = &d.nets[i];
    }
    nets[0].segs = {{0, 1, 0, 0, 0, 0}, {0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 1, 0}};
    nets[1].segs = {{10, 1, 0, 10, 0, 0}, {10, 0, 0, 15, 0, 0}, {15, 0, 0, 15, 1, 0}};
    nets[2].segs = {{10, 3, 0, 15, 3, 0}};
    nets[3].segs = {{10, 3, 0, 15, 3, 0}};
    prepareFor2DRefine(d, nets);
    return reclaimWithFallback(d, nets, rs, region, refine, false, false, 0);
  };
  FallbackReport same = run(-1), wide = run(7);
  check(same.ranB && wide.ranB && same.regionA.lastMargin == 2 && same.regionB.lastMargin == 2 &&
            wide.regionA.lastMargin == 2 && wide.regionB.roundsRun >= 1 && wide.regionB.lastMargin > 2 &&
            wide.regionB.lastMargin <= 7,
        "reclaim path's box cap: A keeps the region cap; B uses its own (" +
            std::to_string(wide.regionB.lastMargin) + " after " + std::to_string(wide.regionB.roundsRun) +
            " rounds), the region cap when unset");
}

// pd35route (memory): the low-memory fallback keeps exactly the routes the
// sequential fallback keeps, on testFallbackAFirstThreshold's fixtures:
// A at 0 <= threshold (B runs and wins) and A above it (B never runs).
// testLowMemFallbackMatches, part 1: the next statements of the test
template <class T0> void testLowMemFallbackMatchesPart1(T0 &region) {
  region.enabled = true;
  region.rounds = 20;
  region.expand = 0;
}

// testLowMemFallbackMatches, part 2: the next statements of the test
template <class T0> void testLowMemFallbackMatchesPart2(T0 &refine) {
  refine.iters = 5;
}

// testLowMemFallbackMatches, part 3: the next statements of the test
template <class T0> void testLowMemFallbackMatchesPart3(T0 &rs) {
  rs.ratio = 1.2;
  rs.minExcess = 2;
}
