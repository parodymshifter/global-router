// pd39_selftest7.h -- part 7 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// pd18route: on pd9route's single-row fixture (three nets, 8 x 1, slow
// tier with keep), a stop threshold above the starting overflow stops the tier
// after slow round 0 (2 rounds run in all). With the reclaim at the stop
// on, the first stop runs the pass and the tier continues: more rounds run,
// one reclaim is reported, and every net is still connected. The settings
// parse and reject bad input.
void testSlowTierReclaim() {
  // pd9route's non-convergent fixture: three nets on a single row with
  // room for one, so overflow can never reach zero and the stop threshold
  // is what ends the tier.
  const char *gr = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                   "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  auto runOnce = [&](bool atStop) {
    Design d = parse("pd18route_selftest_row.gr", gr);
    SlowReclaim saved = gSlowReclaim;
    gSlowReclaim = SlowReclaim{};
    gSlowReclaim.atStop = atStop;
    gSlowReclaim.settings.enabled = true;
    gSlowReclaim.settings.ratio = 1.01;
    gSlowReclaim.settings.minExcess = 1;
    RunReport rep = route(d, 1, 20, 0.02, 0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0, true, true, true, 8,
                          BoxGrowth{}, cs, AcceptMode::kKeep, true, 1000000);
    gSlowReclaim = saved;
    bool connected = rep.nets.size() == 3;
    for (const RoutedNet &rn : rep.nets) {
      connected = connected && segsConnected(rn.segs);
    }
    return std::make_tuple(rep.roundsRun, rep.slowReclaims, connected);
  };
  auto [roundsOff, reclaimsOff, okOff] = runOnce(false);
  auto [roundsOn, reclaimsOn, okOn] = runOnce(true);
  check(roundsOff == 2 && reclaimsOff == 0 && okOff, "no reclaim: the threshold stops the tier after slow round 0 (" +
                                                          std::to_string(roundsOff) + " rounds)");
  check(reclaimsOn == 1 && roundsOn == roundsOff + 1 && okOn,
        "reclaim at the stop: one pass, the tier continues (" + std::to_string(roundsOn) + " rounds), nets connected");
  SlowReclaim p;
  std::string err;
  check(parseSlowReclaim("1", "25", p, err) && p.atStop && p.every == 25, "slow-tier reclaim settings parse exactly");
  check(!parseSlowReclaim("on", nullptr, p, err) && !parseSlowReclaim(nullptr, "-1", p, err),
        "bad flag or negative period rejected");
}

// pd19route: the choice rule, then both paths on pd17route's 16 x 5
// fixture (A and D detoured, B and C sharing row 3). Whatever the region
// stage and refinement make of each path, the kept state is the better of
// the two by (overflow, then wire), and the report's numbers are the kept
// state's own.
void testReclaimFallback() {
  check(fallbackPrefersB(5, 100, 4, 200) && !fallbackPrefersB(4, 200, 5, 100), "lower overflow wins, whatever the wire");
  check(fallbackPrefersB(4, 200, 4, 199) && !fallbackPrefersB(4, 200, 4, 200) && !fallbackPrefersB(4, 199, 4, 200),
        "tied overflow: strictly less wire wins; a full tie keeps A");
  const char *gr = "grid 16 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 4\n"
                   "nA 0 2 1\n5 15 1\n55 15 1\n"
                   "nD 1 2 1\n105 15 1\n155 15 1\n"
                   "nB 2 2 1\n105 35 1\n155 35 1\n"
                   "nC 3 2 1\n105 35 1\n155 35 1\n0\n";
  Design d = parse("pd19route_selftest_fallback.gr", gr);
  std::vector<RoutedNet> nets(4);
  for (int i = 0; i < 4; ++i) {
    nets[i].net = &d.nets[i];
  }
  nets[0].segs = {{0, 1, 0, 0, 0, 0}, {0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 1, 0}};
  nets[1].segs = {{10, 1, 0, 10, 0, 0}, {10, 0, 0, 15, 0, 0}, {15, 0, 0, 15, 1, 0}};
  nets[2].segs = {{10, 3, 0, 15, 3, 0}};
  nets[3].segs = {{10, 3, 0, 15, 3, 0}};
  prepareFor2DRefine(d, nets);
  ReclaimSettings rs;
  rs.ratio = 1.2;
  rs.minExcess = 2;
  RegionSettings region;
  region.enabled = true;
  region.rounds = 20;
  region.expand = 0; // the box stays on row 3, so path A's region stage leaves A's and D's detours alone
  RefineSettings refine;
  refine.iters = 5;
  FallbackReport fr = reclaimWithFallback(d, nets, rs, region, refine, false);
  long long ov = totalOverflow(d.grid, usageFromCharges(d.grid, nets)), w = totalWire2D(nets);
  long long wantOv = fr.tookB ? fr.overflowB : fr.overflowA, wantW = fr.tookB ? fr.wireB : fr.wireA;
  check(ov == wantOv && w == wantW, "the kept state carries the kept path's numbers (overflow " + std::to_string(ov) +
                                        ", wire " + std::to_string(w) + ")");
  check(fr.tookB == fallbackPrefersB(fr.overflowA, fr.wireA, fr.overflowB, fr.wireB) &&
            !fallbackPrefersB(fr.tookB ? fr.overflowB : fr.overflowA, fr.tookB ? fr.wireB : fr.wireA,
                              fr.tookB ? fr.overflowA : fr.overflowB, fr.tookB ? fr.wireA : fr.wireB),
        "the kept path is never worse than the other (A " + std::to_string(fr.overflowA) + "/" + std::to_string(fr.wireA) +
            ", B " + std::to_string(fr.overflowB) + "/" + std::to_string(fr.wireB) + ")");
  check(fr.reclaim.candidates == 2 && fr.tookB && fr.wireB < fr.wireA,
        "here both detours are reclaimable, so B wins on wire");
  bool connected = true;
  for (const RoutedNet &rn : nets) {
    connected = connected && segsConnected(rn.segs);
  }
  check(connected, "every net still connects its pins");
}

// pd20route: on pd19route's fallback fixture, where B reaches zero, the
// B-first order keeps B without running A, and its kept state is byte for
// byte the both-paths order's.
void testFallbackBFirst() {
  const char *gr = "grid 16 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 4\n"
                   "nA 0 2 1\n5 15 1\n55 15 1\n"
                   "nD 1 2 1\n105 15 1\n155 15 1\n"
                   "nB 2 2 1\n105 35 1\n155 35 1\n"
                   "nC 3 2 1\n105 35 1\n155 35 1\n0\n";
  auto run = [&](bool bFirst, FallbackReport &fr) {
    Design d = parse("pd20route_selftest_fallback.gr", gr);
    std::vector<RoutedNet> nets(4);
    for (int i = 0; i < 4; ++i) {
      nets[i].net = &d.nets[i];
    }
    nets[0].segs = {{0, 1, 0, 0, 0, 0}, {0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 1, 0}};
    nets[1].segs = {{10, 1, 0, 10, 0, 0}, {10, 0, 0, 15, 0, 0}, {15, 0, 0, 15, 1, 0}};
    nets[2].segs = {{10, 3, 0, 15, 3, 0}};
    nets[3].segs = {{10, 3, 0, 15, 3, 0}};
    prepareFor2DRefine(d, nets);
    ReclaimSettings rs;
    rs.ratio = 1.2;
    rs.minExcess = 2;
    RegionSettings region;
    region.enabled = true;
    region.rounds = 20;
    region.expand = 0;
    RefineSettings refine;
    refine.iters = 5;
    fr = reclaimWithFallback(d, nets, rs, region, refine, false, bFirst);
    std::vector<std::vector<Seg>> out;
    for (const RoutedNet &rn : nets) {
      out.push_back(rn.segs);
    }
    return out;
  };
  FallbackReport both, bfirst;
  auto segsBoth = run(false, both);
  auto segsB = run(true, bfirst);
  bool same = segsBoth.size() == segsB.size();
  for (size_t i = 0; same && i < segsBoth.size(); ++i) {
    same = segsBoth[i].size() == segsB[i].size();
    for (size_t k = 0; same && k < segsBoth[i].size(); ++k) {
      const Seg &a = segsBoth[i][k], &c = segsB[i][k];
      same = a.x1 == c.x1 && a.y1 == c.y1 && a.l1 == c.l1 && a.x2 == c.x2 && a.y2 == c.y2 && a.l2 == c.l2;
    }
  }
  check(both.ranA && both.tookB && !bfirst.ranA && bfirst.tookB && bfirst.overflowB == 0,
        "B reaches zero: the B-first order keeps B and never runs A");
  check(same && bfirst.wireB == both.wireB, "and the kept routes are identical to the both-paths order's");
}

// pd21route: on pd19route's fallback fixture A reaches 0 overflow (wire
// 26) and B 0 (wire 22). With threshold 0, A is at the threshold, B runs
// and wins, and the kept routes equal the both-paths order's. With a
// threshold of -1 the call is pd20route's (both paths). A case where A
// ends above the threshold: three nets on a one-track row (residue never
// clears) -- B is never run and A is kept.
void testFallbackAFirstThreshold() {
  const char *gr = "grid 16 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 4\n"
                   "nA 0 2 1\n5 15 1\n55 15 1\n"
                   "nD 1 2 1\n105 15 1\n155 15 1\n"
                   "nB 2 2 1\n105 35 1\n155 35 1\n"
                   "nC 3 2 1\n105 35 1\n155 35 1\n0\n";
  RegionSettings region;
  region.enabled = true;
  region.rounds = 20;
  region.expand = 0;
  RefineSettings refine;
  refine.iters = 5;
  ReclaimSettings rs;
  rs.ratio = 1.2;
  rs.minExcess = 2;
  auto run = [&](long long aMax, FallbackReport &fr) {
    Design d = parse("pd21route_selftest_fallback.gr", gr);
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
    return totalWire2D(nets);
  };
  FallbackReport both, afirst;
  long long wBoth = run(-1, both), wA = run(0, afirst);
  check(afirst.ranA && afirst.ranB && afirst.tookB && wA == wBoth && afirst.overflowA == 0,
        "A ends at 0 <= threshold 0: B runs and wins, same kept wire as both paths (" + std::to_string(wA) + ")");
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  Design d = parse("pd21route_selftest_row.gr", row);
  std::vector<RoutedNet> nets(3);
  for (int i = 0; i < 3; ++i) {
    nets[i].net = &d.nets[i];
    nets[i].segs = {{0, 0, 0, 7, 0, 0}};
  }
  prepareFor2DRefine(d, nets);
  FallbackReport stuck = reclaimWithFallback(d, nets, rs, region, refine, false, false, 10);
  check(stuck.overflowA > 10 && !stuck.ranB && !stuck.tookB,
        "A ends above the threshold (" + std::to_string(stuck.overflowA) + " > 10): B never runs, A kept");
}

// pd22route: the virtual capacity arithmetic, hand-checked: k units less,
// floored at ceil(cap / 2); zero / negative capacity and zero reduction
// unchanged.
void testVirtualCapArithmetic() {
  check(virtualCap(10, 4) == 6 && virtualCap(10, 0) == 10, "cap 10: reduction 4 -> 6, reduction 0 -> 10");
  check(virtualCap(10, 8) == 5 && virtualCap(11, 100) == 6 && virtualCap(1, 5) == 1,
        "never below ceil(cap / 2): 10-8 -> 5, 11-100 -> 6, 1-5 -> 1");
  check(virtualCap(0, 4) == 0 && virtualCap(-3, 2) == -3, "zero or negative capacity unchanged (stays forbidden)");
}

// pd22route: the cost seam. With no reduction vector the cost is the
// inherited one exactly; with one, it is presentDemandCost against the
// virtual capacity, and dearer.
void testVirtualCapCostSeam() {
  Design d = parse("pd1route_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  Usage u(g);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  size_t eh = g.hIndex(1, 0, 0), ev = g.vIndex(0, 0, 0);
  u.h[eh] = 1;
  u.v[ev] = 1;
  double h0 = wireCostH(pr, eh, 1), v0 = wireCostV(pr, ev, 1);
  check(h0 == presentDemandCost(1, u.capH[eh], 1, 1, pr.pdIter, pr.pdFactor, pdWl(pr)),
        "no reduction vector: the inherited cost exactly");
  std::vector<int> redH(u.h.size(), 0), redV(u.v.size(), 0);
  redH[eh] = 1;
  redV[ev] = 1;
  pr.vredH = &redH;
  pr.vredV = &redV;
  double h1 = wireCostH(pr, eh, 1), v1 = wireCostV(pr, ev, 1);
  check(h1 == presentDemandCost(1, virtualCap(u.capH[eh], 1), 1, 1, pr.pdIter, pr.pdFactor, pdWl(pr)) && h1 > h0 &&
            v1 > v0,
        "with a reduction: priced against the virtual capacity, and dearer (h " + std::to_string(h0) + " -> " +
            std::to_string(h1) + ")");
  check(wireCostH(pr, g.hIndex(2, 0, 0), 1) == ([&] {
          Prices q(g);
          configureCostModel(q, u, cs);
          return wireCostH(q, g.hIndex(2, 0, 0), 1);
        })(),
        "an edge with reduction 0 costs exactly what it would without the mechanism");
}

// Part 179: the over-capacity cost. overClampDemand caps demand at cap + floor(s x cap) and leaves it alone when
// off or at zero capacity; through the cost seam, every full or over-full edge then costs what a just-full one
// does at s = 0, an edge below the cap is priced exactly as before, and the portfolio key and dump reach it.
void testOverCapacityCost() {
  check(overClampDemand(50, 10, -1) == 50 && overClampDemand(50, 0, 0) == 50 && overClampDemand(50, -3, 0) == 50,
        "over-capacity cost off (slack < 0) or capacity <= 0: demand unchanged");
  check(overClampDemand(50, 10, 0) == 10 && overClampDemand(7, 10, 0) == 7 && overClampDemand(10, 10, 0) == 10,
        "slack 0: demand capped at the capacity, below it unchanged");
  check(overClampDemand(50, 10, 0.25) == 12 && overClampDemand(50, 10, 1) == 20 && overClampDemand(11, 10, 1) == 11,
        "slack 0.25 / 1: capped at cap + floor(s x cap)");
  check(overClampDemand(4000000000LL, 2000000000, 1000) == 4000000000LL,
        "a huge slack on a huge capacity does not overflow the limit");
  Design d = parse("pd1route_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  Usage u(g);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  size_t eh = g.hIndex(1, 0, 0), ev = g.vIndex(0, 0, 0);
  const int capH = u.capH[eh], capV = u.capV[ev];
  check(capH > 0 && capV > 0, "the fixture's edges have capacity");
  u.h[eh] = capH;
  const double fullOff = wireCostH(pr, eh, 1);
  u.h[eh] = 5 * capH;
  const double overOff = wireCostH(pr, eh, 1);
  u.v[ev] = capV / 2;
  const double halfOff = wireCostV(pr, ev, 1);
  pr.overSlack = 0;
  const double overOn = wireCostH(pr, eh, 1);
  u.h[eh] = capH;
  check(overOff > fullOff && overOn == fullOff && wireCostH(pr, eh, 1) == fullOff,
        "slack 0: an edge 4 x capacity over costs what a just-full one does (" + std::to_string(overOff) + " -> " +
            std::to_string(overOn) + ")");
  check(wireCostV(pr, ev, 1) == halfOff, "an edge below capacity is priced exactly as without the mechanism");
  RegionSettings rs;
  std::string err;
  check(applyRegionVariant("over=0.5,lagr=0.2", rs, err) && rs.overSlack == 0.5 && rs.lagrange == 0.2,
        "portfolio key over= sets the region stage's slack");
  check(!applyRegionVariant("over=-1", rs, err), "portfolio key over= refuses a negative slack");
}

// pd22route: the zone. One overflowed horizontal edge (10,10)-(11,10) on a
// 20 x 20 grid, radius 2: hot tiles x 8..13, y 8..12. Horizontal edges with
// an end hot: rows 8..12 x left ends 7..13 = 5 x 7 = 35. Vertical edges:
// columns 8..13 x lower ends 7..12 = 6 x 6 = 36. Total 71.
void testVirtualCapZone() {
  std::string gr = "grid 20 20 2\nvertical capacity 0 10\nhorizontal capacity 10 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 0\n0\n";
  Design d = parse("pd22route_selftest_zone.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  Usage u(g);
  u.h[g.hIndex(10, 10, 0)] = u.capH[g.hIndex(10, 10, 0)] + 1;
  std::vector<int> redH, redV;
  long long n = virtualCapZone(g, u, 4, 2, redH, redV);
  check(n == 71, "71 edges in the zone by hand count (got " + std::to_string(n) + ")");
  check(redH[g.hIndex(7, 8, 0)] == 4 && redH[g.hIndex(13, 12, 0)] == 4 && redV[g.vIndex(8, 7, 0)] == 4 &&
            redV[g.vIndex(13, 12, 0)] == 4,
        "the zone's corner edges carry the reduction");
  check(redH[g.hIndex(6, 8, 0)] == 0 && redH[g.hIndex(10, 13, 0)] == 0 && redV[g.vIndex(7, 9, 0)] == 0 &&
            redV[g.vIndex(10, 13, 0)] == 0 && redH[g.hIndex(0, 0, 0)] == 0,
        "edges just outside the zone, and far away, do not");
  check(virtualCapZone(g, u, 0, 2, redH, redV) == 0 && redH[g.hIndex(10, 10, 0)] == 0, "reduction 0: no zone");
  Usage clean(g);
  check(virtualCapZone(g, clean, 4, 2, redH, redV) == 0, "nothing overflowed: no zone");
}

// pd22route: the decisive claim on the real search. An 8 x 3 grid, 2D
// capacity 10 everywhere, net amount 2, source (0,1), sink (7,1); row 1
// already carries demand 4. Straight along row 1: 7 edges at cong 6/10,
// cost 7 * (0.989 + 0.078) = 7.47. The detour through row 0: 9 edges at
// cong 0.2, ~8.9 -- so the search goes straight. With row 1 priced 4 units
// lower (capacity 6, cong 1): 7 * 1.989 = 13.9 > 8.9, so it detours.
void testVirtualCapSteersSearch() {
  std::string gr = "grid 8 3 2\nvertical capacity 0 10\nhorizontal capacity 10 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 0\n0\n";
  Design d = parse("pd22route_selftest_steer.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  Usage u(g);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  for (int x = 0; x + 1 < g.nx; ++x) {
    u.h[g.hIndex(x, 1, 0)] = 4;
  }
  LayerPlan lp(g);
  SearchRegion region;
  std::vector<PathNode> sources = {{0, 1, -1}};
  std::vector<Point> sinks = {{7, 1}};
  auto leavesRow1 = [](const MSMVResult &r) {
    for (const PathNode &p : r.path) {
      if (p.y != 1) {
        return true;
      }
    }
    return false;
  };
  MSMVResult plain = routeStepMSMV(g, pr, lp, region, sources, sinks, 1, 2);
  check(plain.found && !leavesRow1(plain), "without virtual capacity the route goes straight along row 1");
  std::vector<int> redH(u.h.size(), 0), redV(u.v.size(), 0);
  for (int x = 0; x + 1 < g.nx; ++x) {
    redH[g.hIndex(x, 1, 0)] = 4;
  }
  pr.vredH = &redH;
  pr.vredV = &redV;
  MSMVResult vc = routeStepMSMV(g, pr, lp, region, sources, sinks, 1, 2);
  check(vc.found && leavesRow1(vc), "with row 1 priced 4 units lower the route leaves it");
}

// pd22route: the region stage wires the zone in. pd21route's one-track row
// (three nets on a capacity-2 row, a residue that never clears): with 1
// track (2 units) and radius 0, the zone is the row's 7 edges; nets stay
// connected; with it off the report says 0.
void testRegionVirtualCapReported() {
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  auto run = [&](int tracks) {
    Design d = parse("pd22route_selftest_row.gr", row);
    std::vector<RoutedNet> nets(3);
    for (int i = 0; i < 3; ++i) {
      nets[i].net = &d.nets[i];
      nets[i].segs = {{0, 0, 0, 7, 0, 0}};
    }
    prepareFor2DRefine(d, nets);
    RegionSettings region;
    region.enabled = true;
    region.rounds = 5;
    region.vcapTracks = tracks;
    region.vcapRadius = 0;
    RegionReport rr = regionNegotiate(d, nets, region, false);
    bool connected = true;
    for (const RoutedNet &rn : nets) {
      connected = connected && segsConnected(rn.segs);
    }
    check(connected, "every net still connects its pins (vcap " + std::to_string(tracks) + ")");
    return rr;
  };
  RegionReport on = run(1), off = run(0);
  check(on.vcapEdges == 7 && on.vcapReduction == 2, "1 track, radius 0: the row's 7 edges, 2 units each (got " +
                                                        std::to_string(on.vcapEdges) + ")");
  check(off.vcapEdges == 0 && off.vcapReduction == 0, "off: no zone");
}

// pd22route: the parallel fallback keeps exactly what the sequential order
// keeps -- B taken on pd19route's fixture (routes compared seg by seg),
// and A kept with B cancelled on the one-track row.
void testFallbackParallelMatchesSequential() {
  const char *gr = "grid 16 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 4\n"
                   "nA 0 2 1\n5 15 1\n55 15 1\n"
                   "nD 1 2 1\n105 15 1\n155 15 1\n"
                   "nB 2 2 1\n105 35 1\n155 35 1\n"
                   "nC 3 2 1\n105 35 1\n155 35 1\n0\n";
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  RegionSettings region;
  region.enabled = true;
  region.rounds = 20;
  region.expand = 0;
  RefineSettings refine;
  refine.iters = 5;
  ReclaimSettings rs;
  rs.ratio = 1.2;
  rs.minExcess = 2;
  auto run = [&](const char *text, bool fixture, bool parallel, FallbackReport &fr) {
    Design d = parse("pd22route_selftest_parallel.gr", text);
    std::vector<RoutedNet> nets(fixture ? 4 : 3);
    for (size_t i = 0; i < nets.size(); ++i) {
      nets[i].net = &d.nets[i];
    }
    if (fixture) {
      nets[0].segs = {{0, 1, 0, 0, 0, 0}, {0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 1, 0}};
      nets[1].segs = {{10, 1, 0, 10, 0, 0}, {10, 0, 0, 15, 0, 0}, {15, 0, 0, 15, 1, 0}};
      nets[2].segs = {{10, 3, 0, 15, 3, 0}};
      nets[3].segs = {{10, 3, 0, 15, 3, 0}};
    } else {
      for (RoutedNet &rn : nets) {
        rn.segs = {{0, 0, 0, 7, 0, 0}};
      }
    }
    prepareFor2DRefine(d, nets);
    fr = reclaimWithFallback(d, nets, rs, region, refine, false, false, fixture ? 0 : 10, parallel);
    std::vector<std::vector<int>> out;
    for (const RoutedNet &rn : nets) {
      out.emplace_back();
      for (const Seg &s : rn.segs) {
        out.back().insert(out.back().end(), {s.x1, s.y1, s.l1, s.x2, s.y2, s.l2});
      }
    }
    return out;
  };
  FallbackReport seq, par, seqStuck, parStuck;
  auto a = run(gr, true, false, seq), b = run(gr, true, true, par);
  check(par.parallel && par.ranB && par.tookB == seq.tookB && seq.tookB && a == b && par.wireB == seq.wireB,
        "B reaches zero: the parallel order keeps B, routes identical to the sequential order's");
  auto c = run(row, false, false, seqStuck), e = run(row, false, true, parStuck);
  check(parStuck.parallel && !parStuck.ranB && !parStuck.tookB && c == e && parStuck.overflowA == seqStuck.overflowA &&
            parStuck.overflowA > 10,
        "A above the threshold: B cancelled and discarded, A kept as in the sequential order");
}

void testParseVirtualCap() {
  RegionSettings r;
  std::string err;
  check(parseVirtualCap(nullptr, nullptr, r, err) && r.vcapTracks == 0 && r.vcapRadius == 5, "unset: off, radius 5");
  check(parseVirtualCap("2", "8", r, err) && r.vcapTracks == 2 && r.vcapRadius == 8, "2 tracks, radius 8");
  RegionSettings s;
  check(!parseVirtualCap("-1", nullptr, s, err) && !parseVirtualCap("x", nullptr, s, err) &&
            !parseVirtualCap(nullptr, "1001", s, err) && s.vcapTracks == 0 && s.vcapRadius == 5,
        "negative, non-numeric or out-of-range values rejected, settings untouched");
}

// pd23route: with PD23ROUTE_VCAP_B=0 the reclaim path runs without virtual
// capacity -- its region report shows no zone and its result (wire) is
// exactly the no-virtual-capacity run's B -- while path A still gets the
// zone. pd19route's fixture, both paths (row 3 overflows at A's start).
void testVirtualCapPathAOnly() {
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
  auto run = [&](int tracks, bool vcapB) {
    Design d = parse("pd23route_selftest_fallback.gr", gr);
    std::vector<RoutedNet> nets(4);
    for (int i = 0; i < 4; ++i) {
      nets[i].net = &d.nets[i];
    }
    nets[0].segs = {{0, 1, 0, 0, 0, 0}, {0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 1, 0}};
    nets[1].segs = {{10, 1, 0, 10, 0, 0}, {10, 0, 0, 15, 0, 0}, {15, 0, 0, 15, 1, 0}};
    nets[2].segs = {{10, 3, 0, 15, 3, 0}};
    nets[3].segs = {{10, 3, 0, 15, 3, 0}};
    prepareFor2DRefine(d, nets);
    RegionSettings region;
    region.enabled = true;
    region.rounds = 20;
    region.expand = 0;
    region.vcapTracks = tracks;
    region.vcapRadius = 0;
    return reclaimWithFallback(d, nets, rs, region, refine, false, false, -1, false, vcapB);
  };
  FallbackReport off = run(0, true), aOnly = run(1, false), both = run(1, true);
  check(aOnly.regionA.vcapEdges > 0 && aOnly.regionB.vcapEdges == 0,
        "PD23ROUTE_VCAP_B=0: path A gets the zone (" + std::to_string(aOnly.regionA.vcapEdges) +
            " edges), path B none");
  check(aOnly.wireB == off.wireB && aOnly.overflowB == off.overflowB,
        "and path B's result is exactly the no-virtual-capacity run's (wire " + std::to_string(off.wireB) + ")");
  check(both.regionA.vcapEdges == aOnly.regionA.vcapEdges, "default (1): pd22route's behavior, path A's zone unchanged");
}

// pd33route: the native ISPD 2024 path. A 4 x 3 GCell, 3-layer fixture
// (M1 not routable, M2 horizontal, M3 vertical; M2 1.5 tracks at (1,1), M3
// 0 at (2,0)) -- the g24_bridge self test's.
void testG24DesignMatchesBridge() {
  const char *cap = "3 4 3\n0.5 2 1 1 1\n100 100 100\n100 100\n"
                    "M1 0 0\n9 9 9 9\n9 9 9 9\n9 9 9 9\n"
                    "M2 0 0\n2 2 2 2\n2 1.5 2 2\n2 2 2 2\n"
                    "M3 1 0\n3 3 0 3\n3 3 3 3\n3 3 3 3\n";
  const char *net = "netA\n(\n[(0, 0, 0), (0, 0, 1)]\n[(0, 3, 2)]\n)\nnetB\n(\n[(0, 2, 2)]\n[(1, 2, 2)]\n)\n";
  G24Input in;
  std::string err;
  std::istringstream ci(cap), ni(net);
  check(g24::readResources(ci, in.res, err) && g24::readNets(ni, in.nets, err) &&
            g24::checkAccessPoints(in.res, in.nets, err),
        "g24: fixture reads");
  // 1. The native Design equals what the Part 102 bridge's .gr reads into:
  // every edge capacity, nominal capacity, pin, name and id.
  Design nat = g24::toDesign(in.res, in.nets);
  std::string path = "pd33route_selftest.gr";
  {
    std::ofstream o(path);
    g24::writeGr(nat, o);
  }
  Design br = readGr(path);
  std::remove(path.c_str());
  bool same = nat.grid.hcap == br.grid.hcap && nat.grid.vcap == br.grid.vcap &&
              nat.grid.hCapLayer == br.grid.hCapLayer && nat.grid.vCapLayer == br.grid.vCapLayer &&
              nat.grid.tileW == br.grid.tileW && nat.nets.size() == br.nets.size();
  for (size_t i = 0; same && i < nat.nets.size(); ++i) {
    same = nat.nets[i].name == br.nets[i].name && nat.nets[i].id == br.nets[i].id &&
           nat.nets[i].pins.size() == br.nets[i].pins.size();
    for (size_t k = 0; same && k < nat.nets[i].pins.size(); ++k) {
      same = nat.nets[i].pins[k].x == br.nets[i].pins[k].x && nat.nets[i].pins[k].y == br.nets[i].pins[k].y &&
             nat.nets[i].pins[k].layer == br.nets[i].pins[k].layer;
    }
  }
  check(same, "g24: the native Design equals the bridge's .gr Design, edge for edge and pin for pin");
  check(nat.grid.hcap[nat.grid.hIndex(1, 1, 1)] == 3 && nat.grid.vcap[nat.grid.vIndex(2, 0, 2)] == 0 &&
            nat.grid.hCapLayer[1] == 4 && nat.grid.vCapLayer[2] == 6 && nat.grid.hCapLayer[0] == 0,
        "g24: capacities in half tracks (1.5 tracks -> 3, defaults 4 and 6, M1 0)");
  // 2. The solution writer: netA routed M1 -> M2 at (0,0), M2 to (3,0), up
  // to M3, M3 to (3,2) -- its second pin is on M1 at (3,2), so the writer
  // adds a via M1-M3 there; netB (one GCell) is not routed and gets a via
  // stack M1-M2.
  std::vector<RoutedNet> nets(2);
  nets[0].net = &nat.nets[0];
  nets[0].segs = {{0, 0, 0, 0, 0, 1}, {0, 0, 1, 3, 0, 1}, {3, 0, 1, 3, 0, 2}, {3, 0, 2, 3, 2, 2}};
  nets[1].net = &nat.nets[1];
  std::string sol = "pd33route_selftest.g24sol";
  g24::SolutionReport sr = writeG24Solution(sol, in, nat.grid, nets);
  std::ifstream f(sol);
  std::stringstream text;
  text << f.rdbuf();
  std::remove(sol.c_str());
  check(text.str() == "netA\n(\n0 0 0 0 0 1\n0 0 1 3 0 1\n3 0 1 3 0 2\n3 0 2 3 2 2\n3 2 0 3 2 2\n)\n"
                      "netB\n(\n2 2 0 2 2 1\n)\n" &&
            sr.pinFixes == 1 && sr.unroutedNets == 1 && sr.vias == 4 && sr.wires == 2,
        "g24: solution in GCell segments, uncovered pin given a via, single-GCell net given a stack");
}

// pd33route: via demand. A 3 x 3 grid, 5 layers: 0 none, 1 horizontal (4
// half tracks), 2 vertical, 3 horizontal, 4 vertical (40 each).
const char *kViaDemandGr = "grid 3 3 5\nvertical capacity 0 0 40 0 40\nhorizontal capacity 0 4 0 40 0\n"
                           "minimum width 1 1 1 1 1\nminimum spacing 1 1 1 1 1\nvia spacing 0 0 0 0 0\n"
                           "0 0 10 10\nnum net 1\nnD 0 2 1\n5 15 1\n25 15 1\n0\n";

// The evaluator's rule, by hand: a stack M1..M4 at interior (1,1) whose net
// has a layer-2 (vertical) wire through (1,1) charges layer 1 only (layer 0
// is never charged, layer 2 is covered, layer 3 is the stack's top): 1 on
// each of the two layer-1 edges at (1,1). A second via over the same layers
// there adds nothing (once per net). A via M2-M3 at (0,0), on the grid
// edge, charges layer 1's one edge there 2.
void testViaDemandFollowsTheEvaluatorRule() {
  Design d = parse("pd33route_selftest_vd.gr", kViaDemandGr);
  const RoutingGrid &g = d.grid;
  ViaDemandModel saved = gViaDemand;
  gViaDemand.on = true;
  gViaDemand.dir = {-1, 0, 1, 0, 1};
  RealUsage ru(g);
  NetCharge c;
  chargeViaDemand(g, ru, {{1, 1, 0, 1, 1, 3}, {1, 0, 2, 1, 2, 2}, {1, 1, 1, 1, 1, 2}, {0, 0, 1, 0, 0, 2}}, &c);
  long long hTotal = 0, vTotal = 0;
  for (long long u : ru.h) {
    hTotal += u;
  }
  for (long long u : ru.v) {
    vTotal += u;
  }
  check(ru.h[g.hIndex(0, 1, 1)] == 1 && ru.h[g.hIndex(1, 1, 1)] == 1 && ru.h[g.hIndex(0, 0, 1)] == 2 &&
            hTotal == 4 && vTotal == 0,
        "via demand: interior 1 + 1, grid edge 2, covered and repeated layers free, layer 0 free");
  RealViaUsage rvu(g);
  undoCharge(ru, rvu, c);
  bool zero = true;
  for (long long u : ru.h) {
    zero = zero && u == 0;
  }
  check(zero, "via demand: logged in the net's charge, so undo removes it exactly");
  gViaDemand.on = false;
  RealUsage ru2(g);
  chargeViaDemand(g, ru2, {{1, 1, 0, 1, 1, 3}}, nullptr);
  bool none = true;
  for (long long u : ru2.h) {
    none = none && u == 0;
  }
  check(none, "via demand off: nothing charged");
  gViaDemand = saved;
}

// Layer assignment sees the stacks' demand. A two-pin net, pins on layer 0
// at (0,1) and (2,1); layer 1 is full on both edges. Blind to via demand,
// layer 3 looks free (4 more vias, no overflow). Seeing it, layer 3's pin
// stacks pass layer 1 at both ends and overflow it exactly as much as a
// layer-1 wire would (2 + 2 half tracks), so layer 1 wins on vias -- what
// the evaluator would score.
void testLayerAssignmentPricesViaDemand() {
  Design d = parse("pd33route_selftest_vd2.gr", kViaDemandGr);
  const RoutingGrid &g = d.grid;
  RealLayerPlan lp(g);
  std::vector<int> viaCap = viaCapacityPerLayerPair(g);
  NetTree legs, t;
  buildNetTree({{0, 1, 0, 2, 1, 0}}, legs);
  splitToUnitEdges(legs, t);
  ViaDemandModel saved = gViaDemand;
  gViaDemand.dir = {-1, 0, 1, 0, 1};
  auto run = [&](bool on, std::vector<int> &edgeLayer) {
    gViaDemand.on = on;
    RealUsage ru(g);
    RealViaUsage rvu(g);
    ru.h[g.hIndex(0, 1, 1)] = 4;
    ru.h[g.hIndex(1, 1, 1)] = 4;
    std::vector<std::pair<int, int>> pr(t.nodes.size(), {-1, -1});
    for (size_t u = 0; u < t.nodes.size(); ++u) {
      if (t.nodes[u].x == 0 || t.nodes[u].x == 2) {
        pr[u] = {0, 0};
      }
    }
    int root = 0;
    std::vector<std::pair<int, int>> ranges;
    return layerAssignDP(g, ru, rvu, viaCap, lp, 1, t, edgeLayer, root, ranges, 1.0, nullptr, nullptr, nullptr,
                         true, &pr);
  };
  std::vector<int> blind, aware;
  check(run(false, blind) && run(true, aware), "via demand DP: both find assignments (sanity)");
  bool blind3 = blind.size() == 2 && blind[0] == 3 && blind[1] == 3;
  bool aware1 = aware.size() == 2 && aware[0] == 1 && aware[1] == 1;
  check(blind3, "blind to via demand: layer 3 (the stacks' layer-1 overflow unseen)");
  check(aware1, "pricing via demand: layer 1 (same overflow, 4 fewer vias)");
  gViaDemand = saved;
}

// pd33route: the 2024 score's loss, by hand: 2 tracks of capacity, demand 4
// half tracks (2 tracks) -> e^0; 6 -> e^0.5; capacity 0 with demand 2 ->
// e^1.5; capacity 0, demand 0 -> 0.
void testG24LossMatchesTheEvaluator() {
  check(std::fabs(g24Loss(4, 2.0) - 1.0) < 1e-12 && std::fabs(g24Loss(6, 2.0) - std::exp(0.5)) < 1e-12 &&
            std::fabs(g24Loss(2, 0.0) - std::exp(1.5)) < 1e-12 && g24Loss(0, 0.0) == 0.0,
        "score loss: e^0, e^0.5, e^1.5, 0 (g24_verify's rule)");
}

// The score cost trades overflow for vias. 7 x 3 grid, pins on layer 0 at
// (1,1) and (5,1); layer 1 (2 tracks) is full on edge (3,1)-(4,1) only, away
// from the pin stacks. NTHU's cost treats that overflow as forbidden and
// leaves layer 1 somewhere on the way; the score cost sees one track over
// a full GCell at 5 (e^0.5 - 1) = 3.2, cheaper than any detour up a layer
// (at least 2 more vias, 8), and stays on layer 1 end to end.
void testScoreCostAcceptsCheapOverflow() {
  const char *gr = "grid 7 3 5\nvertical capacity 0 0 40 0 40\nhorizontal capacity 0 4 0 40 0\n"
                   "minimum width 1 1 1 1 1\nminimum spacing 1 1 1 1 1\nvia spacing 0 0 0 0 0\n"
                   "0 0 10 10\nnum net 1\nnS 0 2 1\n15 15 1\n55 15 1\n0\n";
  Design d = parse("pd33route_selftest_sc.gr", gr);
  const RoutingGrid &g = d.grid;
  RealLayerPlan lp(g);
  std::vector<int> viaCap = viaCapacityPerLayerPair(g);
  NetTree legs, t;
  buildNetTree({{1, 1, 0, 5, 1, 0}}, legs);
  splitToUnitEdges(legs, t);
  ViaDemandModel savedV = gViaDemand;
  ScoreModel savedS = gScore;
  gViaDemand.on = true;
  gViaDemand.dir = {-1, 0, 1, 0, 1};
  gScore.w = {5, 5, 5, 5, 5};
  gScore.unitVia = 4;
  gScore.capH.assign(g.hCount(), 0.0);
  gScore.capV.assign(g.vCount(), 0.0);
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      gScore.capH[g.hIndex(x, y, 1)] = 2;
      gScore.capH[g.hIndex(x, y, 3)] = 20;
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      gScore.capV[g.vIndex(x, y, 2)] = 20;
      gScore.capV[g.vIndex(x, y, 4)] = 20;
    }
  }
  auto run = [&](bool score, std::vector<int> &edgeLayer) {
    gScore.on = score;
    RealUsage ru(g);
    RealViaUsage rvu(g);
    ru.h[g.hIndex(3, 1, 1)] = 4;
    std::vector<std::pair<int, int>> pr(t.nodes.size(), {-1, -1});
    for (size_t u = 0; u < t.nodes.size(); ++u) {
      if (t.nodes[u].x == 1 || t.nodes[u].x == 5) {
        pr[u] = {0, 0};
      }
    }
    int root = 0;
    std::vector<std::pair<int, int>> ranges;
    return layerAssignDP(g, ru, rvu, viaCap, lp, 1, t, edgeLayer, root, ranges, 1.0, nullptr, nullptr, nullptr,
                         true, &pr);
  };
  std::vector<int> nthu, score;
  check(run(false, nthu) && run(true, score), "score cost DP: both find assignments (sanity)");
  bool nthuLeaves = false, scoreStays = score.size() == 4;
  for (int l : nthu) {
    nthuLeaves = nthuLeaves || l != 1;
  }
  for (int l : score) {
    scoreStays = scoreStays && l == 1;
  }
  check(nthuLeaves, "NTHU cost: leaves layer 1 to avoid the one track of overflow");
  check(scoreStays, "score cost: stays on layer 1 (3.2 of overflow beats 8+ of vias)");
  gViaDemand = savedV;
  gScore = savedS;
}

// pd33route (Part 104): a layer blocked in most GCells is still a routing
// layer. M2 (horizontal) of a 4 x 3 fixture has capacity 0 in 8 of its 9
// edges' GCells and 2 tracks in one: its nominal capacity must be that open
// value (4 half tracks), not the most common 0 -- RealLayerPlan reads a
// layer's direction from it -- and the blocked edges keep 0.
void testG24MostlyBlockedLayerStaysRoutable() {
  const char *cap = "3 4 3\n0.5 2 1 1 1\n100 100 100\n100 100\n"
                    "M1 0 0\n9 9 9 9\n9 9 9 9\n9 9 9 9\n"
                    "M2 0 0\n0 0 0 0\n0 2 0 0\n0 0 0 0\n"
                    "M3 1 0\n3 3 3 3\n3 3 3 3\n3 3 3 3\n";
  const char *net = "netA\n(\n[(0, 0, 0)]\n[(0, 3, 2)]\n)\n";
  g24::Resources r;
  std::vector<g24::Net> nets;
  std::string err;
  std::istringstream ci(cap), ni(net);
  check(g24::readResources(ci, r, err) && g24::readNets(ni, nets, err), "blocked layer: fixture reads");
  Design d = g24::toDesign(r, nets);
  RealLayerPlan lp(d.grid);
  bool m2 = std::find(lp.hLayers.begin(), lp.hLayers.end(), 1) != lp.hLayers.end();
  check(d.grid.hCapLayer[1] == 4 && m2 && d.grid.hcap[d.grid.hIndex(1, 1, 1)] == 4 &&
            d.grid.hcap[d.grid.hIndex(0, 0, 1)] == 0,
        "blocked layer: nominal = the open value, M2 is a horizontal layer, blocked edges stay 0");
}

// pd33route (Part 105): InstantGR's access-point rule. netA: pin 0 has
// access points (0,0) and (2,1), pin 1 one at (2,2): (2,1) shares x with
// (2,2) -- one differing coordinate instead of two -- so it is chosen and
// moved first. netB (5 pins, > 4): each pin nearest the centre of the box
// over all access points; pin 0's (0,0) / (3,3) / (2,2) with box (0..4,
// 0..4), centre (2,2): (2,2). netC: ties keep the first combination.
void testG24AccessPointChoice() {
  std::vector<g24::Net> nets(3);
  nets[0].name = "netA";
  nets[0].pins = {{{0, 0, 0}, {2, 1, 0}}, {{2, 2, 0}}};
  nets[1].name = "netB";
  nets[1].pins = {{{0, 0, 0}, {3, 3, 0}, {2, 2, 0}}, {{0, 4, 0}}, {{4, 0, 0}}, {{4, 4, 0}}, {{0, 0, 0}}};
  nets[2].name = "netC";
  nets[2].pins = {{{1, 1, 0}, {1, 1, 1}}, {{3, 3, 0}}};
  std::vector<g24::Net> c = g24::chooseAccessPoints(nets);
  check(c[0].pins[0][0].x == 2 && c[0].pins[0][0].y == 1 && c[0].pins[0].size() == 2,
        "access points: an aligned access point is chosen and moved first");
  check(c[1].pins[0][0].x == 2 && c[1].pins[0][0].y == 2, "access points: > 4 pins, the one nearest the centre");
  check(c[2].pins[0][0].z == 0, "access points: a tie keeps the first");
}

// pd34route: the score-aware 2D cost.
// By hand: C = 10 tracks over n = 2 layers, w = 5, D = 16 half tracks (8
// tracks), one net (a = 2): M = 2 x 5 (e^(0.5 (9 - 10)/2) - e^(0.5 (8 - 10)/2))
// = 10 (e^-0.25 - e^-0.5) = 1.72270...; cost = wl 5 + hist x M. No routable
// layer: w (e^(0.75 a) - 0) at D = 0.
void testScore2DCostByHand() {
  Score2D saved = gScore2D;
  gScore2D.hist = true;
  double m = score2dMarginal(10.0, 2, 5.0, 16, 2);
  double want = 10.0 * (std::exp(-0.25) - std::exp(-0.5));
  check(std::fabs(m - want) < 1e-12, "score 2D: marginal 10 (e^-0.25 - e^-0.5)");
  check(std::fabs(score2dCost(5.0, 10.0, 2, 5.0, 16, 2, 3) - (5.0 + 3 * want)) < 1e-12,
        "score 2D: cost = wl + hist x marginal");
  gScore2D.hist = false;
  check(std::fabs(score2dCost(5.0, 10.0, 2, 5.0, 16, 2, 3) - (5.0 + want)) < 1e-12,
        "score 2D: PD34ROUTE_2D_HIST=0 ignores hist");
  check(std::fabs(score2dMarginal(0.0, 0, 5.0, 0, 2) - 5.0 * std::exp(1.5)) < 1e-9,
        "score 2D: no routable layer, the zero-capacity rule");
  gScore2D = saved;
}
