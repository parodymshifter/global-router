// pd39_selftest1.h -- part 1 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


int failures = 0;
void check(bool cond, const std::string &what) {
  std::cout << (cond ? "  ok   " : "  FAIL ") << what << "\n";
  if (!cond) {
    ++failures;
  }
}

Design parse(const std::string &path, const char *text) {
  std::ofstream out(path);
  out << text;
  out.close();
  return readGr(path);
}

bool segsConnected(const std::vector<Seg> &segs) {
  std::vector<long long> nodes;
  std::vector<std::pair<long long, long long>> links;
  auto key = [&](int x, int y, int l) {
    return (static_cast<long long>(l) * 100000 + y) * 100000 + x;
  };
  for (const Seg &s : segs) {
    bool sameLayer = s.l1 == s.l2;
    if (sameLayer && s.x1 == s.x2) {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        nodes.push_back(key(s.x1, y, s.l1));
      }
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        links.emplace_back(key(s.x1, y, s.l1), key(s.x1, y + 1, s.l1));
      }
    } else if (sameLayer && s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
        nodes.push_back(key(x, s.y1, s.l1));
      }
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        links.emplace_back(key(x, s.y1, s.l1), key(x + 1, s.y1, s.l1));
      }
    } else {
      nodes.push_back(key(s.x1, s.y1, s.l1));
      nodes.push_back(key(s.x1, s.y1, s.l2));
      links.emplace_back(key(s.x1, s.y1, s.l1), key(s.x1, s.y1, s.l2));
    }
  }
  std::sort(nodes.begin(), nodes.end());
  nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
  if (nodes.empty()) {
    return true;
  }
  std::vector<int> parent(nodes.size());
  for (size_t i = 0; i < nodes.size(); ++i) {
    parent[i] = static_cast<int>(i);
  }
  std::function<int(int)> find = [&](int a) {
    while (parent[a] != a) {
      parent[a] = parent[parent[a]];
      a = parent[a];
    }
    return a;
  };
  auto idx = [&](long long k) {
    return static_cast<int>(std::lower_bound(nodes.begin(), nodes.end(), k) - nodes.begin());
  };
  for (auto &lk : links) {
    int a = find(idx(lk.first)), b = find(idx(lk.second));
    if (a != b) {
      parent[a] = b;
    }
  }
  int root = find(0);
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (find(static_cast<int>(i)) != root) {
      return false;
    }
  }
  return true;
}

const char *kBasicGr = R"(grid 4 4 2
vertical capacity 0 2
horizontal capacity 2 0
minimum width 1 1
minimum spacing 0 0
via spacing 0 0
0 0 10 10
num net 3
netA 0 2 1
5 5 1
35 5 1
netD 1 3 1
5 5 1
35 5 1
5 35 1
netE 2 2 1
35 35 1
5 5 1
0
)";

void testBasicShapesStayOnFastTier() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(rep.nets.size() == 3, "all three basic nets produced a route");
  check(rep.bestOverflow == 0, "no overflow on an uncongested design");
  check(rep.escalatedCount == 0,
        "nothing escalates when the fast tier alone already succeeds");
  check(segsConnected(rep.nets[0].segs), "netA (straight run) is one component");
  check(segsConnected(rep.nets[1].segs), "netD (branch point) is one component");
  check(segsConnected(rep.nets[2].segs), "netE (high-to-low bend) is one component");
}

// A net whose only legal path needs two layer changes mid-route, avoiding
// two blockages on two different layers that don't overlap in position:
// layer 1 blocked at columns 3-4, layer 3 blocked at columns 6-7, spanning
// columns 0-9. No single fixed layer clears the whole span (that's the
// point -- unlike mroute's own self-test, where one layer happened to be
// fully open and a fixed-layer-per-run router could have found it by
// accident). The fast tier's routeNetFast can only pick one layer for the
// whole run and will land on ~1e9 forbidden-price cost no matter which it
// picks, leaving this net legally unresolvable by the fast tier alone --
// this is exactly what escalation exists to catch. The slow tier can zigzag
// layer1[0-3] -> hop -> layer3[3-6] -> hop -> layer1[6-9], clearing both
// blockages, at the cost of extra vias through the layer-2 via chain.
// vroute's own testEscalationSolvesWhatFastTierCannot is removed here: its
// fixture (kZigzagGr) specifically required a multi-layer detour -- two
// different real layers each blocked over a different x-range, so no
// single fixed layer choice clears the whole span -- which this file's 2D
// collapse (exactly one synthetic layer, summing every real layer's
// capacity into it) makes structurally inapplicable. There is no longer a
// "which layer" question for the fast tier to get stuck on. See
// HISTORY_COST_SWEEP.md's Part 21 for the fr1route entry documenting this
// and every other test removed for the same reason.

// The decisive claim this file's whole mechanism rests on: given several
// simultaneous sources, multiSourceDijkstra must find a path from whichever
// one is actually cheapest to reach a sink from -- not just the first
// source in the list, and not some fixed "primary" source with the rest
// treated as an afterthought. Coordinates here are tile indices (as the
// router sees them internally, after gr_io.h's own real-coordinate ->
// tile conversion, not the raw .gr file's micron values), matching
// kBasicGr's 4x4-tile grid: a "far" source at tile (0,0) standing in for
// where a pin might sit, and a "near" one at tile (2,0) -- standing in for
// a point somewhere in the middle of already-committed wire, which is
// exactly what netFootprint() feeds this function with during real net
// growth. A sink at tile (3,0) is 3 tiles from the far source but only 1
// from the near one.
void testMultiSourceDijkstraUsesCheapestSourceNotFirstInList() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  LayerPlan lp(g);
  SearchRegion region;

  std::vector<PathNode> sources = {{0, 0, 0}, {2, 0, 0}}; // far, then near
  std::vector<Point> sinks = {{3, 0}};
  MSMVResult r = routeStepMSMV(g, pr, lp, region, sources, sinks, 1);
  check(r.found, "a path exists between the sources and the sink (sanity)");
  check(r.path.front().x == 2 && r.path.front().y == 0,
        "the search used the near source (tile 2,0), not the far one "
        "(tile 0,0) listed first -- proves genuine multi-source selection "
        "by real cost, not list order");
  check(r.path.size() == 2,
        "the path length (2 grid points, tiles 2..3) matches the near "
        "source's 1-tile distance, not the far source's 3-tile one");
}

// The mirror claim on the sink side: given several simultaneous sinks, the
// search must stop at whichever is actually cheapest to reach -- exactly
// "which remaining pin is cheapest to connect next," the real question
// MSMV net growth asks every step. A single source at tile (0,0); a "far"
// sink at tile (3,0) listed first and a "near" sink at tile (1,0) listed
// second.
void testMultiSourceDijkstraStopsAtCheapestSink() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  LayerPlan lp(g);
  SearchRegion region;

  std::vector<PathNode> sources = {{0, 0, 0}};
  std::vector<Point> sinks = {{3, 0}, {1, 0}}; // far, then near
  MSMVResult r = routeStepMSMV(g, pr, lp, region, sources, sinks, 1);
  check(r.found, "a path exists between the source and a sink (sanity)");
  check(r.sinkIndex == 1,
        "the search stopped at the near sink (index 1, tile 1,0), not the "
        "far one listed first -- proves genuine multi-sink selection by "
        "real cost, not list order");
  check(r.path.size() == 2,
        "the path length (2 grid points, tiles 0..1) matches the near "
        "sink's 1-tile distance, not the far sink's 3-tile one");
}

// Ported from mroute.cpp's testPriceClampPreventsInfinity: a single-layer,
// single-track (capacity 1) corridor with a very wide net (minWidth 1000)
// blows usage/capacity to ~1000 the moment the net's own first commit
// charges it, sending negotiateWire's price toward literal infinity within
// a handful of rounds. With only one layer and one possible path, the fast
// tier can never legalize this net either, so it escalates to the slow
// tier -- exercising the exact code path (a real Dijkstra search relaxing a
// poisoned edge) where mroute's own version of this bug turned into a
// process-ending fail(). Proves the clamp ported into this file's
// negotiateWire actually prevents the same failure here, not just in
// mroute.cpp.
const char *kPriceOverflowGr = R"(grid 5 1 1
vertical capacity 0
horizontal capacity 1
minimum width 1
minimum spacing 0
via spacing 0
0 0 10 10
num net 1
netWide 0 2 1000
5 5 1
45 5 1
0
)";

void testPriceClampPreventsInfinity() {
  Design d = parse("vroute_selftest_priceoverflow.gr", kPriceOverflowGr);
  RunReport rep = route(d, 5, 5, 0.5, 1.0, HistMode::kAdditive, 1.0);
  check(rep.nets.size() == 1,
        "netWide still finds a route across multiple rounds on both tiers "
        "even though its own width alone drives its one shared edge far "
        "enough past capacity to overflow price to infinity without the "
        "clamp");
  check(segsConnected(rep.nets[0].segs), "netWide is one connected component");
}

// ---------------------------------------------------------------------------
// History-cost mechanism tests: the decisive behavioral change this file
// adds over hroute, plus the arithmetic edge cases CLAUDE.md's testing
// section requires for any formula that can legitimately see a zero.
// ---------------------------------------------------------------------------

// Two parallel horizontal corridors (layer 0 and layer 1) between the same
// two endpoints. This reproduces, directly against bestHLayer -- the real
// production cost function every fast-tier route decision goes through --
// exactly the plateau dynamic ZERO_OVERFLOW_CONVERGENCE_EXPERIMENT.md
// diagnosed: layer 0 was over capacity for a while, a net detoured off it,
// and its usage now reads comfortably clear. Layer 1 was never over
// capacity but has quietly kept the current-round pricing (lambda) climbing
// this whole time for unrelated reasons (other nets still contending for
// it). Under hroute's pricing alone (no history, or equivalently
// VROUTE_HIST_STEP=0) layer 0's frozen-but-lower lambda wins every time,
// even though nothing about the grid says returning to it is actually
// safe -- the exact "drift back" failure this file exists to fix. With
// permanent history accumulated against layer 0 from its earlier overflow,
// the same comparison flips.
// vroute's own testHistoryCostPreventsDriftBackToPreviouslyCongestedEdge
// is removed here: its whole premise was comparing bestHLayer's choice
// between two different *real* layers (one recently congested and now
// clear, one steadily moderate) -- a comparison this file's 2D collapse
// makes inapplicable, since there is only ever one synthetic layer to
// choose (LayerPlan::hLayers/vLayers are both {0}). The history-relax
// mechanism itself remains fully covered by the direct-arithmetic tests
// below (testRelaxationUndoesExactlyOneStepPerCleanRound and its
// siblings), which exercise updateHistory's own real production code, not
// a layer-choice comparison built on top of it.

// CLAUDE.md's arithmetic-edge-case section requires a test for every
// formula that can see a degenerate input, not just the happy path.
// updateHistory has no division (a plain usage > capacity comparison), so
// there is no capacity_e == 0 divide-by-zero to reproduce here the way
// priceExponentTerm has one -- but a zero/negative capacity edge is still a
// degenerate case worth a named test, because the *wrong* answer (silently
// accumulating history against an edge that was never usable) would still
// compound every round for the rest of the run without ever crashing,
// exactly the "wrong code still runs and still produces a route, just a
// worse one" failure mode CLAUDE.md warns about. Adapted for this file's
// own 2D collapse: kBasicGr's layer 1 alone being blocked (hcap 0) is not
// enough here, since the *summed* 2D capacity is layer 0's nonzero value
// plus layer 1's zero -- a genuinely nonzero 2D edge. The fixture needs
// every real layer blocked so the 2D-collapsed capacity itself is zero.
const char *kZeroCap2dGr = R"(grid 4 4 2
vertical capacity 0 0
horizontal capacity 0 0
minimum width 1 1
minimum spacing 0 0
via spacing 0 0
0 0 10 10
num net 1
netProbe 0 2 1
5 5 1
15 5 1
0
)";

void testHistoryIgnoresZeroCapacityEdges() {
  Design d = parse("fr1route_selftest_zerocap2d.gr", kZeroCap2dGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  Usage u(g);
  size_t idx = g.hIndex(0, 0, 0);
  check(u.capH[idx] <= 0,
        "fixture edge's 2D-collapsed capacity really is zero -- every real "
        "layer is blocked, not just one, so the sum genuinely vanishes");
  u.h[idx] = 999; // absurdly "over capacity" if compared naively
  updateHistory(g, pr, u, 1.0, HistMode::kAdditive, 1.0);
  check(pr.histH[idx] == 1.0,
        "a zero-2D-capacity edge's history term is never grown, matching "
        "negotiateWire's own treatment of the same edges -- nothing "
        "meaningful to accumulate against an edge that was never usable");
}

// The mechanism's whole point is that it only ever moves one direction.
// VROUTE_HIST_RELAX=0 must reproduce iroute's exact permanent behavior --
// this is the regression guard for that claim, not the relaxation
// mechanism itself (see testRelaxationUndoesExactlyOneStepPerCleanRound and
// testRelaxationFullyRestoresBaselineAfterEqualCleanRounds below for that).
void testDisablingRelaxReproducesPermanentBehavior() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  size_t idx = g.hIndex(0, 0, 0); // layer 0, horizontal capacity 2
  Usage over(g);
  over.h[idx] = 5; // over capacity
  updateHistory(g, pr, over, 1.0, HistMode::kAdditive, 1.0, 1, false, /*relaxEnabled=*/false);
  double afterOver = pr.histH[idx];
  check(afterOver > 1.0, "history grew while the edge was over capacity");

  Usage under(g);
  under.h[idx] = 0; // now comfortably clear
  updateHistory(g, pr, under, 1.0, HistMode::kAdditive, 1.0, 1, false, /*relaxEnabled=*/false);
  check(pr.histH[idx] == afterOver,
        "with VROUTE_HIST_RELAX=0, history never decreases even after usage "
        "drops back under capacity -- reproduces iroute's exact permanent "
        "behavior, the fallback this file's relaxation mechanism can always "
        "be switched off back to");
}

// The actual new mechanism: an edge dirty for exactly one round, then one
// clean round, should have its single growth operation popped and undone
// exactly -- back to the 1.0 no-op baseline, not merely "decreased."
void testRelaxationUndoesExactlyOneStepPerCleanRound() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  size_t idx = g.hIndex(0, 0, 0); // layer 0, horizontal capacity 2
  Usage over(g);
  over.h[idx] = 5; // over capacity
  updateHistory(g, pr, over, 0.05, HistMode::kAdditive, 1.0);
  check(std::abs(pr.histH[idx] - 1.05) < 1e-9,
        "one dirty round with step=0.05 grows history to exactly 1.05");

  Usage under(g);
  under.h[idx] = 0; // clear
  updateHistory(g, pr, under, 0.05, HistMode::kAdditive, 1.0);
  check(std::abs(pr.histH[idx] - 1.0) < 1e-9,
        "one clean round pops and undoes that exact 0.05 step -- history "
        "is back to the 1.0 no-op baseline, not just 'lower than before', "
        "the decisive behavioral change this file's relaxation mechanism "
        "is supposed to buy");
}

// The full claim from this file's header: an edge dirty for N rounds needs
// exactly N consecutive clean rounds to fully return to baseline -- not
// more, not less, and a partial run of clean rounds should leave a
// partial, LIFO-consistent penalty behind (proving the stack, not just a
// running total, is actually doing the work).
void testRelaxationFullyRestoresBaselineAfterEqualCleanRounds() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  size_t idx = g.hIndex(0, 0, 0); // layer 0, horizontal capacity 2
  Usage over(g);
  over.h[idx] = 5;
  Usage under(g);
  under.h[idx] = 0;

  // Three dirty rounds: 1.0 -> 1.05 -> 1.10 -> 1.15.
  for (int i = 0; i < 3; ++i) {
    updateHistory(g, pr, over, 0.05, HistMode::kAdditive, 1.0);
  }
  check(std::abs(pr.histH[idx] - 1.15) < 1e-9,
        "three dirty rounds at step=0.05 grow history to exactly 1.15");

  // Two clean rounds should only partially unwind it -- LIFO pops two of
  // the three pushed 0.05 increments, leaving exactly one behind (1.05),
  // not an averaged or proportional decay to some other value.
  updateHistory(g, pr, under, 0.05, HistMode::kAdditive, 1.0);
  updateHistory(g, pr, under, 0.05, HistMode::kAdditive, 1.0);
  check(std::abs(pr.histH[idx] - 1.05) < 1e-9,
        "two clean rounds after three dirty ones leaves exactly one "
        "increment (1.05), not fully relaxed yet -- proves this is a LIFO "
        "stack of individual operations, not a running total that would "
        "have no way to represent a partial unwind");

  // The third consecutive clean round finishes the job exactly.
  updateHistory(g, pr, under, 0.05, HistMode::kAdditive, 1.0);
  check(std::abs(pr.histH[idx] - 1.0) < 1e-9,
        "the third consecutive clean round -- matching the three dirty "
        "rounds that earned the penalty -- fully restores the 1.0 no-op "
        "baseline exactly, per this file's header claim");
}

// VROUTE_HIST_STREAK: growth must be gated behind N *consecutive*
// over-capacity round boundaries, and a single clear round must reset the
// count to zero rather than merely pausing it -- otherwise an edge that
// flickers over/under/over capacity every other round would still
// eventually accumulate growth from unrelated non-consecutive rounds,
// which defeats the entire point of requiring a *streak*.
void testHistoryStreakRequiresConsecutiveOvercapacityRounds() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices pr(g);
  size_t idx = g.hIndex(0, 0, 0); // layer 0, horizontal capacity 2
  Usage over(g);
  over.h[idx] = 5;
  Usage under(g);
  under.h[idx] = 0;

  const int streakThreshold = 3;
  // Two consecutive over-capacity rounds -- short of the threshold.
  updateHistory(g, pr, over, 1.0, HistMode::kAdditive, 1.0, streakThreshold, false);
  updateHistory(g, pr, over, 1.0, HistMode::kAdditive, 1.0, streakThreshold, false);
  check(pr.histH[idx] == 1.0,
        "two consecutive over-capacity rounds is still short of a streak "
        "threshold of 3: no growth yet");

  // A single clear round in between breaks the streak entirely.
  updateHistory(g, pr, under, 1.0, HistMode::kAdditive, 1.0, streakThreshold, false);
  updateHistory(g, pr, over, 1.0, HistMode::kAdditive, 1.0, streakThreshold, false);
  updateHistory(g, pr, over, 1.0, HistMode::kAdditive, 1.0, streakThreshold, false);
  check(pr.histH[idx] == 1.0,
        "2 over + 1 clear + 2 over never reaches 3 *consecutive* "
        "over-capacity rounds -- the interruption resets the streak, so "
        "history still hasn't grown even though 4 of 5 rounds were over "
        "capacity");

  // The third consecutive over-capacity round finally unlocks growth.
  updateHistory(g, pr, over, 1.0, HistMode::kAdditive, 1.0, streakThreshold, false);
  check(pr.histH[idx] > 1.0,
        "the 3rd consecutive over-capacity round reaches the streak "
        "threshold and history finally grows");
}

// VROUTE_HIST_SCALE=overflow: an edge sitting further over capacity should
// accumulate history faster than one just barely over, unlike the default
// flat step which treats "1 unit over" and "10x over" identically.
void testHistoryScalesWithOverflowMagnitude() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  Prices prFlat(g), prScaled(g);
  size_t idx = g.hIndex(0, 0, 0); // layer 0, horizontal capacity 2
  Usage barelyOver(g);
  barelyOver.h[idx] = 3; // capacity 2 -> ratio 1.5x
  Usage wayOver(g);
  wayOver.h[idx] = 20; // capacity 2 -> ratio 10x

  updateHistory(g, prFlat, barelyOver, 1.0, HistMode::kAdditive, 1.0, 1, false);
  double flatBarely = prFlat.histH[idx];
  Prices prFlat2(g);
  updateHistory(g, prFlat2, wayOver, 1.0, HistMode::kAdditive, 1.0, 1, false);
  double flatWayOver = prFlat2.histH[idx];
  check(flatBarely == flatWayOver,
        "flat scaling (the default) grows a barely-over edge and a "
        "way-over edge by the identical step -- it does not distinguish "
        "overflow magnitude at all");

  updateHistory(g, prScaled, barelyOver, 1.0, HistMode::kAdditive, 1.0, 1, true);
  double scaledBarely = prScaled.histH[idx];
  Prices prScaled2(g);
  updateHistory(g, prScaled2, wayOver, 1.0, HistMode::kAdditive, 1.0, 1, true);
  double scaledWayOver = prScaled2.histH[idx];
  check(scaledWayOver > scaledBarely,
        "VROUTE_HIST_SCALE=overflow makes the 10x-over edge accumulate "
        "history faster than the 1.5x-over edge in the very same round -- "
        "the decisive behavioral change this mode is supposed to buy");
  check(scaledWayOver > flatWayOver,
        "the way-over edge grows faster under overflow-scaling than it "
        "would have under the flat default");
}

// VROUTE_HIST_MODE=ratio: histH *= usage/capacity directly, no separate
// step or factor. A user-proposed formula, n2 = n1*(1 + overflow_percent/100),
// which is algebraically exactly usage/capacity when "overflow_percent" is
// the excess over capacity as a percentage (e.g. usage=150,cap=100 -> 50%
// -> 1 + 0.5 = 1.5 = 150/100).
void testHistoryRatioModeMultipliesByUsageOverCapacityExactly() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  size_t idx = g.hIndex(0, 0, 0); // layer 0, horizontal capacity 2
  Prices pr(g);
  Usage fiftyOver(g);
  fiftyOver.h[idx] = 3; // capacity 2 -> ratio exactly 1.5
  updateHistory(g, pr, fiftyOver, /*histStep=*/0.0, HistMode::kRatio, /*histFactor=*/0.0);
  check(std::abs(pr.histH[idx] - 1.5) < 1e-9,
        "VROUTE_HIST_MODE=ratio on a 50%-over edge (usage 3, capacity 2) "
        "multiplies history by exactly 1.5 -- histStep/histFactor play no "
        "role at all in this mode, only the live usage/capacity ratio");

  Usage tenXOver(g);
  tenXOver.h[idx] = 20; // capacity 2 -> ratio exactly 10.0
  updateHistory(g, pr, tenXOver, 0.0, HistMode::kRatio, 0.0);
  check(std::abs(pr.histH[idx] - 15.0) < 1e-9,
        "a second round at 10x capacity multiplies the already-1.5 history "
        "by exactly 10 more (1.5*10=15) -- confirms this mode compounds "
        "multiplicatively round over round against the real production "
        "history term, not just a single isolated call");
}

// VROUTE_HIST_RATIO_EXPONENT: squaring the ratio should punish a badly-over
// edge much harder while barely changing a barely-over one -- the decisive
// property the user proposed this for.
void testHistoryRatioExponentSquaresTheRatio() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  size_t idx = g.hIndex(0, 0, 0); // layer 0, horizontal capacity 2
  Prices prBarely(g);
  Usage barelyOver(g);
  barelyOver.h[idx] = 3; // capacity 2 -> ratio 1.5
  updateHistory(g, prBarely, barelyOver, 0.0, HistMode::kRatio, 0.0, 1, false, true,
                /*ratioExponent=*/2.0);
  check(std::abs(prBarely.histH[idx] - 2.25) < 1e-9,
        "exponent 2 on a 1.5x-over edge multiplies history by exactly "
        "1.5^2=2.25, not the plain 1.5 exponent-1 would give");

  Prices prWayOver(g);
  Usage tenXOver(g);
  tenXOver.h[idx] = 20; // capacity 2 -> ratio 10
  updateHistory(g, prWayOver, tenXOver, 0.0, HistMode::kRatio, 0.0, 1, false, true,
                /*ratioExponent=*/2.0);
  check(std::abs(prWayOver.histH[idx] - 100.0) < 1e-9,
        "exponent 2 on a 10x-over edge multiplies history by exactly "
        "10^2=100 -- squaring punishes the badly-over edge far more "
        "aggressively relative to the barely-over one (100/2.25=44.4x "
        "apart) than plain ratio mode would (10/1.5=6.7x apart), the "
        "decisive behavioral difference this parameter is supposed to buy");
}

// VROUTE_HIST_EXPONENT_ESCALATION: the effective exponent for a round's
// growth should climb with how many still-unrelaxed penalties are already
// on the stack, and a relaxed edge should use a *lower* effective exponent
// for its next penalty than an edge that stayed dirty continuously -- not
// merely end up at a lower history value, the escalation level itself must
// have dropped. Uses a fixed usage/capacity=2.0 throughout (capacity 2,
// usage 4) so every factor is an exact power of 2, checkable exactly.
void testExponentEscalationTracksStackSizeAndRelaxesWithIt() {
  Design d = parse("vroute_selftest_basic.gr", kBasicGr);
  const RoutingGrid &g = d.grid;
  size_t idx = g.hIndex(0, 0, 0); // layer 0, horizontal capacity 2
  Usage over(g);
  over.h[idx] = 4; // ratio exactly 2.0
  Usage under(g);
  under.h[idx] = 0;
  constexpr double base = 1.0, escalation = 1.0;

  // Edge A: three straight dirty rounds, no relaxation in between.
  // exponents used: 1.0 (stack 0), 2.0 (stack 1), 3.0 (stack 2) ->
  // history: 2 -> 2*4=8 -> 8*8=64.
  Prices prA(g);
  for (int i = 0; i < 3; ++i) {
    updateHistory(g, prA, over, 0.0, HistMode::kRatio, 0.0, 1, false, true, base, escalation);
  }
  check(std::abs(prA.histH[idx] - 64.0) < 1e-6,
        "three straight dirty rounds with escalation=1.0 produce exactly "
        "2*4*8=64 (exponents 1,2,3 in turn) -- confirms escalation climbs "
        "with consecutive, unrelaxed penalties");

  // Edge B: same three dirty rounds, then two clean rounds (relaxes the
  // stack from 3 down to 1), then a fourth dirty round.
  Prices prB(g);
  for (int i = 0; i < 3; ++i) {
    updateHistory(g, prB, over, 0.0, HistMode::kRatio, 0.0, 1, false, true, base, escalation);
  }
  updateHistory(g, prB, under, 0.0, HistMode::kRatio, 0.0, 1, false, true, base, escalation);
  updateHistory(g, prB, under, 0.0, HistMode::kRatio, 0.0, 1, false, true, base, escalation);
  check(std::abs(prB.histH[idx] - 2.0) < 1e-6,
        "two clean rounds after the same three dirty ones relax the stack "
        "from size 3 down to 1 (64 -> /8 -> 8 -> /4 -> 2), exactly "
        "mirroring testRelaxationFullyRestoresBaselineAfterEqualCleanRounds' "
        "own LIFO-undo arithmetic");
  updateHistory(g, prB, over, 0.0, HistMode::kRatio, 0.0, 1, false, true, base, escalation);
  check(std::abs(prB.histH[idx] - 8.0) < 1e-6,
        "edge B's fourth dirty round, with only 1 unrelaxed penalty on its "
        "stack, uses effective exponent 1.0+1.0*1=2.0 (2^2=4, 2*4=8)");

  Usage overStill(g); // fourth straight dirty round for edge A, no relax
  overStill.h[idx] = 4;
  updateHistory(g, prA, overStill, 0.0, HistMode::kRatio, 0.0, 1, false, true, base, escalation);
  check(std::abs(prA.histH[idx] - 1024.0) < 1e-3,
        "edge A's fourth dirty round, having never relaxed (stack still "
        "at 3), uses effective exponent 1.0+1.0*3=4.0 (2^4=16, 64*16=1024)");
  check(prA.histH[idx] > prB.histH[idx] * 100,
        "the decisive comparison: two edges on their 4th dirty round each, "
        "but the one that got two clean rounds in between (edge B, "
        "history=8) ends up over 100x lower than the one that never "
        "relaxed (edge A, history=1024) -- relaxation lowers the "
        "escalation level itself, not just the raw history value, exactly "
        "the property VROUTE_HIST_EXPONENT_ESCALATION's header claims by "
        "reusing the stack's own size as the escalation count");
}

// ---------------------------------------------------------------------------
// 2D-collapse mechanism tests: this file's own new addition over vroute.
// ---------------------------------------------------------------------------

// A capacity *adjustment* (not just the nominal per-layer default) must
// carry through the 2D sum -- computeCapH2d/computeCapV2d read the
// dense, post-adjustment g.hcap/g.vcap arrays, not g.hCapLayer/vCapLayer,
// so a real .gr reduced-capacity record on one layer must change exactly
// that layer's contribution to the 2D total, not the whole thing.
const char *kCapAdjust2dGr = R"(grid 4 1 2
vertical capacity 0 0
horizontal capacity 10 10
minimum width 1 1
minimum spacing 0 0
via spacing 0 0
0 0 10 10
num net 1
netProbe 0 2 1
5 5 1
35 5 1
1
1 0 1 2 0 1 3
)";

void testGrid2dCapacityIsExactPostAdjustmentSumAcrossLayers() {
  Design d = parse("fr1route_selftest_capadjust.gr", kCapAdjust2dGr);
  const RoutingGrid &g = d.grid;
  Usage u(g);
  // Untouched edge: both layers at their nominal 10 -> 20.
  check(u.capH[g.hIndex(0, 0, 0)] == 20,
        "an untouched edge's 2D capacity is the plain sum of both layers' "
        "nominal capacity (10+10=20)");
  // Adjusted edge: layer 0 was set to 3 by the .gr adjustment record,
  // layer 1 stays at its nominal 10 -> 13, not 20.
  check(u.capH[g.hIndex(1, 0, 0)] == 13,
        "the adjusted edge's 2D capacity reflects the real post-adjustment "
        "value (3) on layer 0 plus layer 1's untouched nominal 10 -- 13, "
        "not the nominal-only 20 -- proving the sum reads g.hcap (dense, "
        "post-adjustment), not g.hCapLayer (nominal per-layer defaults)");
}

// The decisive claim this whole file exists to test: a net whose required
// width exceeds *every individual layer's* capacity, but not their sum,
// is unroutable without overflow under any single-layer choice a 3D
// router could make (10 > 4 on layer 0, 1, or 2 -- picking the least-bad
// layer still overflows by exactly 10-4=6, unavoidably, since this net's
// one edge is its only edge), yet is perfectly routable at 0 overflow
// once every layer's capacity is pooled into one 2D edge (4+4+4=12 >= 10).
// This is the real HISTORY_COST_SWEEP.md Part 9 mechanism, reproduced on
// a fixture small enough to verify by inspection rather than by running
// a second router: no single-layer choice can ever clear this net, by
// construction, and this file's own real production route() clears it
// exactly.
const char *kPoolsAcrossLayersGr = R"(grid 2 1 3
vertical capacity 0 0 0
horizontal capacity 4 4 4
minimum width 1 1 1
minimum spacing 0 0 0
via spacing 0 0 0
0 0 10 10
num net 1
netWide 0 2 10
5 5 1
15 5 1
0
)";

void testTwoDRoutingClearsAnOverflowNoSingleLayerChoiceCanClear() {
  Design d = parse("fr1route_selftest_pools.gr", kPoolsAcrossLayersGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(rep.nets.size() == 1, "netWide produced a route");
  check(rep.convergedToZero && rep.bestOverflow == 0,
        "0 overflow -- on any single real layer this net's own width (10) "
        "alone exceeds that layer's whole capacity (4), so no per-layer "
        "choice could ever avoid a 6-unit overflow on this edge; pooling "
        "every layer's capacity into one 2D edge (4+4+4=12) is what makes "
        "0 achievable at all, the direct test of this file's whole reason "
        "to exist");
  check(segsConnected(rep.nets[0].segs), "netWide is one connected component");
}

// VROUTE_MSMV=0's inherited fixed-topology slow tier (routeNetSlow /
// boundedDijkstra, not routeNetSlowMSMV / multiSourceDijkstra) must still
// work correctly after the 2D collapse -- exercises the *other* search
// path this file also collapsed, not just the MSMV one every other test
// here happens to exercise via route()'s own default.
void testFixedTopologySlowTierStillWorksAfterTheCollapse() {
  Design d = parse("fr1route_selftest_basic.gr", kBasicGr);
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0,
                         /*streakThreshold=*/1, /*scaleByOverflow=*/false,
                         /*relaxEnabled=*/true, /*ratioExponent=*/1.0,
                         /*exponentEscalation=*/0.0, /*useMSMV=*/false);
  check(rep.nets.size() == 3, "all three basic nets produced a route with VROUTE_MSMV=0");
  check(rep.bestOverflow == 0, "no overflow on an uncongested design via the fixed-topology path either");
  for (const RoutedNet &rn : rep.nets) {
    check(segsConnected(rn.segs), "each net routed via the fixed-topology 2D path is one component");
  }
  // Part 215 (2026-11-24, review F2): the basic design never congests, so no net escalates and the lines above passed
  // with routeNetSlow, routeSegment and boundedDijkstra never run. A congested design (testSlowTierBestStateIsKept's
  // kind: 250 small nets on a 40 x 40 grid of capacity 2, with two fast rounds) escalates nets to the fixed-topology
  // tier; the counter shows its searches ran, and the routes must still be whole and no worse than the start.
  std::string gr = "grid 40 40 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 250\n";
  unsigned st = 777;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  for (int i = 0; i < 250; ++i) {
    int np = 2 + rnd(3), cx = rnd(40), cy = rnd(40);
    gr += "n" + std::to_string(i) + " " + std::to_string(i) + " " + std::to_string(np) + " 1\n";
    for (int k = 0; k < np; ++k) {
      int x = std::min(39, std::max(0, cx + rnd(15) - 7)), y = std::min(39, std::max(0, cy + rnd(15) - 7));
      gr += std::to_string(x * 10 + 5) + " " + std::to_string(y * 10 + 5) + " 1\n";
    }
  }
  gr += "0\n";
  Design dc = parse("pd39route_selftest_fixedslow.gr", gr.c_str());
  RunReport fast = route(dc, 2, 0, 0.02, 1.0, HistMode::kAdditive, 1.0, 1, false, true, 1.0, 0.0, false);
  const long long before = gFixedTopologySlowRoutes.load();
  RunReport slow = route(dc, 2, 6, 0.02, 1.0, HistMode::kAdditive, 1.0, 1, false, true, 1.0, 0.0, false);
  const long long searches = gFixedTopologySlowRoutes.load() - before;
  bool whole = slow.nets.size() == fast.nets.size() && slow.nets.size() >= 240; // 248: two nets sit in one tile
  for (const RoutedNet &rn : slow.nets) { // connected, and on every pin tile (an empty route is "connected" too)
    std::set<std::pair<int, int>> on;
    for (const Seg &sg : rn.segs) {
      for (int x = std::min(sg.x1, sg.x2); x <= std::max(sg.x1, sg.x2); ++x) {
        for (int y = std::min(sg.y1, sg.y2); y <= std::max(sg.y1, sg.y2); ++y) {
          on.insert({x, y});
        }
      }
    }
    whole &= segsConnected(rn.segs) && rn.pts.size() >= 2;
    for (const Point &pt : rn.pts) {
      whole &= on.count({pt.x, pt.y}) == 1;
    }
  }
  check(fast.bestOverflow > 0 && slow.escalatedCount > 0 && searches > 0,
        "congested design, VROUTE_MSMV=0: nets escalate and the fixed-topology slow tier searches (" +
            std::to_string(slow.escalatedCount) + " escalated, " + std::to_string(searches) + " searches)");
  check(whole && slow.bestOverflow <= fast.bestOverflow,
        "congested design, VROUTE_MSMV=0: every net whole, overflow " + std::to_string(slow.bestOverflow) +
            " no worse than the fast tier's " + std::to_string(fast.bestOverflow));
}

// FR1ROUTE_TWOD_ONLY is accepted as a reserved knob in this generation but
// has no effect yet -- this file has no layer-assignment stage to stop
// before (that is fr2route's own job). Confirms that claim directly: the
// same fixture, routed with and without the env var set, produces
// identical results, so the variable is a genuinely safe no-op placeholder
// right now, not a silently-wrong one.
void testTwodOnlyFlagIsInertInThisGeneration() {
  Design d1 = parse("fr1route_selftest_twod_a.gr", kBasicGr);
  RunReport without = route(d1, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);

  setenv("FR1ROUTE_TWOD_ONLY", "1", 1);
  Design d2 = parse("fr1route_selftest_twod_b.gr", kBasicGr);
  RunReport with = route(d2, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  unsetenv("FR1ROUTE_TWOD_ONLY");

  check(with.bestOverflow == without.bestOverflow,
        "FR1ROUTE_TWOD_ONLY=1 changes nothing yet -- reserved for fr2route, "
        "where it will skip that generation's new layer-assignment stage; "
        "this generation has no such stage to skip, so route() itself "
        "never reads this variable at all");
}

// ---------------------------------------------------------------------------
// Steinerization mechanism tests: this file's own new addition over
// fr1route. The same hand-derived 3-point shape anchors most of these:
// a=(0,0), b=(10,0), i=(5,10) [the hub -- degree 2 in the plain MST,
// index 0 in the point list passed to steinerizeTree]. The plain MST
// connects a-b (span 10) and a-i (span 15), total 25. The exact median
// Steiner point is S=(5,0): connecting a-S (5), b-S (5), i-S (10) totals
// 20 -- strictly less, and hand-checkable exactly.
// ---------------------------------------------------------------------------

void testMedianSteinerPointIsExact() {
  check(median3(1, 5, 3) == 3, "median of {1,5,3} is 3");
  check(median3(7, 2, 2) == 2, "median of {7,2,2} (a repeated value) is 2");
  check(median3(9, 9, 9) == 9, "median of three equal values is that value");

  std::vector<Point> pts = {{0, 0}, {10, 0}, {5, 10}}; // a, b, i
  std::vector<std::pair<int, int>> mst = {{0, 1}, {0, 2}}; // plain MST: a-b, a-i
  SteinerResult sr = steinerizeTree(pts, mst);
  check(sr.pts.size() == 4, "one new Steiner point was appended (sanity)");
  check(sr.pts[3].x == 5 && sr.pts[3].y == 0,
        "the real production steinerizeTree computes exactly S=(5,0) -- "
        "median(0,10,5)=5 on x, median(0,0,10)=0 on y -- matching the "
        "hand-derived Steiner point exactly, not just 'some' new point");
}

// The decisive test: steinerizeTree's real output has strictly less total
// Manhattan span (20) than the plain MST it replaced (25) on the hand-
// derived hub shape above.
void testSteinerizationStrictlyReducesTotalSpan() {
  std::vector<Point> pts = {{0, 0}, {10, 0}, {5, 10}};
  std::vector<std::pair<int, int>> mst = {{0, 1}, {0, 2}};

  int plainSpan = 0;
  for (auto &e : mst) {
    plainSpan += manhattan(pts[e.first], pts[e.second]);
  }
  check(plainSpan == 25, "the plain MST's own total span is 25 (sanity)");

  SteinerResult sr = steinerizeTree(pts, mst);
  int steinerSpan = 0;
  for (auto &e : sr.edges) {
    steinerSpan += manhattan(sr.pts[e.first], sr.pts[e.second]);
  }
  check(steinerSpan == 20,
        "the real production steinerizeTree's own output totals exactly "
        "20 -- strictly less than the plain MST's 25 -- the direct, "
        "hand-verified proof this mechanism does what it claims");
}

// No-op when it wouldn't help: three collinear points, where the middle
// point is already its own coordinate median -- steinerizeTree must
// return the tree completely unchanged (no new point, identical edges),
// proving the "strictly better only" gate is real, not always-on.
void testSteinerizationIsANoOpWhenTheHubIsAlreadyOptimal() {
  std::vector<Point> pts = {{0, 0}, {10, 0}, {5, 0}}; // a, b, i -- i is the midpoint
  std::vector<std::pair<int, int>> mst = mstEdges(pts);
  check(mst.size() == 2, "three points form a 2-edge tree (sanity)");

  SteinerResult sr = steinerizeTree(pts, mst);
  check(sr.pts.size() == pts.size(),
        "no new point was appended -- the collinear midpoint is already "
        "its own median, so there is nothing to gain");
  check(sr.edges.size() == mst.size(),
        "the edge list is unchanged in size");
  std::vector<std::pair<int, int>> sortedOrig = mst, sortedNew = sr.edges;
  auto normalize = [](std::pair<int, int> &e) {
    if (e.first > e.second) {
      std::swap(e.first, e.second);
    }
  };
  for (auto &e : sortedOrig) {
    normalize(e);
  }
  for (auto &e : sortedNew) {
    normalize(e);
  }
  std::sort(sortedOrig.begin(), sortedOrig.end());
  std::sort(sortedNew.begin(), sortedNew.end());
  check(sortedOrig == sortedNew,
        "the exact same edges (endpoint pairs), not just the same count, "
        "come back out -- a genuinely inert no-op, not a coincidentally "
        "equal-cost rewrite");
}

// Tree validity: steinerizeTree's output must remain a valid tree (exactly
// pts.size()-1 edges, one connected component, no cycles) on a larger,
// multi-branch point set -- checked by direct union-find over the output
// edge list, independent of steinerizeTree's own internal bookkeeping.
void testSteinerizedOutputIsAlwaysAValidTree() {
  std::vector<Point> pts = {{0, 0}, {10, 0}, {5, 10}, {5, -10}, {20, 0}, {5, 20}};
  std::vector<std::pair<int, int>> mst = mstEdges(pts);
  SteinerResult sr = steinerizeTree(pts, mst);

  check(sr.edges.size() == sr.pts.size() - 1,
        "edge count is exactly one less than point count -- the tree "
        "invariant holds however many nodes were Steinerized");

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
  check(!anyCycle, "no cycle was introduced by any Steinerization");
  int root = find(0);
  bool allConnected = true;
  for (size_t i = 0; i < sr.pts.size(); ++i) {
    if (find(static_cast<int>(i)) != root) {
      allConnected = false;
    }
  }
  check(allConnected, "every point, original and Steiner both, is in one connected component");
}

// FR3ROUTE_STEINERIZE=0 must reproduce fr1route's exact plain-MST
// topology -- checked directly and structurally: with it disabled, a net
// built from the hub fixture above must come back with exactly its
// original 3 points, no 4th Steiner point ever appended.
const char *kHubGr = R"(grid 12 12 1
vertical capacity 20
horizontal capacity 20
minimum width 1
minimum spacing 0
via spacing 0
0 0 10 10
num net 1
netHub 0 3 1
5 5 1
105 5 1
55 105 1
0
)";

void testDisablingSteinerizeReproducesPlainMstTopology() {
  Design d = parse("fr3route_selftest_notier.gr", kHubGr);
  // This fixture has only 3 pins, squarely inside this file's own exact-
  // Steiner degree range -- both switches must be off to actually reach
  // fr1route's plain MST, not just FR3ROUTE_STEINERIZE.
  RunReport rep = route(d, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0,
                         /*streakThreshold=*/1, /*scaleByOverflow=*/false,
                         /*relaxEnabled=*/true, /*ratioExponent=*/1.0,
                         /*exponentEscalation=*/0.0, /*useMSMV=*/true,
                         /*useSteinerize=*/false, /*useExactSteiner=*/false);
  check(rep.nets.size() == 1, "netHub produced a route with FR3ROUTE_STEINERIZE=0");
  check(rep.nets[0].pts.size() == 3,
        "with Steinerization disabled, the net comes back with exactly "
        "its original 3 pins -- no Steiner point was ever appended, "
        "confirming the toggle genuinely disables the mechanism rather "
        "than just leaving it unused");
}

// The end-to-end decisive test: routed through the real production
// pipeline (route(), not steinerizeTree in isolation), the hub net's
// total charged wirelength (summed segment span) is exactly 20 with
// Steinerization enabled versus exactly 25 with it disabled -- the same
// hand-derived numbers as testSteinerizationStrictlyReducesTotalSpan,
// now reproduced through real candidate generation and commit. Every
// segment here is a pure single-axis run (no jog needed either way,
// since each Steinerized edge is purely horizontal or vertical and the
// plain MST's diagonal edge's total span is jog-invariant, the same
// Manhattan-distance property this project's own history already relies
// on elsewhere), so the real fast tier's specific candidate choice cannot
// change the total either way.
void testEndToEndSteinerizationReducesRealChargedWirelength() {
  auto totalSpan = [](const RunReport &rep) {
    long long total = 0;
    for (const RoutedNet &rn : rep.nets) {
      for (const Seg &s : rn.segs) {
        total += std::abs(s.x2 - s.x1) + std::abs(s.y2 - s.y1);
      }
    }
    return total;
  };

  Design dWith = parse("fr3route_selftest_e2e_with.gr", kHubGr);
  RunReport withSteiner = route(dWith, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0);
  check(withSteiner.bestOverflow == 0, "the hub net is uncongested (sanity)");
  check(totalSpan(withSteiner) == 20,
        "with Steinerization enabled (default), the real production "
        "route() charges exactly 20 total tile-edges for this net -- this "
        "file's own exact Dreyfus-Wagner solve reaches the same S=(5,0) "
        "topology fr3route's cheap median pass found (the coordinate-wise "
        "median is the true 3-terminal optimum, so exact and cheap agree "
        "exactly on a 3-pin net), not the plain MST");

  Design dWithout = parse("fr3route_selftest_e2e_without.gr", kHubGr);
  // Both switches off: this fixture's 3 pins are squarely inside the
  // exact solve's degree range, so useExactSteiner must also be disabled
  // to actually reach fr1route's plain MST.
  RunReport withoutSteiner = route(dWithout, 30, 5, 0.02, 1.0, HistMode::kAdditive, 1.0,
                                    /*streakThreshold=*/1, /*scaleByOverflow=*/false,
                                    /*relaxEnabled=*/true, /*ratioExponent=*/1.0,
                                    /*exponentEscalation=*/0.0, /*useMSMV=*/true,
                                    /*useSteinerize=*/false, /*useExactSteiner=*/false);
  check(totalSpan(withoutSteiner) == 25,
        "with Steinerization disabled, the same net charges exactly 25 -- "
        "the plain MST's own total span, confirmed through the real "
        "production pipeline end to end, not just steinerizeTree alone");
}
