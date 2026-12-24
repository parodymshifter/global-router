// pd39_selftest9.h -- part 9 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


inline void testWallAwareHeuristic() {
  std::string gr = "grid 40 40 2\nvertical capacity 0 20\nhorizontal capacity 20 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nn0 0 2 1\n5 5 1\n15 5 1\n0\n";
  Design d = parse("pd39route_selftest_coarseh.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  LayerPlan lp(g);
  SearchRegion region;
  WallTally tally;
  testWallAwareHeuristicPart1(g, lp, region, tally);
  testWallAwareHeuristicPart2(g, tally);
}

// Part 197: the two-ended search (PD39ROUTE_SEARCH_BIDIR) against the one-ended one, search by search.
// R4 (2026-12-17): the trace writers that flush from a destructor must not end the program when the flush throws. A normal flush runs once, an
// exception of either kind (std::exception, anything else) and an empty function are each caught, and each failure names what it was writing.
inline void testGuardedFlushSurvivesAThrowingFlush() {
  int ran = 0;
  check(guardedFlush([&] { ++ran; }, "a counter", false) && ran == 1, "guardedFlush runs the flush once and reports success");
  const bool a = guardedFlush([] { throw std::runtime_error("disk full"); }, "a trace", false);
  const bool b = guardedFlush([] { throw 7; }, "a trace", false);
  const bool c = guardedFlush(std::function<void()>{}, "an unset flush", false);
  check(!a && !b && !c, "guardedFlush returns false, and does not end the program, when the flush throws, throws a non-exception, or is empty");
}

#include "pd39_selftest_bidir.h"

// Part 148: the slow tier's plateau stop. Three nets on a one-row, one-track grid: the overflow is forced, so
// the slow tier's best never falls. With the stop (window 3, any gain, floor 1) it ends early with the same
// best and the same routes as the full slow budget; with the floor above the best it runs the full budget.
inline void testSlowPlateauStop() {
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
    RunReport r = route(d, {2, 30, 0.02, {1.0, HistMode::kAdditive, 1.0, 1, false, true, 1.0, 0.0}, true, true, true, 8,
                        BoxGrowth{}, cs, AcceptMode::kKeep, false, -1});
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
inline void testSlowCut() {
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
    return route(d, {2, 12, 0.02, {1.0, HistMode::kAdditive, 1.0, 1, false, true, 1.0, 0.0}, true, true, true, 8,
                 BoxGrowth{}, cs, AcceptMode::kKeep, false, -1});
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
inline void testSlowOver() {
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
    return route(d, {2, 12, 0.02, {1.0, HistMode::kAdditive, 1.0, 1, false, true, 1.0, 0.0}, true, true, true, 8,
                 BoxGrowth{}, cs, AcceptMode::kKeep, false, -1});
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
inline void testAnnealedRefinementPart1() {
  gAnneal = AnnealState{};
}

// testAnnealedRefinement, part 2: the next statements of the test
inline void testAnnealedRefinementPart2() {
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
inline void testAnnealedRefinementPart7(bool offReverts, int keptHot, int keptCold, const std::vector<bool> &d1, const std::vector<bool> &d2,
                                        int keptMid, bool betterKept) {
  check(offReverts && keptHot >= 999 && keptCold == 0 && betterKept,
        "annealing acceptance: off reverts worse; very hot keeps worse (" + std::to_string(keptHot) +
            "/1000), very cold keeps none; better is never reverted");
  check(d1 == d2 && keptMid > 200 && keptMid < 340,
        "annealing acceptance: seeded and reproducible; at T 1 a 2-unit worse reroute kept " +
            std::to_string(keptMid) + "/2000 times (exp(-2) ~ 270)");
}

// testAnnealedRefinementLambdaRunRow: the body of the helper runRow of testAnnealedRefinement.
inline auto testAnnealedRefinementLambdaRunRow(std::vector<std::vector<Seg>> &out, RefineReport &rr) {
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

inline void testAnnealedRefinement() {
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
  gAnneal = saved;
  testAnnealedRefinementPart7(offReverts, keptHot, keptCold, d1, d2, keptMid, betterKept);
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
inline void testRegionAbort() {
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
inline void testRegionDamping() {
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
inline void testReclaimPathBoxCap() {
  const char *gr = kDetourGr;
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
    return reclaimWithFallback(d, nets, rs, region, refine, false, {false, 0});
  };
  FallbackReport same = run(-1), wide = run(7);
  check(same.ranB && wide.ranB && same.regionA.lastMargin == 2 && same.regionB.lastMargin == 2 &&
            wide.regionA.lastMargin == 2 && wide.regionB.roundsRun >= 1 && wide.regionB.lastMargin > 2 &&
            wide.regionB.lastMargin <= 7,
        "reclaim path's box cap: A keeps the region cap; B uses its own (" +
            std::to_string(wide.regionB.lastMargin) + " after " + std::to_string(wide.regionB.roundsRun) +
            " rounds), the region cap when unset");
}
