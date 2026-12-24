// pd39_selftest4.h -- part 4 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// This file's own real change over nv3route is entirely two compiled-in
// default values (VROUTE_THRESHOLD 0.2->0.05, VROUTE_POWER 2.5->1.5) --
// no new control flow. Both `power` inside priceExponentTerm and the
// `threshold` returned by defaultThreshold() are cached in a function-
// local `static const double`, latched permanently on that function's
// first call in this process (see priceExponentTerm/defaultThreshold's
// own definitions) -- so a test cannot toggle them mid-process via
// setenv/unsetenv the way testGiantNetJoinsFastTierAndEscapesA... toggles
// NV3ROUTE_GIANT_FAST_TIER (read fresh via std::getenv on every call,
// never cached). This test instead calls the real, unmodified
// priceExponentTerm/defaultThreshold functions directly and checks their
// output against an independently hand-computed reference for nv3route's
// OLD defaults at the same usage/capacity ratio -- proving both new
// defaults are wired through to the real formula and that the curve they
// produce is materially different from nv3route's own, not merely a
// cosmetic renumbering.
inline void testRetunedCoefficientsProduceAMateriallyDifferentPricingCurve() {
  const double usage = 0.6, cap = 1.0; // ratio 0.6, comfortably over both thresholds
  double threshold = defaultThreshold();
  check(threshold == 0.05, "this file's own default VROUTE_THRESHOLD is 0.05, not "
                            "nv3route's 0.2 -- defaultThreshold() returns the value "
                            "this file actually compiled in");

  double newCurve = priceExponentTerm(usage, cap, threshold);
  // Hand-computed for threshold=0.05, power=1.5 (this file's own defaults):
  //   r = (0.6 - 0.05) / (1.0 - 0.05) = 0.55 / 0.95
  //   result = r^1.5
  double expectedNew = std::pow((0.6 - 0.05) / (1.0 - 0.05), 1.5);
  check(std::abs(newCurve - expectedNew) < 1e-9,
        "priceExponentTerm(0.6, 1.0, defaultThreshold()) matches the hand-computed "
        "threshold=0.05/power=1.5 formula exactly -- the real production function, "
        "not a copy of it");

  // nv3route's own OLD defaults (threshold=0.2, power=2.5) at the identical
  // ratio, computed independently (not through priceExponentTerm, whose
  // cached `power` static is now permanently 1.5 for this process) --
  // this is the reference this file's own real behavioral change is
  // measured against.
  double oldCurve = std::pow((0.6 - 0.2) / (1.0 - 0.2), 2.5);
  check(std::abs(newCurve - oldCurve) > 0.2,
        "the retuned curve differs from nv3route's own old-default curve by a "
        "large, unmistakable margin at the same usage/capacity ratio (0.44 vs. "
        "0.18) -- a real change to how hard the fast tier prices moderate "
        "congestion, not a rounding-level tweak");
}

/// The row in which a path crosses the wall between columns 10 and 11, -1 if it does not.
inline int wallCrossingRow(const MSMVResult &r) {
  for (size_t i = 1; i < r.path.size(); ++i) {
    const PathNode &a = r.path[i - 1], &b = r.path[i];
    if (a.y == b.y && std::min(a.x, b.x) == 10 && std::max(a.x, b.x) == 11) {
      return a.y;
    }
  }
  return -1;
}

// This file's own mechanism: the decisive claim, on the real search. A
// 40x40 grid; source tile (5,20), sink tile (15,20). Every horizontal edge
// crossing from x=10 to x=11 is priced at 1e6 (a wall across the direct
// route) except the one at y=5 (price 1, a gap 15 rows off the pins'
// shared row). The pins' bounding box is rows 20..20, so margin 6 searches
// rows 14..26 -- the gap is outside, a path still exists (through the
// wall), so the no-path doubling never fires and the search crosses the
// wall. Margin 16 searches rows 4..36, which contains the gap: the detour
// (~30 extra tiles at price ~1) is far cheaper than one 1e6 edge.
inline void testWiderBoxFindsDetourFixedMarginCannot() {
  Design d = wallDesign("nv11route_selftest_wall.gr");
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  LayerPlan lp(g);
  SearchRegion region;
  raiseWall(g, pr);

  std::vector<PathNode> sources = {{5, 20, -1}};
  std::vector<Point> sinks = {{15, 20}};

  MSMVResult narrow = routeStepMSMV({g, pr, lp, region}, sources, sinks, 1, /*marginOverride=*/6);
  check(narrow.found, "margin 6 still finds a path (through the wall) -- the doubling retry never fires");
  int narrowRow = wallCrossingRow(narrow);
  check(narrowRow >= 14 && narrowRow <= 26,
        "with margin 6 the route crosses the wall inside rows 14..26 (at a 1e6 edge) -- "
        "the cheap gap at row 5 is outside the search box");

  MSMVResult wide = routeStepMSMV({g, pr, lp, region}, sources, sinks, 1, /*marginOverride=*/16);
  check(wide.found, "margin 16 finds a path");
  check(wallCrossingRow(wide) == 5,
        "with margin 16 the route detours through the cheap gap at row 5 -- the "
        "structural limit a small fixed box imposes, removed by a wider one");

  MSMVResult dflt = routeStepMSMV({g, pr, lp, region}, sources, sinks, 1);
  check(wallCrossingRow(dflt) == narrowRow,
        "no override (-1) behaves exactly like margin 6, VROUTE_MAX_MARGIN's default -- "
        "nv4route's behavior is unchanged when the mechanism is off");
}

// This file's own mechanism: the growth arithmetic, hand-verified,
// including the cap clamp and the long-long guard against int overflow on
// absurd round counts.
inline void testBoxGrowthArithmetic() {
  BoxGrowth b;
  b.mode = BoxMode::Round;
  b.init = 24;
  b.grow = 1;
  b.cap = 30;
  check(boxMarginForRound(b, 0) == 24, "round 0 -> init (24)");
  check(boxMarginForRound(b, 5) == 29, "round 5 -> 24 + 5*1 = 29");
  check(boxMarginForRound(b, 6) == 30, "round 6 -> 30, exactly the cap");
  check(boxMarginForRound(b, 100) == 30, "round 100 -> clamped at cap 30");
  b.grow = 1000000;
  check(boxMarginForRound(b, INT_MAX) == 30,
        "an absurd round*grow product that would overflow int is still clamped at cap");
  b.grow = 0;
  check(boxMarginForRound(b, 50) == 24, "grow 0 -> margin stays at init forever");

  BoxGrowth p;
  p.mode = BoxMode::PerNet;
  p.init = 6;
  p.grow = 6;
  p.cap = 20;
  check(grownBoxMargin(p, 6) == 12 && grownBoxMargin(p, 12) == 18, "6 -> 12 -> 18 by +6 steps");
  check(grownBoxMargin(p, 18) == 20 && grownBoxMargin(p, 20) == 20, "18 -> 20 (cap), then stays at 20");
}

// This file's own mechanism: Phase B's per-search margin decisions, via the
// same two helpers route()'s own loop calls.
inline void testBoxMarginModesInPhaseBHelpers() {
  BoxGrowth fixed;
  RoutedNet a;
  assignBoxMarginForSearch(fixed, 7, a);
  growBoxMarginIfStillOverflowed(fixed, true, a);
  check(a.boxMargin == -1,
        "Fixed mode never touches boxMargin (stays -1, i.e. VROUTE_MAX_MARGIN) -- nv4route parity");

  BoxGrowth round;
  round.mode = BoxMode::Round;
  round.init = 10;
  round.grow = 2;
  round.cap = 100;
  RoutedNet b;
  assignBoxMarginForSearch(round, 3, b);
  check(b.boxMargin == 16, "Round mode, round 3: 10 + 3*2 = 16");
  growBoxMarginIfStillOverflowed(round, true, b);
  check(b.boxMargin == 16, "Round mode ignores per-net overflow -- growth is by round only");

  BoxGrowth per;
  per.mode = BoxMode::PerNet;
  per.init = 6;
  per.grow = 6;
  per.cap = 96;
  RoutedNet c;
  assignBoxMarginForSearch(per, 0, c);
  check(c.boxMargin == 6, "PerNet mode: first search starts at init (6)");
  growBoxMarginIfStillOverflowed(per, true, c);
  assignBoxMarginForSearch(per, 1, c);
  check(c.boxMargin == 12, "still overflowed after round 0 -> 12 for round 1, and assign keeps it");
  growBoxMarginIfStillOverflowed(per, false, c);
  assignBoxMarginForSearch(per, 2, c);
  check(c.boxMargin == 12, "resolved after round 1 -> no growth; stays 12");
}

// This file's own mechanism: bad input is rejected, never silently
// clamped (an unintended margin quietly changes quality and runtime).
inline void testParseBoxGrowthRejectsBadInput() {
  BoxGrowth b;
  std::string err;
  check(parseBoxGrowth(nullptr, nullptr, nullptr, nullptr, b, err) && b.mode == BoxMode::Fixed,
        "no env vars -> Fixed mode (nv4route parity by default)");
  check(parseBoxGrowth("pernet", "6", "6", "96", b, err) && b.mode == BoxMode::PerNet &&
            b.init == 6 && b.grow == 6 && b.cap == 96,
        "valid pernet settings parse exactly");
  check(parseBoxGrowth("round", "24", "1", "120", b, err) && b.mode == BoxMode::Round,
        "valid round settings parse");
  check(!parseBoxGrowth("wide", nullptr, nullptr, nullptr, b, err), "unknown mode rejected");
  check(!parseBoxGrowth("pernet", "0", "6", "96", b, err), "init 0 rejected");
  check(!parseBoxGrowth("pernet", "-3", "6", "96", b, err), "negative init rejected");
  check(!parseBoxGrowth("pernet", "6", "-1", "96", b, err), "negative grow rejected");
  check(!parseBoxGrowth("pernet", "24", "6", "12", b, err), "cap below init rejected");
  check(!parseBoxGrowth("pernet", "12abc", "6", "96", b, err), "trailing garbage rejected");
  check(!parseBoxGrowth("pernet", "", "6", "96", b, err), "empty string rejected");
  check(!parseBoxGrowth("pernet", "6", "6", "99999999999", b, err), "out-of-int-range rejected");
}

// ---------------------------------------------------------------------------
// This file's own mechanism: present-demand pricing (NTHU-Route 2.0's cost).
// ---------------------------------------------------------------------------

// The factor schedule, against values computed independently (Python,
// 1 - exp(-5 exp(-0.1 i))), not through pdFactorForIter.
inline void testPdFactorScheduleMatchesNthu() {
  check(std::abs(pdFactorForIter(1) - 0.9891564743369182) < 1e-12, "factor(1) = 0.98916 (NTHU iteration 1)");
  check(std::abs(pdFactorForIter(20) - 0.49169642239602784) < 1e-12, "factor(20) = 0.49170");
  check(std::abs(pdFactorForIter(50) - 0.03312855552217531) < 1e-12, "factor(50) = 0.03313");
  check(std::abs(pdFactorForIter(80) - 0.0016759072359852079) < 1e-12, "factor(80) = 0.00168");
  bool decreasing = true;
  for (int i = 1; i < 300; ++i) {
    decreasing = decreasing && pdFactorForIter(i + 1) < pdFactorForIter(i) && pdFactorForIter(i + 1) > 0.0;
  }
  check(decreasing, "factor strictly decreases and stays > 0 over iterations 1..300");
}

// NTHU's formula, hand-computed. (a) fresh edge: demand 4 + one net of
// amount 2 over cap 10 -> cong 0.6, cost = wl + 1 * 0.6^5 = wl + 0.07776.
// (b) hist 3 at iter 4, factor 0.5: shrink = 1 - 2 / (4 * 3) = 5/6, so
// cong = 6 / (10 * 5/6) = 0.72 and cost = 0.5 + 3 * 0.72^5 = 1.0804752896.
inline void testPresentDemandCostHandComputed() {
  double f1 = pdFactorForIter(1);
  check(std::abs(presentDemandCost(4, 10, 2, 1, 1, f1, f1) - (f1 + 0.07776)) < 1e-12,
        "fresh edge: cost = WL + (demand + amount) / cap ^ 5 = factor + 0.07776");
  check(std::abs(pdShrink(3, 4, 0.5) - 5.0 / 6.0) < 1e-12, "history 3 at iteration 4 shrinks capacity to 5/6");
  check(std::abs(presentDemandCost(4, 10, 2, 3, 4, 0.5, 0.5) - 1.0804752895999998) < 1e-12,
        "history multiplies AND shrinks: 0.5 + 3 * 0.72^5 = 1.08048");
  check(presentDemandCost(20, 10, 2, 1, 1, f1, f1) - f1 > 600.0 * (presentDemandCost(4, 10, 2, 1, 1, f1, f1) - f1),
        "the congestion term at 2.2x capacity is over 600x a 60%-full edge's (2.2^5 / 0.6^5 = 663: the ^5 steepness)");
}

// CLAUDE.md's arithmetic edge cases for this formula: zero and negative
// capacity (a .gr adjustment can zero an edge) must give a finite
// deterrent, never inf/NaN from the division.
inline void testPdCostZeroCapacityIsForbiddenAndFinite() {
  double f = pdFactorForIter(1);
  check(presentDemandCost(0, 0, 2, 1, 1, f, f) == kForbiddenPrice, "capacity 0 -> kForbiddenPrice");
  check(presentDemandCost(5, -3, 2, 1, 1, f, f) == kForbiddenPrice, "negative capacity -> kForbiddenPrice");
  double huge = presentDemandCost(1000000000LL, 1, 2, 1000000, 1, f, f);
  check(std::isfinite(huge) && huge == kForbiddenPrice,
        "absurd demand and history clamp to kForbiddenPrice, still finite");
}

// The shrink invariant: an edge overflowed at every round boundary gains
// history exactly as fast as the iteration counter, never faster, so the
// shrink stays strictly above the 1/3 floor -- the floor never binds in a
// real run. And the floor itself: if the invariant were ever broken (history
// far above the iteration), the shrink clamps at 1/3 instead of reaching 0
// or going negative.
inline void testPdHistoryInvariantKeepsShrinkAboveFloor() {
  Design d = parse("pd1route_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  Usage u(g);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  size_t e = g.hIndex(1, 0, 0);
  u.h[e] = u.capH[e] + 5; // overflowed at every boundary
  bool invariant = true, aboveFloor = true;
  for (int r = 0; r < 500; ++r) {
    advancePresentDemand(pr, u);
    invariant = invariant && pr.pdHistH[e] <= pr.pdIter && pr.pdHistH[e] == pr.pdIter;
    aboveFloor = aboveFloor && pdShrink(pr.pdHistH[e], pr.pdIter, pr.pdFactor) > kPdMinShrink;
  }
  check(invariant, "a permanently overflowed edge's history tracks the iteration exactly (hist <= iter)");
  check(aboveFloor, "so its shrink stays strictly above the 1/3 floor for 500 iterations");
  size_t clean = g.hIndex(2, 0, 0);
  check(pr.pdHistH[clean] == 1, "a never-overflowed edge keeps history 1");
  check(pdShrink(1000, 1, 1.0) == kPdMinShrink, "a broken invariant clamps at 1/3, not 0 or negative");
  check(std::isfinite(presentDemandCost(10, 10, 2, 1000, 1, 1.0, 1.0)), "and the cost stays finite");
}

// The mechanism's point: under present-demand pricing, taking a net off an
// edge makes the edge exactly as cheap as it was before the net arrived.
// Under the inherited lambda model the same charge/undo leaves the edge
// permanently dearer (negotiateWire only ever raises lambda).
inline void testPdCostFallsTheMomentDemandLeaves() {
  Design d = parse("pd1route_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  std::vector<PathNode> path = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {3, 0, 0}};
  size_t e = g.hIndex(1, 0, 0);
  auto chargeTwiceThenUndo = [&](CostModel model, double &before, double &during, double &after) {
    Prices pr(g);
    Usage u(g);
    CostSettings cs;
    cs.model = model;
    configureCostModel(pr, u, cs);
    before = wireCostH(pr, e, 1);
    std::vector<Seg> segs;
    std::vector<ChargeRecord> charges;
    for (int k = 0; k < 3; ++k) { // 3 nets on a capacity-2 edge: overflowed
      commitPath({g, pr, u, 0.5}, 1, path, segs, charges);
    }
    during = wireCostH(pr, e, 1);
    for (const ChargeRecord &c : charges) {
      undoCharge(g, u, c);
    }
    after = wireCostH(pr, e, 1);
  };
  double pb, pd, pa, lb, ld, la;
  chargeTwiceThenUndo(CostModel::kPresentDemand, pb, pd, pa);
  chargeTwiceThenUndo(CostModel::kLambda, lb, ld, la);
  check(pd > 10.0 * pb, "present demand: an overflowed edge is far dearer while the nets sit on it");
  check(pa == pb, "present demand: once they leave, the cost is exactly what it was before");
  check(ld > lb, "lambda (inherited): the charge raises the price too");
  check(la > lb, "lambda (inherited): but it stays raised after the nets leave -- the difference this file tests");
}

// Under kLambda (route()'s default, PD1ROUTE_COST=lambda) the cost seam and
// heuristic scale are the inherited ones exactly -- the in-code half of the
// byte-parity check against nv11route.
inline void testLambdaModeIsTheInheritedCostExactly() {
  Design d = parse("pd1route_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  pr.h[g.hIndex(1, 0, 0)] = 3.7;
  pr.histH[g.hIndex(1, 0, 0)] = 1.9;
  pr.v[g.vIndex(0, 1, 0)] = 2.2;
  bool same = true;
  for (size_t e = 0; e < pr.h.size(); ++e) {
    same = same && wireCostH(pr, e, 2) == edgeCost(pr.h[e], pr.histH[e], 2);
  }
  for (size_t e = 0; e < pr.v.size(); ++e) {
    same = same && wireCostV(pr, e, 2) == edgeCost(pr.v[e], pr.histV[e], 2);
  }
  check(same, "kLambda: every edge's cost is edgeCost(lambda, hist, amount), bit for bit");
  check(heuristicScale(pr) == 1.0, "kLambda: A* heuristic scale is exactly 1 (the inherited heuristic)");
}

/// The neighbours of tile (x, y), priced: each one's index with the wire cost of the edge to it.
inline std::vector<std::pair<int, double>> pricedNeighbours(const RoutingGrid &g, const Prices &pr, int x, int y) {
  std::vector<std::pair<int, double>> out;
  const int i = y * g.nx + x;
  if (x > 0) {
    out.push_back({i - 1, wireCostH(pr, g.hIndex(x - 1, y, 0), 2)});
  }
  if (x + 1 < g.nx) {
    out.push_back({i + 1, wireCostH(pr, g.hIndex(x, y, 0), 2)});
  }
  if (y > 0) {
    out.push_back({i - g.nx, wireCostV(pr, g.vIndex(x, y - 1, 0), 2)});
  }
  if (y + 1 < g.ny) {
    out.push_back({i + g.nx, wireCostV(pr, g.vIndex(x, y, 0), 2)});
  }
  return out;
}

// A* stays exact under present-demand pricing. Late in NTHU's schedule the
// WL term is ~0.0017, so an edge can cost far below 1 and the inherited
// Manhattan heuristic (scale 1) overestimates. heuristicScale() multiplies
// it by the WL term, a true lower bound. On 30 hash-priced fixtures (random
// demand, many edges overflowed, random history <= iteration), the path
// multiSourceDijkstra returns must cost exactly what an in-test reference
// Dijkstra (no heuristic) finds. The fixtures mimic that late state: ~90%
// of edges well under capacity (cost well below 1), ~10% hot spots over
// it with history. Then the teeth: with the scale forced back
// to 1, at least one fixture must come back strictly costlier -- proving
// the scaling is needed, not decorative.
// testAStarStaysExactUnderPdPricingLambdaReference: the body of the helper reference of testAStarStaysExactUnderPdPricing.
template <class T0> auto testAStarStaysExactUnderPdPricingLambdaReference(T0 &g, const Prices &pr, const std::vector<PathNode> &src, const std::vector<Point> &snk) {
  int n = g.nx * g.ny;
  std::vector<double> dist(n, std::numeric_limits<double>::infinity());
  using QE = std::pair<double, int>;
  std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
  for (const PathNode &s : src) {
    dist[s.y * g.nx + s.x] = 0;
    q.push({0.0, s.y * g.nx + s.x});
  }
  while (!q.empty()) {
    double dd = q.top().first;
    int i = q.top().second;
    q.pop();
    if (dd > dist[i]) {
      continue;
    }
    int x = i % g.nx, y = i / g.nx;
    for (const auto &[j, w] : pricedNeighbours(g, pr, x, y)) {
      if (dd + w < dist[j]) {
        dist[j] = dd + w;
        q.push({dist[j], j});
      }
    }
  }
  double best = std::numeric_limits<double>::infinity();
  for (const Point &s : snk) {
    best = std::min(best, dist[s.y * g.nx + s.x]);
  }
  return best;
}

/// Fills usage and history like a late round's: about a tenth of the edges hot; the number of horizontal edges over capacity.
template <class Hash> int fillLateDemand(int f, const Hash &hsh, Usage &u, Prices &pr) {
  int overflowedEdges = 0;
  auto fill = [&](unsigned salt, int &demand, int &hist) {
    unsigned a = hsh(f * 7919 + salt), b = hsh(f * 104729 + salt);
    bool hot = a % 10 == 0;
    demand = hot ? 25 + static_cast<int>((a >> 8) % 16) : static_cast<int>((a >> 8) % 15);
    hist = hot ? 1 + static_cast<int>(b % 80) : 1;
  };
  for (size_t e = 0; e < u.h.size(); ++e) {
    fill(static_cast<unsigned>(e * 2 + 1), u.h[e], pr.pdHistH[e]);
    overflowedEdges += u.h[e] > u.capH[e];
  }
  for (size_t e = 0; e < u.v.size(); ++e) {
    fill(static_cast<unsigned>(e * 2), u.v[e], pr.pdHistV[e]);
  }
  return overflowedEdges;
}

/// Fixture f's random source and two sinks, no sink on the source.
template <class Hash> std::pair<std::vector<PathNode>, std::vector<Point>> randomTerminals(const Hash &hsh, int f) {
  unsigned r = hsh(f + 12345);
  std::vector<PathNode> src = {{static_cast<int>(r % 30), static_cast<int>((r >> 8) % 30), -1}};
  std::vector<Point> snk = {{static_cast<int>((r >> 16) % 30), static_cast<int>((r >> 24) % 30)},
                            {static_cast<int>(hsh(r) % 30), static_cast<int>((hsh(r) >> 8) % 30)}};
  if (snk[0].x == src[0].x && snk[0].y == src[0].y) {
    snk[0].x = (snk[0].x + 7) % 30;
  }
  if (snk[1].x == src[0].x && snk[1].y == src[0].y) {
    snk[1].y = (snk[1].y + 11) % 30;
  }
  return {src, snk};
}

// testAStarStaysExactUnderPdPricing, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void testAStarStaysExactUnderPdPricingPart1(T0 &g, T1 &lp, T2 &region, T3 &hsh, T4 &pathCost, T5 &reference) {
  int exact = 0, unscaledWorse = 0, overflowedEdges = 0;
  const int kFixtures = 30;
  for (int f = 0; f < kFixtures; ++f) {
    Prices pr(g);
    Usage u(g);
    CostSettings cs;
    cs.model = CostModel::kPresentDemand;
    configureCostModel(pr, u, cs);
    pr.pdIter = 80;
    pr.pdFactor = pdFactorForIter(80);
    overflowedEdges += fillLateDemand(f, hsh, u, pr);
    const auto [src, snk] = randomTerminals(hsh, f);
    double ref = reference(pr, src, snk);
    MSMVResult a = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, /*margin=*/60);
    if (a.found && std::abs(pathCost(pr, a.path) - ref) <= 1e-9 * std::max(1.0, ref)) {
      ++exact;
    }
    pr.heuristicScaleOverride = 1.0;
    MSMVResult b = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, /*margin=*/60);
    if (b.found && pathCost(pr, b.path) > ref * (1.0 + 1e-9) + 1e-12) {
      ++unscaledWorse;
    }
  }
  check(overflowedEdges > 1000, "fixtures are genuinely congested (over 1000 overflowed edges across them)");
  check(exact == kFixtures, "scaled heuristic: A* finds the true minimum cost on all 30 fixtures (" +
                                std::to_string(exact) + "/30)");
  check(unscaledWorse >= 1, "unscaled heuristic returns a strictly costlier path on " +
                                std::to_string(unscaledWorse) + " fixture(s) -- the scaling is load-bearing");
}

inline void testAStarStaysExactUnderPdPricing() {
  std::string gr = "grid 30 30 2\nvertical capacity 0 20\nhorizontal capacity 20 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nn0 0 2 1\n5 5 1\n15 5 1\n0\n";
  Design d = parse("pd1route_selftest_astar.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  LayerPlan lp(g);
  SearchRegion region;
  auto hsh = [](unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
  };
  auto pathCost = [&](const Prices &pr, const std::vector<PathNode> &p) {
    double c = 0;
    for (size_t i = 1; i < p.size(); ++i) {
      if (p[i].y == p[i - 1].y) {
        c += wireCostH(pr, g.hIndex(std::min(p[i].x, p[i - 1].x), p[i].y, 0), 2);
      } else {
        c += wireCostV(pr, g.vIndex(p[i].x, std::min(p[i].y, p[i - 1].y), 0), 2);
      }
    }
    return c;
  };
  auto reference = [&](const Prices &pr, const std::vector<PathNode> &src, const std::vector<Point> &snk) { return testAStarStaysExactUnderPdPricingLambdaReference(g, pr, src, snk); };
  testAStarStaysExactUnderPdPricingPart1(g, lp, region, hsh, pathCost, reference);
}

// End to end: three nets between the same two tiles of one row, which
// holds one net per edge. Only detours through the rows above and below
// fit all three; the fast tier's patterns for a same-row pair can't make
// them. route() under present-demand pricing must reach zero 2D overflow.
inline void testPdRouteReachesZeroOnADetourOnlyFixture() {
  const char *gr = "grid 8 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 3\nnA 0 2 1\n5 15 1\n75 15 1\nnB 1 2 1\n5 15 1\n75 15 1\n"
                   "nC 2 2 1\n5 15 1\n75 15 1\n0\n";
  Design d = parse("pd1route_selftest_detour.gr", gr);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  RunReport rep = route(d, {10, 20, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0},
                        true, true, true, 8, BoxGrowth{}, cs});
  check(rep.bestOverflow == 0, "present-demand pricing reaches zero 2D overflow (got " +
                                   std::to_string(rep.bestOverflow) + ")");
  bool connected = rep.nets.size() == 3;
  for (const RoutedNet &rn : rep.nets) {
    connected = connected && segsConnected(rn.segs);
  }
  check(connected, "and every net's route is connected");
}

inline void testParseCostSettings() {
  CostSettings c;
  std::string err;
  check(parseCostSettings(nullptr, nullptr, c, err) && c.model == CostModel::kPresentDemand && c.wlFloor == 0.0,
        "no env vars -> present-demand pricing, NTHU's WL term (floor 0)");
  check(parseCostSettings("lambda", nullptr, c, err) && c.model == CostModel::kLambda, "lambda parses");
  check(parseCostSettings("pd", "1", c, err) && c.model == CostModel::kPresentDemand && c.wlFloor == 1.0,
        "pd with floor 1 parses exactly");
  check(parseCostSettings("pd", "0.25", c, err) && c.wlFloor == 0.25, "fractional floor parses");
  check(!parseCostSettings("nthu", nullptr, c, err), "unknown model rejected");
  check(!parseCostSettings("pd", "-1", c, err), "negative floor rejected");
  check(!parseCostSettings("pd", "abc", c, err), "non-numeric floor rejected");
  check(!parseCostSettings("pd", "1x", c, err), "trailing garbage rejected");
  check(!parseCostSettings("pd", "", c, err), "empty floor rejected");
  check(!parseCostSettings("pd", "nan", c, err), "NaN floor rejected");
  check(!parseCostSettings("pd", "inf", c, err), "infinite floor rejected");
}

// ---------------------------------------------------------------------------
// pd2route's own mechanisms: cong^5 by multiplication, and the acceptance rule.
// ---------------------------------------------------------------------------

// The multiplication must agree with the std::pow formula pd1route used,
// across the whole range a run sees: empty to 3x-overflowed edges, history
// 1..iter, early and late iterations, with and without the capacity shrink.
// pd39route: detmath within a few units in the last place of the platform's
// libm, and exact on exact cases. (The label carries no measured numbers, so
// the self-test's output is the same text on every platform.)
inline void testDetMathAccuracy() {
  double worstE = 0, worstL = 0, worstP = 0;
  for (int i = -7000; i <= 7000; ++i) {
    double x = i * 0.1013;
    double a = detmath::exp(x), b = std::exp(x);
    if (b > 0 && std::isfinite(b)) {
      worstE = std::max(worstE, std::fabs(a - b) / b);
    }
    double y = std::exp(i * 0.0101);
    double l = detmath::log(y), lr = std::log(y);
    if (lr != 0) {
      worstL = std::max(worstL, std::fabs(l - lr) / std::fabs(lr));
    }
    double q = detmath::pow(1.0 + (i + 7000) * 1e-4, 2.5), qr = std::pow(1.0 + (i + 7000) * 1e-4, 2.5);
    worstP = std::max(worstP, std::fabs(q - qr) / qr);
  }
  bool ok = worstE < 5e-16 && worstL < 5e-16 && worstP < 1e-14;
  if (!ok) {
    std::cout << "  detmath worst relative error: exp " << worstE << ", log " << worstL << ", pow " << worstP << "\n";
  }
  check(ok, "detmath: exp and log within 5e-16, pow within 1e-14, of the platform libm (relative)");
  check(detmath::exp(0.0) == 1.0 && detmath::pow(3.0, 5.0) == 243.0 && detmath::pow(2.0, -2.0) == 0.25 &&
            detmath::exp(-800.0) == 0.0 && std::isinf(detmath::exp(800.0)) && detmath::log(1.0) == 0.0 &&
            std::isinf(detmath::log(0.0)) && std::isnan(detmath::log(-1.0)) && std::isnan(detmath::exp(std::nan(""))),
        "detmath: exact values, overflow, underflow, log of 0 and of a negative, NaN");
}

// pd39route: a*b + c with a = 1 + 2^-30, b = 1 - 2^-30, c = -1. Rounded
// twice (no contraction), a*b = 1 - 2^-60 rounds to 1 and the sum is 0;
// fused into one instruction it is -2^-60. Read through volatiles so the
// compiler cannot fold it at build time.
inline double contractionProbe(double a, double b, double c) { return a * b + c; }
inline void testBuiltWithoutContraction() {
  volatile double va = 1.0 + std::ldexp(1.0, -30), vb = 1.0 - std::ldexp(1.0, -30), vc = -1.0;
  check(contractionProbe(va, vb, vc) == 0.0,
        "built without floating-point contraction (a*b + c rounds twice, as on every platform)");
}

/// Routes the kept-state fixture with so many pattern and slow rounds, the slow rounds recorded in h.
inline RunReport routeKeptFixture(const std::string &gr, int patternRounds, int slowRounds, std::vector<SlowRoundRecord> &h) {
  Design d = parse("pd39route_selftest_kept.gr", gr.c_str());
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  PatternStageSettings ps;
  ps.rounds = patternRounds;
  BoxGrowth bx;
  bx.mode = BoxMode::Round;
  bx.init = 4;
  bx.grow = 2;
  bx.cap = 20;
  gSlowHistory = &h;
  RunReport rep = route(d, {60, slowRounds, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0}, true,
                        true, true, 8, bx, cs, AcceptMode::kKeep, true, -1, &ps});
  gSlowHistory = nullptr;
  return rep;
}

// pd39route (Part 123; option A's margin check): the path where the slow
// tier's best state is the one kept -- its round restored from the saved
// changes, its nets escalated -- on a fixture where the slow tier beats the
// pattern stage by a clear margin. With pd39route's arithmetic the numbers
// are the same on every platform.
inline void testSlowTierBestStateIsKept() {
  const std::string gr = congestedSmallNetsGr();
  std::vector<SlowRoundRecord> none, h;
  RunReport pat = routeKeptFixture(gr, 1, 0, none); // one pattern round: a clearly beatable start
  RunReport rep = routeKeptFixture(gr, 1, 40, h);
  size_t bestRound = 0;
  for (size_t r = 0; r < h.size(); ++r) {
    if (h[r].overflow < h[bestRound].overflow) {
      bestRound = r; // the first round reaching the minimum is the one kept
    }
  }
  bool ranAll = h.size() == 40 && none.empty();
  check(ranAll && rep.bestOverflow == h[bestRound].overflow &&
            rep.bestOverflow * 100 <= pat.bestOverflow * 95,
        "slow tier kept: its best round (" + std::to_string(rep.bestOverflow) + ") is the state returned, >= 5% below "
        "the pattern stage's best (" + std::to_string(pat.bestOverflow) + ")");
  check(ranAll && routeHashOf(rep.nets) == h[bestRound].routeHash,
        "slow tier kept: the returned routes are exactly that round's (restored from the saved changes)");
  check(rep.escalatedCount > 0 && pat.escalatedCount == 0,
        "slow tier kept: its escalated nets carry the flag (" + std::to_string(rep.escalatedCount) +
            "), the pattern stage's alone carry none");
}

/// The relative error of the present-demand (pd) power against std::pow, its reference.
inline double pdPowerError(int demand, int cap, int iter, int hist) {
  const double f = pdFactorForIter(iter);
  const double cong = static_cast<double>(demand + 2) / (static_cast<double>(cap) * pdShrink(hist, iter, f));
  const double ref = std::min(kForbiddenPrice, f + hist * std::pow(cong, 5.0));
  const double got = presentDemandCost(demand, cap, 2, hist, iter, f, f);
  return std::abs(got - ref) / std::max(1.0, std::abs(ref));
}

/// The worst error of the power check over every round and history at one demand and capacity; counts the cases.
inline double worstPdPowerError(int demand, int cap, int &cases) {
  double worst = 0.0;
  for (int iter : {1, 5, 31, 80, 150}) {
    for (int hist : {1, 2, iter / 2 + 1, iter}) {
      worst = std::max(worst, pdPowerError(demand, cap, iter, hist));
      ++cases;
    }
  }
  return worst;
}

inline void testPdCongPowerByMultiplicationMatchesPow() {
  double worst = 0.0;
  int cases = 0;
  for (int cap : {2, 7, 20, 90, 450}) {
    for (int demand = 0; demand <= 3 * cap; demand += std::max(1, cap / 7)) {
      worst = std::max(worst, worstPdPowerError(demand, cap, cases));
    }
  }
  check(cases > 1000, "power check covers " + std::to_string(cases) + " cost evaluations");
  check(worst <= 1e-13, "cong^5 by multiplication matches std::pow(cong, 5) to 1e-13 relative everywhere");
}

// The reroute's revert decision: the whole acceptance rule, both modes, every ordering of before/after.
inline void testRevertRerouteDecision() {
  check(revertReroute(AcceptMode::kRevert, 5, 6), "revert: a locally worse reroute is undone");
  check(!revertReroute(AcceptMode::kRevert, 5, 5), "revert: an equal one is kept (inherited rule: undo only if worse)");
  check(!revertReroute(AcceptMode::kRevert, 5, 4), "revert: a better one is kept");
  check(!revertReroute(AcceptMode::kKeep, 5, 6), "keep: a locally worse reroute is kept (NTHU's rule)");
  check(!revertReroute(AcceptMode::kKeep, 5, 5) && !revertReroute(AcceptMode::kKeep, 5, 4),
        "keep: equal and better reroutes are kept too");
}

// End to end under keep: the detour-only fixture (three nets, one row that
// holds one) must still reach zero with no reroute ever undone.
inline void testKeepModeReachesZeroOnTheDetourOnlyFixture() {
  const char *gr = "grid 8 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 3\nnA 0 2 1\n5 15 1\n75 15 1\nnB 1 2 1\n5 15 1\n75 15 1\n"
                   "nC 2 2 1\n5 15 1\n75 15 1\n0\n";
  Design d = parse("pd2route_selftest_detour.gr", gr);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  RunReport rep = route(d, {10, 20, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0},
                        true, true, true, 8, BoxGrowth{}, cs, AcceptMode::kKeep});
  check(rep.bestOverflow == 0, "keep + present demand reaches zero 2D overflow (got " +
                                   std::to_string(rep.bestOverflow) + ")");
  bool connected = rep.nets.size() == 3;
  for (const RoutedNet &rn : rep.nets) {
    connected = connected && segsConnected(rn.segs);
  }
  check(connected, "and every net's route is connected");
}

inline void testParseAcceptMode() {
  AcceptMode m = AcceptMode::kKeep;
  std::string err;
  check(parseAcceptMode(nullptr, m, err) && m == AcceptMode::kRevert, "unset -> revert (inherited rule)");
  check(parseAcceptMode("keep", m, err) && m == AcceptMode::kKeep, "keep parses");
  check(parseAcceptMode("revert", m, err) && m == AcceptMode::kRevert, "revert parses");
  check(!parseAcceptMode("always", m, err), "unknown value rejected");
  check(!parseAcceptMode("", m, err), "empty value rejected");
}

// ---------------------------------------------------------------------------
// pd3route's own mechanism: NTHU-style layer assignment.
// ---------------------------------------------------------------------------

// An L-shaped two-leg tree (3 tiles east, then 2 tiles north) splits into 5
// unit edges over 6 nodes, still a tree, covering exactly the same tiles.
inline void testSplitToUnitEdgesKeepsTheTreeAndItsTiles() {
  std::vector<Seg> segs = {{0, 0, 0, 3, 0, 0}, {3, 0, 0, 3, 2, 0}};
  NetTree legs, unit;
  check(buildNetTree(segs, legs) && legs.edges.size() == 2, "two-leg tree builds (sanity)");
  splitToUnitEdges(legs, unit);
  bool allUnit = true;
  for (const NetTree::Edge &e : unit.edges) {
    allUnit = allUnit && e.hi - e.lo == 1 &&
              std::abs(unit.nodes[e.a].x - unit.nodes[e.b].x) + std::abs(unit.nodes[e.a].y - unit.nodes[e.b].y) == 1;
  }
  check(unit.edges.size() == 5 && unit.nodes.size() == 6, "5 unit edges over 6 nodes");
  check(allUnit, "every edge is one tile long and its lo/hi match its endpoints");
  std::set<std::tuple<bool, int, int>> before, after;
  for (const NetTree::Edge &e : legs.edges) {
    for (int c = e.lo; c < e.hi; ++c) {
      before.insert({e.horizontal, e.cross, c});
    }
  }
  for (const NetTree::Edge &e : unit.edges) {
    after.insert({e.horizontal, e.cross, e.lo});
  }
  check(before == after, "the unit edges cover exactly the legs' tiles");
  bool degreesOk = unit.adj.size() == 6;
  int leaves = 0;
  for (const auto &a : unit.adj) {
    leaves += a.size() == 1;
  }
  check(degreesOk && leaves == 2, "a path: exactly two leaves");
}

/// Fills layer 0 on tile edges 0-1 and layer 1 on 2-3, and every via site at the switch point far over its capacity.
inline void loadSwitchFixture(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu) {
  ru.h[g.hIndex(0, 0, 0)] = ru.h[g.hIndex(1, 0, 0)] = 2;
  ru.h[g.hIndex(2, 0, 1)] = ru.h[g.hIndex(3, 0, 1)] = 2;
  for (int l = 0; l + 1 < g.nLayers; ++l) {
    rvu.usage[viaIndex(g, 2, 0, l)] = 1000;
  }
}

/// The overflow on the switch fixture's four tile edges, both horizontal layers.
inline long long switchFixtureOverflow(const RoutingGrid &g, const RealUsage &ru) {
  long long overflow = 0;
  for (int c = 0; c < 4; ++c) {
    for (int l = 0; l < 2; ++l) {
      overflow += std::max<long long>(0, ru.h[g.hIndex(c, 0, l)] - g.hcap[g.hIndex(c, 0, l)]);
    }
  }
  return overflow;
}

/// Assigns and commits the 4-tile net with the NTHU DP on unit edges, or the inherited one on the whole leg.
inline bool assignSwitchFixture(const Design &d, bool nthu, long long &overflow, std::vector<int> &edgeLayer, NetTree &t) {
  const RoutingGrid &g = d.grid;
  RealLayerPlan lp(g);
  const std::vector<int> viaCap = viaCapacityPerLayerPair(g);
  RealUsage ru(g);
  RealViaUsage rvu(g);
  loadSwitchFixture(g, ru, rvu);
  NetTree legs;
  buildNetTree({{0, 0, 0, 4, 0, 0}}, legs);
  if (nthu) {
    splitToUnitEdges(legs, t);
  } else {
    t = legs;
  }
  int rootLayer = 0;
  std::vector<std::pair<int, int>> ranges;
  bool ok = layerAssignDP({g, ru, rvu, viaCap, lp, 1, t, 1.0, nullptr,
                          nullptr, nullptr, nthu}, {edgeLayer, rootLayer, ranges});
  RoutedNet rn;
  rn.net = &d.nets[0];
  commitNetTree({g, ru, rvu}, 1, t, {edgeLayer, ranges}, rn);
  overflow = switchFixtureOverflow(g, ru);
  return ok;
}

// The decisive layer-assignment fixture. Two horizontal layers, one net per
// layer per tile edge. Other nets already fill layer 0 on tile edges 0-1 and
// layer 1 on tile edges 2-3, and every via site at the switch point is far
// over this project's via-site capacity. A net running tile 0 -> 4:
//  - inherited DP (whole leg on one layer, soft averaged cost) must overflow;
//  - nthu DP on unit edges puts edges 0-1 on layer 1 and 2-3 on layer 0
//    with one via stack -- zero overflow, the via-site "capacity" ignored
//    because ISPD scoring gives vias none.
inline void testNthuLayerAssignmentSwitchesMidLegToAvoidOverflow() {
  const char *gr = "grid 6 2 3\nvertical capacity 0 0 2\nhorizontal capacity 2 2 0\n"
                   "minimum width 1 1 1\nminimum spacing 1 1 1\nvia spacing 1 1 1\n0 0 10 10\n"
                   "num net 1\nnX 0 2 1\n5 5 1\n45 5 1\n0\n";
  Design d = parse("pd3route_selftest_switch.gr", gr);
  long long ovInh, ovNthu;
  std::vector<int> layInh, layNthu;
  NetTree tInh, tNthu;
  check(assignSwitchFixture(d, false, ovInh, layInh, tInh), "inherited DP finds an assignment (sanity)");
  check(assignSwitchFixture(d, true, ovNthu, layNthu, tNthu), "nthu DP finds an assignment");
  check(ovInh > 0, "inherited: one layer for the whole leg must overflow (" + std::to_string(ovInh) + ")");
  check(ovNthu == 0, "nthu: switching layers mid-leg reaches zero overflow");
  bool layersRight = tNthu.edges.size() == 4;
  for (size_t i = 0; i < tNthu.edges.size() && layersRight; ++i) {
    layersRight = layNthu[i] == (tNthu.edges[i].lo < 2 ? 1 : 0);
  }
  check(layersRight, "nthu: tile edges 0-1 on layer 1, 2-3 on layer 0 -- despite the saturated via sites");
}

// NTHU's order, hand-checked: C (2 pins / 2 edges = 1.0) and B (3 / 3 =
// 1.0) tie, fewer pins first -> C before B; then A (2 / 10 = 0.2); a net
// with no edges (D) goes first.
inline void testLaNetOrderMatchesNthu() {
  std::vector<size_t> pins = {2, 3, 2, 2};
  std::vector<long long> edges = {10, 3, 2, 0};
  std::vector<size_t> order = laNetOrder(pins, edges);
  check(order == std::vector<size_t>({3, 2, 1, 0}),
        "order is D (no edges), C (1.0, 2 pins), B (1.0, 3 pins), A (0.2)");
}

// The route-file projection: real coordinates -> tiles, vias dropped, a
// stretch present on two layers kept once, everything on layer 0.
inline void testReadRouteAs2DProjectsWiresAndDropsVias() {
  Design d = parse("pd3route_selftest_basic.gr", kBasicGr);
  std::string path = "pd3route_selftest_proj.route";
  {
    std::ofstream out(path);
    out << "netA 0\n(5,5,1)-(35,5,1)\n(35,5,1)-(35,5,2)\n(35,5,2)-(35,35,2)\n"
           "(35,35,2)-(35,35,1)\n(35,5,1)-(35,35,1)\n!\n";
  }
  std::vector<RoutedNet> nets = readRouteAs2D(d, path);
  check(nets.size() == 1 && nets[0].net == &d.nets[0], "one net, matched to netA by id");
  bool expected = nets.size() == 1 && nets[0].segs.size() == 2 &&
                  nets[0].segs[0].x1 == 0 && nets[0].segs[0].y1 == 0 && nets[0].segs[0].x2 == 3 &&
                  nets[0].segs[0].y2 == 0 && nets[0].segs[1].x1 == 3 && nets[0].segs[1].y1 == 0 &&
                  nets[0].segs[1].x2 == 3 && nets[0].segs[1].y2 == 3;
  check(expected, "wires (0,0)-(3,0) and (3,0)-(3,3) in tiles; both vias dropped; the stretch on two layers kept once");
  bool layer0 = true;
  for (const Seg &sg : nets[0].segs) {
    layer0 = layer0 && sg.l1 == 0 && sg.l2 == 0;
  }
  check(layer0, "every projected wire is on the 2D stage's synthetic layer 0");
}

// Part 213: an X crossing (the vertical segment crosses the horizontal one inside both) is split into four legs and
// the net then builds as a tree; a T junction and a net with no crossing are left exactly as they were.
inline void testSplitInteriorCrossings() {
  std::vector<Seg> x = {{0, 2, 0, 4, 2, 0}, {2, 0, 0, 2, 4, 0}};
  std::vector<Point> pins = {{0, 2}, {4, 2}, {2, 0}, {2, 4}};
  NetTree t0;
  const bool before = buildNetTree(x, t0, true, &pins);
  const size_t c = splitInteriorCrossings(x);
  NetTree t1;
  const bool after = buildNetTree(x, t1, true, &pins);
  check(!before && c == 1 && x.size() == 4 && after && t1.edges.size() == 4,
        "X crossing: the tree build fails before, the split gives 4 legs and a tree after");
  std::vector<Seg> tj = {{0, 2, 0, 4, 2, 0}, {2, 2, 0, 2, 4, 0}};
  std::vector<Seg> tj0 = tj;
  const size_t ct = splitInteriorCrossings(tj);
  bool same = ct == 0 && tj.size() == tj0.size();
  for (size_t i = 0; same && i < tj.size(); ++i) {
    same = tj[i].x1 == tj0[i].x1 && tj[i].y1 == tj0[i].y1 && tj[i].x2 == tj0[i].x2 && tj[i].y2 == tj0[i].y2;
  }
  check(same, "T junction (an endpoint on the other segment): unchanged");
  // NTHU-Route's newblue3 net n502836 (tiles): the vertical at x 598 crosses the rows 670 and 671 inside both
  std::vector<Seg> n = {{596, 669, 0, 596, 671, 0}, {598, 669, 0, 598, 672, 0}, {595, 669, 0, 596, 669, 0},
                        {597, 670, 0, 599, 670, 0}, {596, 671, 0, 599, 671, 0}, {597, 672, 0, 599, 672, 0}};
  std::vector<Point> np = {{596, 669}, {597, 670}, {597, 671}, {599, 670}, {595, 669}, {596, 670}};
  NetTree tn;
  const size_t cn = splitInteriorCrossings(n);
  check(cn == 2 && buildNetTree(n, tn, true, &np), "newblue3's n502836 (NTHU-Route): two crossings split, a tree after");
}
