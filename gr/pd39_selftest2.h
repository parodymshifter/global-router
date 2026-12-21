// pd39_selftest2.h -- part 2 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// ---------------------------------------------------------------------------
// Exact Steiner-tree (Dreyfus-Wagner) mechanism tests: this file's own new
// addition over fr3route. The decisive fixture is a 4-point "hub" shape
// where the plain MST's own branch point has degree 3 -- fr3route's cheap
// pass (degree-2-only) is a structural no-op here, so any improvement
// measured can only have come from the real Hanan-grid DP.
// ---------------------------------------------------------------------------

void testExactSteinerBeatsBothPlainMstAndCheapPassOnADegreeThreeHub() {
  // A=(0,3), B=(4,3), C=(2,6), D=(2,0) -- shifted to non-negative
  // coordinates from the hand-derived diamond (0,0),(4,0),(2,3),(2,-3).
  std::vector<Point> pts = {{0, 3}, {4, 3}, {2, 6}, {2, 0}};

  std::vector<std::pair<int, int>> mst = mstEdges(pts);
  int plainSpan = 0;
  for (auto &e : mst) {
    plainSpan += manhattan(pts[e.first], pts[e.second]);
  }
  check(plainSpan == 14, "the plain MST's own total span is 14 (sanity)");

  // fr3's cheap pass is a structural no-op here: node 0 (A) ends up
  // degree 3 in the plain MST (Prim's from A connects A-B, A-C, A-D), so
  // no degree-2 node exists for the median trick to fire on.
  SteinerResult cheap = steinerizeTree(pts, mst);
  check(cheap.pts.size() == pts.size(),
        "fr3route's cheap degree-2-only pass appends no Steiner point on "
        "this fixture -- the branch point is degree 3, outside its scope, "
        "confirming this really does test what the exact DP alone can do");
  int cheapSpan = 0;
  for (auto &e : cheap.edges) {
    cheapSpan += manhattan(cheap.pts[e.first], cheap.pts[e.second]);
  }
  check(cheapSpan == 14, "the cheap pass's own total span is unchanged at 14");

  SteinerResult exact = exactSteinerTree(pts);
  int exactSpan = 0;
  for (auto &e : exact.edges) {
    exactSpan += manhattan(exact.pts[e.first], exact.pts[e.second]);
  }
  check(exactSpan == 10,
        "the exact Dreyfus-Wagner DP finds the true optimum, 10 -- a "
        "28.6% reduction from 14 that fr3route's cheap pass structurally "
        "cannot reach on this fixture (no degree-2 node to trigger it)");

  bool foundHub = false;
  for (const Point &p : exact.pts) {
    if (p.x == 2 && p.y == 3) {
      foundHub = true;
    }
  }
  check(foundHub,
        "the reconstructed tree passes through the exact hand-derived "
        "Steiner point (2,3) -- dist to A=2, B=2, C=3, D=3, totaling 10");

  check(exact.edges.size() == exact.pts.size() - 1,
        "the exact solve's own output is a valid tree (edges = points-1)");
}

void testExactSteinerMatchesHandVerifiedOptimaOnSmallFixtures() {
  // Case 1: three collinear points -- the plain MST is already optimal
  // (no Steiner point can beat a straight line), matching the same
  // fixture steinerizeTree's own no-op test uses.
  std::vector<Point> collinear = {{0, 0}, {10, 0}, {5, 0}};
  SteinerResult r1 = exactSteinerTree(collinear);
  int span1 = 0;
  for (auto &e : r1.edges) {
    span1 += manhattan(r1.pts[e.first], r1.pts[e.second]);
  }
  check(span1 == 10,
        "collinear points: exact DP matches the already-optimal "
        "plain-line cost of 10, no improvement possible");

  // Case 2: a hand-computed 3-point case where the Steiner point strictly
  // beats the plain MST -- P0=(0,0), P1=(2,0), P2=(1,5). Plain MST (Prim
  // from P0): P0-P1 (2) + P0-P2 (6) = 8. The coordinate-wise median
  // S=(1,0) [median(0,2,1)=1, median(0,0,5)=0] gives P0-S(1)+P1-S(1)+
  // P2-S(5) = 7 -- provably optimal for exactly 3 terminals (the same
  // classical result median3's own header cites).
  std::vector<Point> tri = {{0, 0}, {2, 0}, {1, 5}};
  std::vector<std::pair<int, int>> triMst = mstEdges(tri);
  int triMstSpan = 0;
  for (auto &e : triMst) {
    triMstSpan += manhattan(tri[e.first], tri[e.second]);
  }
  check(triMstSpan == 8, "this fixture's plain MST totals 8 (sanity)");

  SteinerResult r2 = exactSteinerTree(tri);
  int span2 = 0;
  for (auto &e : r2.edges) {
    span2 += manhattan(r2.pts[e.first], r2.pts[e.second]);
  }
  check(span2 == 7,
        "exact DP finds the true 3-terminal optimum, 7 -- strictly less "
        "than the plain MST's 8, matching the hand-derived median Steiner "
        "point exactly");
}

void testExactSteinerOutputIsAlwaysAValidTree() {
  std::vector<Point> pts = {{0, 0}, {10, 0}, {5, 10}, {5, 20}, {20, 0}, {15, 15}};
  SteinerResult sr = exactSteinerTree(pts);

  check(sr.edges.size() == sr.pts.size() - 1,
        "edge count is exactly one less than point count");

  std::vector<int> parent(sr.pts.size());
  for (size_t i = 0; i < parent.size(); ++i) {
    parent[i] = static_cast<int>(i);
  }
  std::function<int(int)> find = [&](int a) {
    while (parent[a] != a) {
      parent[a] = parent[parent[a]];
      a = parent[a];
    }
    return a;
  };
  bool anyCycle = false;
  for (auto &e : sr.edges) {
    int ra = find(e.first), rb = find(e.second);
    if (ra == rb) {
      anyCycle = true;
    } else {
      parent[ra] = rb;
    }
  }
  check(!anyCycle, "no cycle in the exact solve's own output");
  int root = find(0);
  bool allConnected = true;
  for (size_t i = 0; i < sr.pts.size(); ++i) {
    if (find(static_cast<int>(i)) != root) {
      allConnected = false;
    }
  }
  check(allConnected,
        "every point, original and Steiner both, is in one connected component");
}

const char *kNinePinGr = R"(grid 12 6 1
vertical capacity 20
horizontal capacity 20
minimum width 1
minimum spacing 0
via spacing 0
0 0 10 10
num net 1
netNine 0 9 1
5 5 1
25 5 1
45 5 1
65 5 1
85 5 1
15 35 1
35 35 1
55 35 1
75 35 1
0
)";

// The degree cap: this fixture's 9 unique pins exceed FR4ROUTE_EXACT_MAX_
// PINS's default of 8, so the exact solve must be skipped entirely for
// this net -- exercising fr3route's inherited cheap-Steinerization
// fallback, not the exact path silently running anyway (which it is
// mathematically capable of; the cap is a runtime/complexity choice, not
// a correctness limit -- see the file header).
void testDegreeCapGatingExercisesFr3sFallbackExactly() {
  Design d = parse("fr4route_selftest_ninepin.gr", kNinePinGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(rep.nets.size() == 1, "netNine produced a route");
  check(rep.bestOverflow == 0, "netNine is uncongested (sanity)");

  std::vector<Point> pts = {{0, 0}, {2, 0}, {4, 0}, {6, 0}, {8, 0},
                             {1, 3}, {3, 3}, {5, 3}, {7, 3}};
  check(pts.size() == 9,
        "this fixture's 9 unique pins exceed the default exact-solve cap "
        "of 8 (sanity)");
  std::vector<std::pair<int, int>> mst = mstEdges(pts);
  SteinerResult cheap = steinerizeTree(pts, mst);
  long long cheapSpan = 0;
  for (auto &e : cheap.edges) {
    cheapSpan += manhattan(cheap.pts[e.first], cheap.pts[e.second]);
  }

  long long routedSpan = 0;
  for (const Seg &s : rep.nets[0].segs) {
    routedSpan += std::abs(s.x2 - s.x1) + std::abs(s.y2 - s.y1);
  }
  check(routedSpan == cheapSpan,
        "the real production pipeline's total charged wirelength for this "
        "9-pin net matches fr3route's own cheap Steinerization exactly -- "
        "proving the degree cap genuinely routed it through the fallback, "
        "not the exact solver silently running anyway");
}

// FR4ROUTE_EXACT_STEINER=0 alone (fr3route's own FR3ROUTE_STEINERIZE left
// at its default of enabled) must fall back to fr3route's cheap pass, not
// all the way down to fr1route's plain MST -- a distinct check from
// testDisablingSteinerizeReproducesPlainMstTopology, which disables both.
void testDisablingExactSteinerAloneFallsBackToCheapPassNotPlainMst() {
  Design d = parse("fr4route_selftest_exactoff.gr", kHubGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0,
                         /*streakThreshold=*/1, /*scaleByOverflow=*/false,
                         /*relaxEnabled=*/true, /*ratioExponent=*/1.0,
                         /*exponentEscalation=*/0.0, /*useMSMV=*/true,
                         /*useSteinerize=*/true, /*useExactSteiner=*/false);
  check(rep.nets.size() == 1, "netHub produced a route with FR4ROUTE_EXACT_STEINER=0");
  check(rep.nets[0].pts.size() == 4,
        "with only the exact solve disabled (fr3route's own cheap pass "
        "still enabled), a 4th Steiner point is still appended -- the "
        "fallback engaged, this did not silently degrade to the plain MST");
  long long span = 0;
  for (const Seg &s : rep.nets[0].segs) {
    span += std::abs(s.x2 - s.x1) + std::abs(s.y2 - s.y1);
  }
  check(span == 20,
        "the cheap pass alone reaches the same optimal 20 on this "
        "3-terminal fixture (the coordinate-wise median is exact for 3 "
        "terminals, so cheap and exact agree here) -- FR4ROUTE_EXACT_"
        "STEINER=0 fell back to fr3route's mechanism, not to fr1route's "
        "plain MST (which would total 25)");
}

const char *kTwoHubsGr = R"(grid 18 8 1
vertical capacity 20
horizontal capacity 20
minimum width 1
minimum spacing 0
via spacing 0
0 0 10 10
num net 2
netHubA 0 4 1
5 35 1
45 35 1
25 65 1
25 5 1
netHubB 1 4 1
105 35 1
145 35 1
125 65 1
125 5 1
0
)";

// The end-to-end decisive test: two copies of the degree-three hub shape
// (each unreachable by fr3route's cheap pass, per the decisive unit test
// above) routed through the real production pipeline. Both mechanisms
// disabled reproduces the plain MST's 14 per net (28 total); the exact
// solve enabled (default) reaches 10 per net (20 total).
void testEndToEndExactSteinerizationReducesRealChargedWirelength() {
  auto totalSpan = [](const RunReport &rep) {
    long long total = 0;
    for (const RoutedNet &rn : rep.nets) {
      for (const Seg &s : rn.segs) {
        total += std::abs(s.x2 - s.x1) + std::abs(s.y2 - s.y1);
      }
    }
    return total;
  };

  Design dWith = parse("fr4route_selftest_e2e_with.gr", kTwoHubsGr);
  RunReport withExact = route(dWith, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(withExact.bestOverflow == 0, "both hub nets are uncongested (sanity)");
  check(totalSpan(withExact) == 20,
        "with the exact solve enabled (default), both 4-pin hub nets "
        "reach their true 10-tile-edge optimum each, totaling 20");

  Design dWithout = parse("fr4route_selftest_e2e_without.gr", kTwoHubsGr);
  RunReport withoutExact = route(dWithout, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0,
                                  /*streakThreshold=*/1, /*scaleByOverflow=*/false,
                                  /*relaxEnabled=*/true, /*ratioExponent=*/1.0,
                                  /*exponentEscalation=*/0.0, /*useMSMV=*/true,
                                  /*useSteinerize=*/false, /*useExactSteiner=*/false);
  check(totalSpan(withoutExact) == 28,
        "with both Steinerization mechanisms disabled, the same two nets "
        "fall back to the plain MST's own 14-tile-edge span each, "
        "totaling 28 -- confirming the exact solve's real benefit through "
        "the full production pipeline, not exactSteinerTree in isolation");
  check(totalSpan(withExact) < totalSpan(withoutExact),
        "the exact solve strictly reduces real charged wirelength on "
        "fixtures fr3route's cheap pass alone cannot touch");
}

const char *kTwoPinGr = R"(grid 6 6 1
vertical capacity 20
horizontal capacity 20
minimum width 1
minimum spacing 0
via spacing 0
0 0 10 10
num net 1
netTwo 0 2 1
5 5 1
45 45 1
0
)";

// 2-pin nets and already-optimal (collinear) small nets must come back
// untouched by the exact solve, the same "strictly better only" gate
// fr3route's own cheap pass already proves for itself.
void testTwoPinAndAlreadyOptimalNetsAreUntouchedByTheExactSolve() {
  Design d2 = parse("fr4route_selftest_twopin.gr", kTwoPinGr);
  RunReport rep2 = route(d2, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(rep2.nets.size() == 1, "netTwo produced a route");
  check(rep2.nets[0].pts.size() == 2,
        "a 2-pin net is never handed to the exact solve (k>=3 required) "
        "-- no Steiner point is ever possible for 2 terminals anyway");

  std::vector<Point> collinear = {{0, 0}, {10, 0}, {5, 0}};
  SteinerResult sr = exactSteinerTree(collinear);
  check(sr.pts.size() == collinear.size(),
        "the exact solve appends no Steiner point on an already-optimal "
        "collinear fixture");
  check(sr.edges.size() == collinear.size() - 1,
        "still a valid tree (edges = points-1)");
}

// ---------------------------------------------------------------------------
// Layer-assignment mechanism tests: this file's own new addition over
// fr4route. Two real layers, both bidirectional, horizontal capacity 1
// each -- tight enough that two nets sharing the exact same horizontal
// edge must land on different real layers to both fit.
// ---------------------------------------------------------------------------

const char *kTwoLayerBidirGr = R"(grid 6 6 2
vertical capacity 20 20
horizontal capacity 1 1
minimum width 1 1
minimum spacing 0 0
via spacing 0 0
0 0 10 10
num net 2
netA 0 2 1
5 25 1
35 25 1
netB 1 2 1
5 25 1
35 25 1
0
)";

// The decisive test: assignSegmentLayer's choice is driven by real,
// running per-layer usage, not a static "always pick the first candidate"
// rule. Both nets need the identical horizontal edge; the 2D-collapsed
// solve (capacity 1+1=2) converges both onto it with 0 overflow, but the
// real per-layer capacity (1 each) forces the second net's segment onto
// the other real layer once the first has committed.
void testCapacityAwareLayerChoiceReactsToRealUsageNotJustPreference() {
  Design d = parse("fr5route_selftest_capaware.gr", kTwoLayerBidirGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(rep.nets.size() == 2, "both nets produced a route");
  check(rep.bestOverflow == 0,
        "the 2D-collapsed solve sees combined capacity 2 for exactly 2 "
        "units of demand -- no overflow there (sanity)");
  negotiateViaAssignment(d.grid, rep.nets);

  const RoutedNet *netA = nullptr, *netB = nullptr;
  for (const RoutedNet &rn : rep.nets) {
    if (rn.net->name == "netA") {
      netA = &rn;
    }
    if (rn.net->name == "netB") {
      netB = &rn;
    }
  }
  check(netA != nullptr && netB != nullptr, "found both nets by name (sanity)");
  if (netA == nullptr || netB == nullptr) {
    return; // the checks below dereference both; a missing net is already reported above
  }

  // Find each net's own wire leg specifically (not any via segment
  // stitchPinAccessForNet may since have added -- both nets' pins are
  // declared on layer index 0 in this fixture, so whichever net's wire
  // landed on a different layer now also carries pin-access vias, which
  // is correct behavior, not this test's own concern).
  auto wireLayer = [](const RoutedNet &rn) {
    for (const Seg &s : rn.segs) {
      if (s.l1 == s.l2 && (s.x1 != s.x2 || s.y1 != s.y2)) {
        return static_cast<int>(s.l1);
      }
    }
    return -1;
  };
  check(wireLayer(*netA) == 0,
        "the first-committed net ties on empty-usage cost and lands on "
        "the lower-indexed real layer, 0");
  check(wireLayer(*netB) == 1,
        "the second net's identical-position segment sees layer 0 "
        "already at its real capacity (usage 1, cap 1) and is pushed to "
        "real layer 1 instead -- driven by RealUsage, not a static rule");
}

// Direction preference: layer 0 horizontal-only, layer 1 vertical-only.
// A net whose tree needs both a horizontal and a vertical leg must never
// place either on the wrong-direction layer.
const char *kDirectionPreferenceGr = R"(grid 6 6 2
vertical capacity 0 20
horizontal capacity 20 0
minimum width 1 1
minimum spacing 0 0
via spacing 0 0
0 0 10 10
num net 1
netL 0 2 1
5 5 1
35 35 1
0
)";

void testDirectionPreferenceIsNeverViolated() {
  Design d = parse("fr5route_selftest_direction.gr", kDirectionPreferenceGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(rep.nets.size() == 1, "netL produced a route");
  negotiateViaAssignment(d.grid, rep.nets);
  bool sawHorizontal = false, sawVertical = false;
  for (const Seg &s : rep.nets[0].segs) {
    if (s.l1 != s.l2) {
      continue; // a via, not a wire leg -- direction is meaningless here
    }
    if (s.y1 == s.y2) {
      sawHorizontal = true;
      check(s.l1 == 0, "a horizontal leg landed on layer 0 (the only "
                        "horizontal-capable real layer)");
    } else {
      sawVertical = true;
      check(s.l1 == 1, "a vertical leg landed on layer 1 (the only "
                        "vertical-capable real layer)");
    }
  }
  check(sawHorizontal && sawVertical,
        "this L-shaped net actually exercises both directions (sanity -- "
        "otherwise the two checks above would be vacuously true)");
}

// Via stitching, tested directly on stitchViasForNet with a hand-built,
// controlled RoutedNet: three legs meeting at hub point (5,5), on three
// different real layers (0, 2, 4) by construction (not derived from real
// routing -- isolating this mechanism from assignSegmentLayer's own
// choices, which the two tests above already cover).
void testViaStitchingConnectsAThreeWayLayerMismatch() {
  RoutedNet rn;
  rn.segs = {
      {0, 5, 0, 5, 5, 0},  // layer 0, from (0,5) to the hub
      {5, 5, 2, 10, 5, 2}, // layer 2, from the hub outward
      {5, 0, 4, 5, 5, 4},  // layer 4, from (5,0) to the hub
  };
  size_t before = rn.segs.size();
  stitchViasForNet(rn);
  check(rn.segs.size() > before, "via segments were actually inserted");
  check(segsConnected(rn.segs),
        "after stitching, all three legs -- on three different real "
        "layers -- are connected in full 3D, the actual point of this "
        "stage");

  int viaCount = 0;
  for (const Seg &s : rn.segs) {
    if (s.x1 != s.x2 || s.y1 != s.y2 || s.l1 == s.l2) {
      continue;
    }
    check(s.x1 == 5 && s.y1 == 5, "every via sits at the hub point (5,5)");
    check(std::abs(s.l1 - s.l2) == 1, "every via is a single real-layer "
                                       "step, matching the real 'one tile "
                                       "of wirelength per via crossing' "
                                       "scoring rule");
    ++viaCount;
  }
  check(viaCount == 2 + 4,
        "the reference layer is the minimum present (0); reaching layer "
        "2 costs 2 unit steps and reaching layer 4 costs 4 -- 6 via "
        "segments total, none wasted");
}

// The decisive regression test for the second bug found during this
// generation's own real-benchmark verification (see coverageAt's own
// comment): the first version of this stage only checked segment
// *endpoints* for layer mismatches, missing MSMV's own defining
// mechanism -- attaching new wire to any point on already-committed
// wire, mid-span, not just at another tree edge's two ends. This fixture
// reproduces exactly that shape: a long already-committed leg, and a
// second leg attaching at a point strictly inside the first leg's own
// span (not one of its two declared endpoints), on a different layer.
void testViaStitchingCatchesMidSpanMsmvAttachmentNotJustEndpoints() {
  RoutedNet rn;
  rn.segs = {
      {0, 5, 0, 10, 5, 0}, // an already-committed wire, layer 0, x=0..10
      {5, 5, 2, 5, 8, 2},  // a new leg attaching mid-span at (5,5), layer 2
  };
  size_t before = rn.segs.size();
  stitchViasForNet(rn);
  check(rn.segs.size() > before,
        "a via was inserted at the mid-span attachment point (5,5), not "
        "just at segment endpoints -- the exact gap this fix closes");
  check(segsConnected(rn.segs),
        "the two legs are connected in full 3D even though their shared "
        "point is the middle of the first leg's own span, not one of its "
        "declared endpoints -- exactly what MSMV produces at scale on "
        "real benchmarks (5974 disconnected nets on adaptec1 before this "
        "fix)");
}

const char *kLongEdgeGr = R"(grid 8 2 1
vertical capacity 20
horizontal capacity 1
minimum width 1
minimum spacing 0
via spacing 0
0 0 10 10
num net 1
netLong 0 2 1
5 5 1
75 5 1
0
)";

// A single Seg spanning several unit tile-edges must charge every one of
// them into RealUsage, not just the first -- the same class of bug
// CLAUDE.md's own "a giant net must still charge usage for whatever route
// it emits" warning describes, applied here to per-leg real-layer
// charging. Calls assignSegmentLayer directly, bypassing route()
// entirely, so the only thing under test is the charging loop itself.
void testMultiTileSegmentChargesEveryUnitEdgeNotJustOnce() {
  Design d = parse("fr5route_selftest_longedge.gr", kLongEdgeGr);
  RealLayerPlan lp(d.grid);
  RealUsage ru(d.grid);
  Seg s{0, 0, 0, 5, 0, 0}; // horizontal leg spanning tile-edges x=0..4
  assignSegmentLayer(d.grid, ru, lp, /*width=*/1, s);
  check(s.l1 == 0 && s.l2 == 0, "only one real layer exists here (sanity)");
  for (int x = 0; x < 5; ++x) {
    size_t idx = d.grid.hIndex(x, 0, 0);
    check(ru.h[idx] == 1,
          "unit tile-edge x=" + std::to_string(x) +
              " was charged exactly once by this single 5-tile-edge leg "
              "-- not skipped, not double-charged");
  }
}

// The decisive regression test for the third bug found during this
// generation's own real-benchmark verification (see dropDegenerateSegs's
// own comment): route()'s own inherited candidate-commit code has always
// emitted zero-length, same-layer segments -- (x,y,l)-(x,y,l) -- which
// eval2008.pl's real scorer rejects outright as a "null route", even
// though gr_verify never flagged them and they contribute nothing to
// real wirelength either way. A hand-built RoutedNet mixing one real
// wire leg with two degenerate ones (matching the exact shape found in
// fr4route's own real adaptec1 output, net n7807) confirms only the
// degenerate ones are removed.
void testDegenerateZeroLengthSegmentsAreDropped() {
  RoutedNet rn;
  rn.segs = {
      {0, 0, 0, 10, 0, 0},  // a real wire leg
      {5, 5, 1, 5, 5, 1},   // degenerate: same point, same layer
      {20, 20, 2, 20, 20, 2}, // another, elsewhere in the net
  };
  dropDegenerateSegs(rn);
  check(rn.segs.size() == 1, "both degenerate segments were removed, "
                              "the real leg was not");
  check(rn.segs[0].x1 == 0 && rn.segs[0].x2 == 10,
        "the surviving segment is exactly the real wire leg, untouched");
}

// FR1ROUTE_TWOD_ONLY=1's own long-documented purpose, finally made real:
// main() never calls negotiateViaAssignment() at all when it is set, reproducing
// fr4route's exact single-layer output. Self-tests call route() directly
// (not main()), so main()'s own gating is reproduced here explicitly;
// reuses kTwoLayerBidirGr so the two branches genuinely differ (a
// single-layer fixture would make both branches look identical and prove
// nothing).
void testTwodOnlyReproducesFr4routesExactSingleLayerOutput() {
  Design dWith = parse("fr5route_selftest_twod_with.gr", kTwoLayerBidirGr);
  RunReport repWith = route(dWith, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  // FR1ROUTE_TWOD_ONLY=1 means main() skips negotiateViaAssignment() entirely.
  for (const RoutedNet &rn : repWith.nets) {
    for (const Seg &s : rn.segs) {
      check(s.l1 == 0 && s.l2 == 0,
            "with negotiateViaAssignment() skipped, every segment stays on "
            "fr4route's exact placeholder layer 0 -- no vias, byte for "
            "byte what fr4route itself produces");
    }
  }

  Design dWithout = parse("fr5route_selftest_twod_without.gr", kTwoLayerBidirGr);
  RunReport repWithout = route(dWithout, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  negotiateViaAssignment(dWithout.grid, repWithout.nets);
  bool sawLayer1 = false;
  for (const RoutedNet &rn : repWithout.nets) {
    for (const Seg &s : rn.segs) {
      if (s.l1 == 1) {
        sawLayer1 = true;
      }
    }
  }
  check(sawLayer1,
        "without the flag, negotiateViaAssignment() actually ran and moved at "
        "least one net's segment to real layer 1 -- the two branches "
        "genuinely differ, not just an inert flag read");
}

const char *kPinLayerMismatchGr = R"(grid 6 2 3
vertical capacity 20 20 20
horizontal capacity 20 20 20
minimum width 1 1 1
minimum spacing 0 0 0
via spacing 0 0 0
0 0 10 10
num net 1
netPin 0 2 1
5 5 1
35 5 3
0
)";

// The decisive regression test for the bug found during this generation's
// own real-benchmark verification (see stitchPinAccessForNet's own
// comment): a 2-pin net where one pin is declared on layer 1 (file,
// 1-indexed -- index 0) and the other on layer 3 (index 2). The greedy
// wire assignment has no congestion-driven reason to ever choose layer 2
// on its own (every layer here is ample and equally cheap, so it ties to
// the lowest index, 0) -- reproducing exactly the real-benchmark failure
// mode where a pin's own declared layer is never naturally reached.
// gr_verify's own connectivity check (matching eval2008.pl) is reproduced
// directly here: the route must touch each pin's exact (x, y, layer).
void testPinAccessLayerIsAlwaysReached() {
  Design d = parse("fr5route_selftest_pinlayer.gr", kPinLayerMismatchGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(rep.nets.size() == 1, "netPin produced a route");
  negotiateViaAssignment(d.grid, rep.nets);
  RoutedNet &rn = rep.nets[0];

  check(segsConnected(rn.segs),
        "the net is fully connected in 3D after pin-access stitching");

  auto touches = [&](int x, int y, int l) {
    for (const Seg &s : rn.segs) {
      if ((s.x1 == x && s.y1 == y && s.l1 == l) || (s.x2 == x && s.y2 == y && s.l2 == l)) {
        return true;
      }
    }
    return false;
  };
  check(touches(0, 0, 0), "pin A's own declared layer (index 0) is reached");
  check(touches(3, 0, 2),
        "pin B's own declared layer (index 2) is reached -- even though "
        "the wire's own greedy choice, driven purely by congestion, has "
        "no reason to land there on its own, exactly the gap "
        "stitchPinAccessForNet exists to close");
}

const char *kMultiNetMultiLayerGr = R"(grid 10 10 3
vertical capacity 4 4 4
horizontal capacity 4 4 4
minimum width 1 1 1
minimum spacing 0 0 0
via spacing 0 0 0
0 0 10 10
num net 3
netA 0 2 1
5 5 1
85 85 1
netB 1 4 1
15 5 1
75 5 1
15 95 1
15 15 1
netC 2 2 1
95 5 1
5 95 1
0
)";

// The end-to-end decisive test: a multi-net, multi-layer design routed
// through the real production pipeline (route() -> negotiateViaAssignment(), not
// any single mechanism in isolation) -- every net must be one connected
// component in full 3D (real layers plus any stitched vias), the actual
// property this whole stage exists to guarantee. The authoritative
// gr_verify/eval2008.pl cross-check happens separately against the real
// benchmark runs below, matching every prior generation's own convention
// (self-tests here are pure in-process checks; the real external-tool
// cross-check is part of this file's own real-benchmark verification,
// not --selftest).
void testEndToEndRoutingAndLayerAssignmentProducesAConnectedThreeDResult() {
  Design d = parse("fr5route_selftest_e2e.gr", kMultiNetMultiLayerGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(rep.nets.size() == 3, "all three nets produced a route");
  negotiateViaAssignment(d.grid, rep.nets);
  for (const RoutedNet &rn : rep.nets) {
    check(segsConnected(rn.segs),
          "net '" + rn.net->name +
              "' is a single connected component in full 3D after the "
              "real route() -> negotiateViaAssignment() pipeline");
  }
}

// ---------------------------------------------------------------------------
// Joint via-cost/capacity-aware tree DP tests: this file's own new
// addition over fr5route. A shared 2-layer, tight-via fixture anchors
// most of these -- a horizontal leg A=(0,0)-(5,0) and a vertical leg
// B=(5,0)-(5,5) meeting at (5,0), the smallest possible real branch
// point (exactly one via decision to make).
// ---------------------------------------------------------------------------

const char *kTightViaGr = R"(grid 8 8 2
vertical capacity 10 10
horizontal capacity 10 10
minimum width 1 1
minimum spacing 0 0
via spacing 10 10
0 0 10 10
num net 1
netAB 0 2 1
5 5 1
55 55 1
0
)";

// The decisive test: the joint DP avoids an avoidable via a greedy,
// independent choice would create. Real usage is pre-loaded so A's own
// cheapest layer in isolation is 0 and B's is 1 (a moderate margin), but
// the via site at (5,0) is tight enough (capacity 1, via spacing 10 on a
// 10x10 tile) that its cost dominates the wire-cost margin.
void testJointDPAvoidsAnAvoidableViaGreedyWouldCreate() {
  Design d = parse("fr6route_selftest_dpvia.gr", kTightViaGr);
  RealLayerPlan lp(d.grid);
  RealViaUsage rvu(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);
  check(viaCap.size() == 1 && viaCap[0] == 1,
        "via capacity between the two layers is tight, exactly 1 (sanity)");

  RealUsage ru(d.grid);
  for (int x = 0; x < 5; ++x) {
    ru.h[d.grid.hIndex(x, 0, 1)] += 1; // layer 1 slightly more loaded for A
  }
  for (int y = 0; y < 5; ++y) {
    ru.v[d.grid.vIndex(5, y, 0)] += 1; // layer 0 slightly more loaded for B
  }

  std::vector<Seg> segs = {{0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 5, 0}};
  NetTree t;
  check(buildNetTree(segs, t), "tree reconstruction succeeded (sanity)");
  check(t.nodes.size() == 3 && t.edges.size() == 2,
        "two tree edges meeting at one branch point (sanity)");

  std::vector<int> edgeLayer;
  int rootLayer = 0;
  std::vector<std::pair<int, int>> nodeStackRange;
  check(layerAssignDP(d.grid, ru, rvu, viaCap, lp, /*width=*/1, t, edgeLayer, rootLayer,
                       nodeStackRange),
        "the DP produced a result (sanity)");
  check(edgeLayer[0] == edgeLayer[1],
        "the joint DP matches both edges to the same layer -- accepting "
        "a wire-cost penalty on one of them to avoid the tight via site "
        "entirely, which a per-edge independent choice has no reason to "
        "do");

  // Contrast directly: fr5route's own inherited, independent
  // assignSegmentLayer, given the identical starting usage, has no
  // via-cost awareness and picks each edge's own local optimum
  // regardless of the other.
  RealUsage ru2(d.grid);
  for (int x = 0; x < 5; ++x) {
    ru2.h[d.grid.hIndex(x, 0, 1)] += 1;
  }
  for (int y = 0; y < 5; ++y) {
    ru2.v[d.grid.vIndex(5, y, 0)] += 1;
  }
  Seg sa{0, 0, 0, 5, 0, 0}, sb{5, 0, 0, 5, 5, 0};
  assignSegmentLayer(d.grid, ru2, lp, 1, sa);
  assignSegmentLayer(d.grid, ru2, lp, 1, sb);
  check(sa.l1 != sb.l1,
        "the OLD independent-greedy assignSegmentLayer picks different "
        "layers for A and B on the identical starting usage -- proving "
        "the joint DP's matching choice above is real, new behavior, "
        "not a coincidence both mechanisms would reach anyway");
}

// This file's own tuning knob (added after the real-benchmark result in
// HISTORY_COST_SWEEP.md Part 26) has a real, direct effect: on the
// identical tight-via fixture above, a low via weight should make the
// DP behave like the old independent-greedy path (mismatch, since the
// via cost that used to deter it is now negligible), not like the
// default weight=1.0 case (match).
void testViaWeightKnobHasRealEffect() {
  Design d = parse("fr6route_selftest_viaweight.gr", kTightViaGr);
  RealLayerPlan lp(d.grid);
  RealViaUsage rvu(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);

  RealUsage ru(d.grid);
  for (int x = 0; x < 5; ++x) {
    ru.h[d.grid.hIndex(x, 0, 1)] += 1;
  }
  for (int y = 0; y < 5; ++y) {
    ru.v[d.grid.vIndex(5, y, 0)] += 1;
  }

  std::vector<Seg> segs = {{0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 5, 0}};
  NetTree t;
  check(buildNetTree(segs, t), "tree reconstruction succeeded (sanity)");

  std::vector<int> edgeLayer;
  int rootLayer = 0;
  std::vector<std::pair<int, int>> nodeStackRange;
  check(layerAssignDP(d.grid, ru, rvu, viaCap, lp, 1, t, edgeLayer, rootLayer, nodeStackRange,
                       /*viaWeight=*/0.01),
        "the DP produced a result at a low via weight (sanity)");
  check(edgeLayer[0] != edgeLayer[1],
        "at a low via weight, the same tight-via site that made the "
        "default (1.0) match layers is no longer worth avoiding -- the "
        "DP mismatches instead, same as the old independent-greedy path "
        "-- proving the weight parameter genuinely reaches the DP's own "
        "cost computation, not just accepted and ignored");
}

// Via capacity is charged, and genuinely changes a later net's own
// decision, not just passively tracked. A separate fixture (via spacing
// 3, not 10) gives via capacity 3, headroom enough that a first net's
// own moderate wire-cost-vs-via tradeoff can go either way.
const char *kModerateViaGr = R"(grid 8 8 2
vertical capacity 10 10
horizontal capacity 10 10
minimum width 1 1
minimum spacing 0 0
via spacing 3 3
0 0 10 10
num net 1
netAB 0 2 1
5 5 1
55 55 1
0
)";

void testViaCapacityIsChargedAndInfluencesLaterDecisions() {
  Design d = parse("fr6route_selftest_viacap.gr", kModerateViaGr);
  RealLayerPlan lp(d.grid);
  RealViaUsage rvu(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);
  check(viaCap.size() == 1 && viaCap[0] == 3, "derived via capacity is 3 (sanity)");

  auto runOneNet = [&]() -> bool {
    RealUsage ru(d.grid); // fresh per net -- isolates the wire-cost side
    for (int x = 0; x < 5; ++x) {
      ru.h[d.grid.hIndex(x, 0, 1)] += 5;
    }
    for (int y = 0; y < 5; ++y) {
      ru.v[d.grid.vIndex(5, y, 0)] += 5;
    }
    std::vector<Seg> segs = {{0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 5, 0}};
    NetTree t;
    if (!buildNetTree(segs, t)) {
      return false;
    }
    std::vector<int> edgeLayer;
    int rootLayer = 0;
    std::vector<std::pair<int, int>> nodeStackRange;
    if (!layerAssignDP(d.grid, ru, rvu, viaCap, lp, 1, t, edgeLayer, rootLayer, nodeStackRange)) {
      return false;
    }
    RoutedNet rn;
    commitNetTree(d.grid, ru, rvu, 1, t, edgeLayer, nodeStackRange, rn);
    return edgeLayer[0] != edgeLayer[1];
  };

  bool net1Mismatched = runOneNet();
  check(net1Mismatched,
        "the first net, seeing an uncongested via site, prefers "
        "mismatching layers and paying for the still-cheap via over a "
        "larger wire-cost penalty");
  check(rvu.usage[viaIndex(d.grid, 5, 0, 0)] == 1,
        "the first net's via choice was actually charged into RealViaUsage");

  bool net2Mismatched = runOneNet();
  check(!net2Mismatched,
        "the second net, at the identical site now carrying the first "
        "net's charge, finds the same via has become more expensive than "
        "the wire-cost penalty and matches layers instead -- via capacity "
        "genuinely influences the decision, not just tracked for show");
}

// A real 3-edge branch point: parent P arrives at (5,0) from the left,
// child C1 goes up, child C2 continues right. Wire costs are engineered
// so each edge's own truly cheapest layer is overwhelmingly dominant --
// P at layer 0, C1 at layer 3, C2 at layer 5 -- forcing exactly the
// shape fr6route's own header flagged as a likely overcounting case.
const char *kThreeWayBranchGr = R"(grid 12 12 6
vertical capacity 100 100 100 100 100 100
horizontal capacity 100 100 100 100 100 100
minimum width 1 1 1 1 1 1
minimum spacing 0 0 0 0 0 0
via spacing 1 1 1 1 1 1
0 0 10 10
num net 1
netBranch 0 2 1
5 5 1
105 5 1
0
)";
