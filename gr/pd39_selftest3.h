// pd39_selftest3.h -- part 3 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// The decisive test for this generation's own fix. fr6route's own
// pairwise-chain model would have charged chain(0,3)=3 plus chain(0,5)=5
// = 8 via unit-steps to connect this exact solution (double-counting the
// shared 0->3 portion); the true physical cost is one stack spanning
// 0 to 5, 5 steps. Confirms the new model finds the true span, charges
// exactly 5 -- not 8 -- and still lets every edge keep its own
// genuinely cheapest layer rather than being forced to compromise.
// testSharedViaStackReplacesOvercountedPairwiseChainsTail: what follows the guard of testSharedViaStackReplacesOvercountedPairwiseChains.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void testSharedViaStackReplacesOvercountedPairwiseChainsTail(T0 &d, T1 &ru, T2 &rvu, T3 &t, T4 &edgeLayer, T5 &nodeStackRange, T6 &branchNode) {
  check(nodeStackRange[branchNode] == std::make_pair(0, 5),
        "the branch point's own resolved via-stack range is exactly "
        "[0,5] -- one shared stack spanning every layer actually used "
        "there, not fr6route's own separate per-neighbor chains");

  RoutedNet rn;
  commitNetTree({d.grid, ru, rvu}, 1, t, {edgeLayer, nodeStackRange}, rn);
  check(segsConnected(rn.segs),
        "the committed net is fully connected in 3D through the shared "
        "stack");

  int viaSteps = 0;
  for (const Seg &s : rn.segs) {
    if (s.x1 == s.x2 && s.y1 == s.y2 && s.l1 != s.l2) {
      ++viaSteps;
    }
  }
  check(viaSteps == 5,
        "exactly 5 via unit-steps were emitted at the branch point -- the "
        "true cost of one 0->5 stack. fr6route's own pairwise-chain model "
        "would have charged chain(0,3)=3 plus chain(0,5)=5 = 8 for this "
        "exact same solution, double-counting the shared 0->3 portion");

  long long totalViaUsage = 0;
  for (long long u : rvu.usage) {
    totalViaUsage += u;
  }
  check(totalViaUsage == 5,
        "RealViaUsage was charged exactly 5 times total, matching the "
        "shared stack -- not 8, and no layer-pair double-charged");
}

/// Loads every layer but one along each edge of the branch: P prefers layer 0, C1 layer 3 and C2 layer 5.
inline void loadAllButPreferredLayers(const Design &d, RealUsage &ru) {
  // P: (0,0)-(5,0) horizontal -- overwhelmingly prefers layer 0.
  for (int x = 0; x < 5; ++x) {
    for (int l = 1; l < 6; ++l) {
      ru.h[d.grid.hIndex(x, 0, l)] += 1000;
    }
  }
  // C1: (5,0)-(5,5) vertical -- overwhelmingly prefers layer 3.
  for (int y = 0; y < 5; ++y) {
    for (int l = 0; l < 6; ++l) {
      if (l != 3) {
        ru.v[d.grid.vIndex(5, y, l)] += 1000;
      }
    }
  }
  // C2: (5,0)-(10,0) horizontal -- overwhelmingly prefers layer 5.
  for (int x = 5; x < 10; ++x) {
    for (int l = 0; l < 5; ++l) {
      ru.h[d.grid.hIndex(x, 0, l)] += 1000;
    }
  }
}

/// Each edge of the branch keeps its own cheapest layer: P 0, C1 3, C2 5.
inline void checkBranchEdgeLayers(const NetTree &t, const std::vector<int> &edgeLayer) {
  // Identify each edge by its own endpoints, not index order, since
  // buildNetTree's own internal ordering is an implementation detail
  // this test shouldn't depend on.
  int pLayer = -1, c1Layer = -1, c2Layer = -1;
  for (size_t i = 0; i < t.edges.size(); ++i) {
    const auto &e = t.edges[i];
    Point a = t.nodes[e.a], b = t.nodes[e.b];
    if ((a.x == 0 && a.y == 0) || (b.x == 0 && b.y == 0)) {
      pLayer = edgeLayer[i];
    } else if ((a.x == 5 && a.y == 5) || (b.x == 5 && b.y == 5)) {
      c1Layer = edgeLayer[i];
    } else if ((a.x == 10 && a.y == 0) || (b.x == 10 && b.y == 0)) {
      c2Layer = edgeLayer[i];
    }
  }
  check(pLayer == 0, "P keeps its own overwhelmingly cheapest layer, 0");
  check(c1Layer == 3,
        "C1 keeps its own overwhelmingly cheapest layer, 3 -- not forced "
        "to match P, since even a shared stack is far cheaper than "
        "abandoning its own cheap layer");
  check(c2Layer == 5, "C2 keeps its own overwhelmingly cheapest layer, 5, for the same reason");
}

/// The index of the tree node at tile (x, y), -1 without one.
inline int nodeAt(const NetTree &t, int x, int y) {
  for (size_t i = 0; i < t.nodes.size(); ++i) {
    if (t.nodes[i].x == x && t.nodes[i].y == y) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

inline void testSharedViaStackReplacesOvercountedPairwiseChains() {
  Design d = parse("fr7route_selftest_branch.gr", kThreeWayBranchGr);
  RealLayerPlan lp(d.grid);
  RealUsage ru(d.grid);
  RealViaUsage rvu(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);
  check(viaCap.size() == 5, "5 layer-pairs among 6 layers (sanity)");
  for (int cap : viaCap) {
    check(cap == 10, "derived via capacity is 10 per layer-pair (sanity)");
  }

  loadAllButPreferredLayers(d, ru);
  NetTree t;
  check(buildNetTree({{0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 5, 0}, {5, 0, 0, 10, 0, 0}}, t), // P, C1, C2
        "tree reconstruction succeeded (sanity)");
  check(t.nodes.size() == 4 && t.edges.size() == 3,
        "4 nodes, 3 edges meeting at one real branch point (sanity)");

  std::vector<int> edgeLayer;
  int rootLayer = 0;
  std::vector<std::pair<int, int>> nodeStackRange;
  check(layerAssignDP({d.grid, ru, rvu, viaCap, lp, /*width=*/1, t}, {edgeLayer, rootLayer,
                       nodeStackRange}),
        "the DP produced a result");

  checkBranchEdgeLayers(t, edgeLayer);

  const int branchNode = nodeAt(t, 5, 0);
  check(branchNode >= 0, "found the branch point (5,0) (sanity)");
  if (branchNode < 0) {
    return; // Part 215 (review F5): indexing with -1 below would be undefined; the check above has failed already
  }
  testSharedViaStackReplacesOvercountedPairwiseChainsTail(d, ru, rvu, t, edgeLayer, nodeStackRange, branchNode);
}

// Tree reconstruction correctly splits a mid-span MSMV-style attachment
// -- the same fixture shape as fr5route's own decisive via-stitching
// regression test, now at the tree-reconstruction level.
inline void testTreeReconstructionSplitsAMidSpanAttachment() {
  std::vector<Seg> segs = {
      {0, 5, 0, 10, 5, 0}, // an already-committed leg, x=0..10 at y=5
      {5, 5, 0, 5, 8, 0},  // a new leg attaching mid-span at (5,5)
  };
  NetTree t;
  check(buildNetTree(segs, t), "tree reconstruction succeeded");
  check(t.nodes.size() == 4,
        "4 nodes: (0,5), (5,5) [the split point], (10,5), (5,8)");
  check(t.edges.size() == 3,
        "the long leg was split into 2 edges at the attachment point, "
        "plus the attaching leg itself -- 3 total, not the original 2 "
        "raw segments");
}

// Tree validity on a real 4-way branch point (a "plus" shape, no
// mid-span splitting needed since every leg's own endpoint already
// coincides with the hub) -- edges == nodes-1, connected, no cycle, the
// same convention every prior generation's own tests already use.
inline void testTreeReconstructionIsAlwaysAValidTree() {
  std::vector<Seg> segs = {
      {0, 3, 0, 2, 3, 0}, // A - hub
      {2, 3, 0, 4, 3, 0}, // hub - B
      {2, 0, 0, 2, 3, 0}, // D - hub
      {2, 3, 0, 2, 6, 0}, // hub - C
  };
  NetTree t;
  check(buildNetTree(segs, t), "tree reconstruction succeeded");
  check(t.edges.size() == t.nodes.size() - 1,
        "edge count is exactly one less than node count on a real "
        "4-way branch point");

  const TreeCheck tree = checkTree(t.nodes.size(), t.edges, [](const NetTree::Edge &e) { return std::make_pair(e.a, e.b); });
  check(!tree.cycle, "no cycle in the reconstructed tree");
  check(tree.connected, "every node is in one connected component");
}

/// Whether a segment of the net ends at tile (x, y) on layer l.
inline bool netTouches(const RoutedNet &rn, int x, int y, int l) {
  for (const Seg &s : rn.segs) {
    if ((s.x1 == x && s.y1 == y && s.l1 == l) || (s.x2 == x && s.y2 == y && s.l2 == l)) {
      return true;
    }
  }
  return false;
}

// Pin access remains correctly enforced through the new DP-based
// pipeline, and its own via is now charged into RealViaUsage --
// previously (fr5route) entirely free. Reuses fr5route's own decisive
// pin-layer-mismatch fixture.
inline void testPinAccessViaIsChargedIntoRealViaUsage() {
  Design d = parse("fr6route_selftest_pinlayer.gr", kPinLayerMismatchGr);
  RunReport rep = route(d, {30, 5, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  check(rep.nets.size() == 1, "netPin produced a route");

  RealLayerPlan lp(d.grid);
  RealUsage ru(d.grid);
  RealViaUsage rvu(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);
  RoutedNet &rn = rep.nets[0];
  dropDegenerateSegs(rn);
  NetTree t;
  check(buildNetTree(rn.segs, t), "tree reconstruction succeeded");
  std::vector<int> edgeLayer;
  int rootLayer = 0;
  std::vector<std::pair<int, int>> nodeStackRange;
  check(layerAssignDP({d.grid, ru, rvu, viaCap, lp, rn.net->minWidth, t}, {edgeLayer, rootLayer,
                       nodeStackRange}),
        "the DP produced a result");
  commitNetTree({d.grid, ru, rvu}, rn.net->minWidth, t, {edgeLayer, nodeStackRange}, rn);

  const long long viaUsageBefore = std::accumulate(rvu.usage.begin(), rvu.usage.end(), 0LL);
  stitchPinAccessForNetChargingVias(d.grid, rvu, rn);
  const long long viaUsageAfter = std::accumulate(rvu.usage.begin(), rvu.usage.end(), 0LL);
  check(viaUsageAfter > viaUsageBefore,
        "the pin-access stitch actually charged new via usage -- "
        "entirely uncharged in fr5route");

  check(netTouches(rn, 0, 0, 0), "pin A's own declared layer is still reached");
  check(netTouches(rn, 3, 0, 2), "pin B's own declared layer is still reached");
}

/// fr5route's own assignment, replayed: each segment on its cheapest layer by itself, then the vias stitched.
inline void assignIndependently(const Design &d, std::vector<RoutedNet> &nets) {
  RealLayerPlan lp(d.grid);
  RealUsage ru(d.grid);
  for (RoutedNet &rn : nets) {
    dropDegenerateSegs(rn);
    for (Seg &s : rn.segs) {
      assignSegmentLayer(d.grid, ru, lp, rn.net->minWidth, s);
    }
    stitchViasForNet(rn);
    stitchPinAccessForNet(rn);
  }
}

// NV2ROUTE_VIA_AWARE=0 must reproduce fr5route's exact independent-
// greedy-plus-stitching behavior, segment for segment -- the same
// "toggle reproduces the parent" pattern every mechanism in this
// project uses.
inline void testViaAwareOffReproducesFr5routesExactBehavior() {
  Design dOff = parse("fr6route_selftest_viaoff.gr", kTwoLayerBidirGr);
  setenv("NV2ROUTE_VIA_AWARE", "0", 1);
  RunReport repOff = route(dOff, {30, 5, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  negotiateViaAssignment(dOff.grid, repOff.nets);
  unsetenv("NV2ROUTE_VIA_AWARE");

  Design dRef = parse("fr6route_selftest_viaoff_ref.gr", kTwoLayerBidirGr);
  RunReport repRef = route(dRef, {30, 5, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  assignIndependently(dRef, repRef.nets);

  check(repOff.nets.size() == repRef.nets.size(), "same net count (sanity)");
  for (size_t i = 0; i < repOff.nets.size(); ++i) {
    check(repOff.nets[i].segs.size() == repRef.nets[i].segs.size(),
          "NV2ROUTE_VIA_AWARE=0 produces the same segment count as fr5route's "
          "own independent-greedy pipeline, replayed manually here");
    for (size_t j = 0; j < repOff.nets[i].segs.size() && j < repRef.nets[i].segs.size(); ++j) {
      check(sameSeg(repOff.nets[i].segs[j], repRef.nets[i].segs[j]),
            "segment " + std::to_string(j) + " of net " + std::to_string(i) +
                " matches fr5route's own output exactly, field for field");
    }
  }
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: decisive tests for the negotiation loop
// itself -- charge-log exactness, the LIFO-relaxable historyVia term, the
// negotiation loop actually fixing something a single pass structurally
// cannot, and the supervised accept/revert primitives it's built from.
// ---------------------------------------------------------------------------

/// Whether the real wire and via usage is zero everywhere.
inline bool noUsage(const RealUsage &ru, const RealViaUsage &rvu) {
  auto zero = [](const std::vector<int32_t> &v) {
    return std::all_of(v.begin(), v.end(), [](int32_t u) { return u == 0; });
  };
  return zero(ru.h) && zero(ru.v) && zero(rvu.usage);
}

/// Commits a copy of the net with the layers chosen, its pin access stitched, every charge logged in `charge`.
inline RoutedNet commitWithPinAccess(const RealCharges &to, const NetTree &t, const TreeLayers &chosen, const RoutedNet &rn,
                                     NetCharge &charge) {
  RoutedNet out = rn;
  commitNetTree(to, rn.net->minWidth, t, chosen, out, &charge);
  stitchPinAccessForNetChargingVias(to.g, to.rvu, out, &charge);
  return out;
}

/// The same segments on the redo, one by one.
inline void checkSameSegments(const RoutedNet &rnA, const RoutedNet &rnB) {
  check(rnA.segs.size() == rnB.segs.size(), "same segment count on redo (sanity)");
  for (size_t j = 0; j < rnA.segs.size() && j < rnB.segs.size(); ++j) {
    check(sameSeg(rnA.segs[j], rnB.segs[j]), "segment " + std::to_string(j) + " identical on redo");
  }
}

/// Undoing the logged charge clears all real usage.
inline void checkUndoClearsUsage(RealUsage &ru, RealViaUsage &rvu, const NetCharge &chargeA) {
  undoCharge(ru, rvu, chargeA);
  check(noUsage(ru, rvu),
        "undoing the logged charge returns ru/rvu exactly to their pre-commit "
        "all-zero state -- every increment commitNetTree and "
        "stitchPinAccessForNetChargingVias made was logged");
}

// The risk this file's own header discloses up front: more moving parts
// than any prior generation means more places for a subtle bug to hide,
// and a missed charge-log site (in particular pin-access stitching, logged
// outside commitNetTree proper) would silently corrupt every round after
// the first. Decisive, exact check: commit a net, undo via its own logged
// charge, recommit with unchanged inputs -- ru/rvu must return to their
// pre-commit all-zero state after the undo, and to byte-identical usage
// after the redo, or some increment somewhere was never logged.
inline void testChargeLogRoundTripIsExact() {
  Design d = parse("nv1route_selftest_chargelog.gr", kPinLayerMismatchGr);
  RunReport rep = route(d, {30, 5, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  check(rep.nets.size() == 1, "netPin produced a route (sanity)");
  RoutedNet rn = rep.nets[0];
  dropDegenerateSegs(rn);

  RealLayerPlan lp(d.grid);
  RealUsage ru(d.grid);
  RealViaUsage rvu(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);

  NetTree t;
  check(buildNetTree(rn.segs, t), "tree reconstruction succeeded (sanity)");
  std::vector<int> edgeLayer;
  int rootLayer = 0;
  std::vector<std::pair<int, int>> nodeStackRange;
  check(layerAssignDP({d.grid, ru, rvu, viaCap, lp, rn.net->minWidth, t}, {edgeLayer, rootLayer,
                       nodeStackRange}),
        "the DP produced a result (sanity)");

  NetCharge chargeA, chargeB;
  const RoutedNet rnA = commitWithPinAccess({d.grid, ru, rvu}, t, {edgeLayer, nodeStackRange}, rn, chargeA);
  check(!chargeA.rvuIdx.empty(),
        "pin-access stitching logged at least one via charge (sanity -- this "
        "fixture is engineered, same as testPinAccessViaIsChargedIntoRealViaUsage, "
        "to need one)");

  std::vector<int32_t> ruHAfter = ru.h, ruVAfter = ru.v, rvuAfter = rvu.usage;

  checkUndoClearsUsage(ru, rvu, chargeA);

  const RoutedNet rnB = commitWithPinAccess({d.grid, ru, rvu}, t, {edgeLayer, nodeStackRange}, rn, chargeB);
  check(ru.h == ruHAfter && ru.v == ruVAfter && rvu.usage == rvuAfter,
        "redoing the identical commit with unchanged inputs reproduces "
        "byte-identical ru/rvu usage -- no charge site was missed");
  checkSameSegments(rnA, rnB);
}

// A two-layer, single-via-layer-pair fixture, capacity 1: five structurally
// identical branch nets (parent leg overwhelmingly prefers layer 0, child
// leg overwhelmingly prefers layer 1 -- same convention as kModerateViaGr/
// testViaCapacityIsChargedAndInfluencesLaterDecisions) contend for one via
// site. Each net's own wire cost is isolated via a fresh RealUsage per net
// (that same established convention) -- the only resource genuinely shared
// across all "5 nets" here is RealViaUsage and this file's own new
// historyVia term, exactly isolating the one new mechanism under test.
// Hand-derived exactly, via the DP's own real resolveNode mechanics (not a
// simplified abstraction): at the branch node, "mismatch" (child free to
// pick its own cheapest layer, 1, plus the via) costs spanCost+1; "match"
// (child forced to the parent's layer, 0, at its own 49-unit-preload
// penalty) costs exactly 50. resolveNode picks match iff spanCost+1>=50,
// i.e. spanCost>=49 (ties favor the first-evaluated candidate, (0,0)).
const char *kFiveWayViaContentionGr = R"(grid 4 4 2
vertical capacity 1 1
horizontal capacity 1 1
minimum width 1 1
minimum spacing 0 0
via spacing 10 10
0 0 10 10
num net 1
netDummy 0 2 1
0 0 1
10 10 1
0
)";

// The decisive test for this file's own core new claim: negotiation
// (history-driven reprocessing across rounds, using the real
// layerAssignDP and updateViaHistory production functions) reduces via
// overflow that a single pass -- fr7route's own one-shot assignLayers, or
// equivalently this file's own round 0 alone -- has no way to fix,
// regardless of net processing order.
// testNegotiationReducesViaOverflowASinglePassCannotFixTail, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void testNegotiationReducesViaOverflowASinglePassCannotFixTailPart1(T0 &d, T1 &viaCap, T2 &viaIdx, T3 &rvu, T4 &vp, T5 &runOne) {
  for (int i = 0; i < 5; ++i) {
    bool mismatched = runOne();
    check(mismatched, "round 0, net " + std::to_string(i + 1) +
                           " mismatches: spanCost stays well under the 49-unit "
                           "match threshold for every one of the 5 nets");
    if (mismatched) {
      rvu.usage[viaIdx] += 1;
    }
  }
  check(rvu.usage[viaIdx] == 5, "round 0 settles at usage 5 against capacity 1 (sanity)");

  updateViaHistory(d.grid, vp, rvu, viaCap, {/*histStep=*/0.0, HistMode::kMultiplicative,
                    /*histFactor=*/3.0, /*streakThreshold=*/1, /*scaleByOverflow=*/true,
                    /*relaxEnabled=*/true, 1.0, 0.0});
  check(std::abs(vp.hist[viaIdx] - 11.0) < 1e-9,
        "historyVia grows to exactly 1*(1+(3-1)*5)=11 after round 0's boundary "
        "update (usage/cap ratio 5.0, multiplicative factor 3.0) -- the real "
        "production updateViaHistory function, not a stand-in");
}

// testNegotiationReducesViaOverflowASinglePassCannotFixTail, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void testNegotiationReducesViaOverflowASinglePassCannotFixTailPart2(T0 &d, T1 &viaCap, T2 &viaIdx, T3 &rvu, T4 &vp, T5 &runOne, T6 &flips) {
  for (int i = 0; i < 5; ++i) {
    rvu.usage[viaIdx] -= 1; // undo this net's own prior mismatch charge
    bool mismatched = runOne();
    if (mismatched) {
      rvu.usage[viaIdx] += 1;
    } else {
      ++flips;
    }
  }
  check(flips == 1, "exactly one net flips to match in round 1");
  check(rvu.usage[viaIdx] == 4,
        "round 1 reduces via usage from 5 to 4 (overflow 4 to 3) -- something no "
        "single pass, at any net order, could ever produce");

  updateViaHistory(d.grid, vp, rvu, viaCap, {0.0, HistMode::kMultiplicative, 3.0, 1, true, true,
                    1.0, 0.0});
  check(std::abs(vp.hist[viaIdx] - 99.0) < 1e-9,
        "historyVia grows to exactly 11*(1+(3-1)*4)=99 after round 1's boundary "
        "update");
}

// testNegotiationReducesViaOverflowASinglePassCannotFixTail, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void testNegotiationReducesViaOverflowASinglePassCannotFixTailPart3(T0 &viaIdx, T1 &rvu, T2 &runOne, T3 &flips2) {
  for (int i = 0; i < 4; ++i) {
    rvu.usage[viaIdx] -= 1;
    bool mismatched = runOne();
    if (mismatched) {
      rvu.usage[viaIdx] += 1;
    } else {
      ++flips2;
    }
  }
  check(flips2 == 4, "all 4 remaining nets flip to match in round 2");
  check(rvu.usage[viaIdx] == 0,
        "via usage reaches exactly 0 -- zero overflow at this site -- two "
        "negotiation rounds after a single pass left it permanently 4 over "
        "capacity");
}

// testNegotiationReducesViaOverflowASinglePassCannotFixTail: what follows the guard of testNegotiationReducesViaOverflowASinglePassCannotFix.
template <class T0, class T1, class T2, class T3, class T4> void testNegotiationReducesViaOverflowASinglePassCannotFixTail(T0 &d, T1 &lp, T2 &viaCap, T3 &t, T4 &branchNode) {
  size_t viaIdx = viaIndex(d.grid, 1, 0, 0);
  RealViaUsage rvu(d.grid);
  ViaPrices vp(d.grid);
  auto freshRu = [&]() {
    RealUsage ru(d.grid);
    ru.h[d.grid.hIndex(0, 0, 1)] += 49; // parent leg's one tile, its wrong layer
    ru.v[d.grid.vIndex(1, 0, 0)] += 49; // child leg's one tile, its wrong layer
    return ru;
  };
  auto runOne = [&]() -> bool {
    RealUsage ru = freshRu();
    std::vector<int> edgeLayer;
    int rootLayer = 0;
    std::vector<std::pair<int, int>> nodeStackRange;
    check(layerAssignDP({d.grid, ru, rvu, viaCap, lp, /*width=*/1, t, /*viaWeight=*/1.0, &vp.hist}, {edgeLayer, rootLayer,
                         nodeStackRange}),
          "the DP produced a result");
    return nodeStackRange[branchNode].first < nodeStackRange[branchNode].second;
  };
  testNegotiationReducesViaOverflowASinglePassCannotFixTailPart1(d, viaCap, viaIdx, rvu, vp, runOne);
  int flips = 0;
  testNegotiationReducesViaOverflowASinglePassCannotFixTailPart2(d, viaCap, viaIdx, rvu, vp, runOne, flips);
  int flips2 = 0;
  testNegotiationReducesViaOverflowASinglePassCannotFixTailPart3(viaIdx, rvu, runOne, flips2);
}

inline void testNegotiationReducesViaOverflowASinglePassCannotFix() {
  Design d = parse("nv1route_selftest_contention.gr", kFiveWayViaContentionGr);
  RealLayerPlan lp(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);
  check(viaCap.size() == 1 && viaCap[0] == 1, "derived via capacity is exactly 1 (sanity)");

  std::vector<Seg> segs = {{0, 0, 0, 1, 0, 0}, {1, 0, 0, 1, 1, 0}};
  NetTree t;
  check(buildNetTree(segs, t), "tree reconstruction succeeded (sanity)");
  int branchNode = -1;
  for (size_t i = 0; i < t.nodes.size(); ++i) {
    if (t.nodes[i].x == 1 && t.nodes[i].y == 0) {
      branchNode = static_cast<int>(i);
    }
  }
  check(branchNode >= 0, "found the branch node (1,0) (sanity)");
  if (branchNode < 0) {
    return; // Part 215 (review F5): nodeStackRange[-1] below would be undefined; the check above has failed
  }
  testNegotiationReducesViaOverflowASinglePassCannotFixTail(d, lp, viaCap, t, branchNode);
}

// Direct ports of this file's own 2D-stage relaxation tests
// (testDisablingRelaxReproducesPermanentBehavior,
// testRelaxationUndoesExactlyOneStepPerCleanRound), applied to
// updateViaHistory/ViaPrices instead of updateHistory/Prices -- same
// mechanism, new domain, so the same decisive tests apply verbatim.
inline void testViaHistoryRelaxDisabledReproducesPermanentBehavior() {
  Design d = parse("nv1route_selftest_viahist_permanent.gr", kModerateViaGr);
  ViaPrices vp(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);
  size_t idx = viaIndex(d.grid, 0, 0, 0);

  RealViaUsage over(d.grid);
  over.usage[idx] = 100; // comfortably over capacity 3
  updateViaHistory(d.grid, vp, over, viaCap, {1.0, HistMode::kAdditive, 1.0, 1, false,
                    /*relaxEnabled=*/false});
  double afterOver = vp.hist[idx];
  check(afterOver > 1.0, "historyVia grew while the site was over capacity");

  RealViaUsage under(d.grid);
  under.usage[idx] = 0; // now comfortably clear
  updateViaHistory(d.grid, vp, under, viaCap, {1.0, HistMode::kAdditive, 1.0, 1, false,
                    /*relaxEnabled=*/false});
  check(vp.hist[idx] == afterOver,
        "with NV2ROUTE_HIST_RELAX=0, historyVia never decreases even after "
        "usage drops back under capacity -- reproduces iroute's exact "
        "permanent behavior, the fallback this mechanism can always be "
        "switched off back to, same as the 2D stage's own history term");
}

inline void testViaHistoryRelaxationUndoesExactlyOneStepPerCleanRound() {
  Design d = parse("nv1route_selftest_viahist_relax.gr", kModerateViaGr);
  ViaPrices vp(d.grid);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid);
  size_t idx = viaIndex(d.grid, 0, 0, 0);

  RealViaUsage over(d.grid);
  over.usage[idx] = 100;
  updateViaHistory(d.grid, vp, over, viaCap, {0.05, HistMode::kAdditive, 1.0});
  check(std::abs(vp.hist[idx] - 1.05) < 1e-9,
        "one dirty round with step=0.05 grows historyVia to exactly 1.05");

  RealViaUsage under(d.grid);
  under.usage[idx] = 0;
  updateViaHistory(d.grid, vp, under, viaCap, {0.05, HistMode::kAdditive, 1.0});
  check(std::abs(vp.hist[idx] - 1.0) < 1e-9,
        "one clean round pops and undoes that exact 0.05 step -- historyVia "
        "is back to the 1.0 no-op baseline, not just 'lower than before', "
        "proving the LIFO stack genuinely drives this, not just growth being "
        "disabled");
}

// Tests the exact primitives the negotiation loop's own accept/revert step
// (negotiateViaAssignment's own inline logic) is built from --
// localOverflow, undoCharge, applyCharge -- with fully hand-computed
// numbers, independent of the DP: a net's old charge sits at a resource
// already 2 over capacity (cap 3, usage 5); its candidate new charge would
// move it to a *different* resource sitting 5 over (cap 2, usage 7).
// localOverflow must detect the new charge is strictly worse over the
// union of both resources, and after undo(new)+apply(old) -- exactly what
// negotiateViaAssignment's own revert branch does -- both resources must
// be back to their exact pre-attempt usage.
inline void testSupervisedRevertPrimitivesDetectAndUndoAWorseningMove() {
  Design d = parse("nv1route_selftest_revert.gr", kModerateViaGr);
  std::vector<int> viaCap = viaCapacityPerLayerPair(d.grid); // [3]
  RealUsage ru(d.grid);
  RealViaUsage rvu(d.grid);

  size_t oldIdx = viaIndex(d.grid, 0, 0, 0);
  size_t newIdx = viaIndex(d.grid, 1, 0, 0);
  rvu.usage[oldIdx] = 5; // 2 over capacity 3
  rvu.usage[newIdx] = 7; // 4 over capacity 3 (before this net's own +1 below)

  NetCharge oldCharge;
  oldCharge.rvuIdx = {static_cast<uint32_t>(oldIdx)}; // this net's own current contribution: 1 of the 5 at oldIdx
  NetCharge newCharge;
  newCharge.rvuIdx = {static_cast<uint32_t>(newIdx)}; // the candidate: 1 more at newIdx, now 8 total there

  long long localBefore = localOverflow(d.grid, ru, rvu, viaCap, oldCharge, oldCharge);
  check(localBefore == 2, "before: only oldIdx is in the union (old,old) -- 5-3=2 over (sanity)");

  // Mirror negotiateViaAssignment's own sequence exactly: undo old, then
  // apply new (standing in for the DP's own commit, since this test is
  // about the revert primitives, not the DP's decision).
  undoCharge(ru, rvu, oldCharge);
  check(rvu.usage[oldIdx] == 4, "undoing the old charge removes exactly this net's own 1 (sanity)");
  applyCharge(ru, rvu, newCharge);
  check(rvu.usage[newIdx] == 8, "applying the new charge adds exactly this net's own 1 (sanity)");

  long long localAfter = localOverflow(d.grid, ru, rvu, viaCap, oldCharge, newCharge);
  check(localAfter == (4 - 3) + (8 - 3), "after: union of (old,new) = {oldIdx,newIdx} -- 1+5=6 over");
  check(localAfter > localBefore,
        "localOverflow correctly detects the candidate move is strictly "
        "worse (6 > 2) -- this is exactly the condition negotiateViaAssignment "
        "reverts on");

  // The revert itself: undo new, reapply old -- negotiateViaAssignment's
  // own rejection branch, verbatim.
  undoCharge(ru, rvu, newCharge);
  applyCharge(ru, rvu, oldCharge);
  check(rvu.usage[oldIdx] == 5 && rvu.usage[newIdx] == 7,
        "after undo(new)+apply(old), both resources are back to their exact "
        "pre-attempt usage -- the revert is byte-for-byte, not approximate");
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: decisive tests for historyWire.
// ---------------------------------------------------------------------------

// A two-layer, single straight edge, no via/branch at all -- cleanly
// isolates wire history from via history entirely. `minimum spacing 0 10`
// gives layer 0 amount=1, layer 1 amount=11: a large, fixed gap so layer 1
// (never used, never overflowed, its own historyWire never grows) stays a
// constant 11/3 alternative throughout, exactly mirroring why the via test
// needed a similarly dominant, fixed gap.
const char *kWireContentionGr = R"(grid 4 4 2
vertical capacity 3 3
horizontal capacity 3 3
minimum width 1 1
minimum spacing 0 10
via spacing 10 10
0 0 10 10
num net 1
netDummy 0 2 1
0 0 1
10 10 1
0
)";

/// The state of the wire-contention tests: one straight edge assigned again and again under the wire history.
struct WireContention {
  const Design &d;          ///< the design (d)
  RealLayerPlan lp;         ///< the layer plan (lp)
  RealViaUsage rvu;         ///< the via usage (rvu): unused, no via in this fixture
  std::vector<int> viaCap;  ///< the via capacity: unused
  RealUsage ru;             ///< the wire usage (ru)
  WirePrices wireHist;      ///< the wire history
  NetTree t;                ///< the net's tree (t)
  /// The contention state of a design, nothing used yet.
  explicit WireContention(const Design &design)
      : d(design), lp(d.grid), rvu(d.grid), viaCap(viaCapacityPerLayerPair(d.grid)), ru(d.grid), wireHist(d.grid) {}

  /// Assigns the edge once: true if the DP chose layer 0 (the cheap, contended layer).
  bool picksLayer0() {
    std::vector<int> edgeLayer;
    int rootLayer = 0;
    std::vector<std::pair<int, int>> nodeStackRange;
    check(layerAssignDP({d.grid, ru, rvu, viaCap, lp, /*width=*/1, t, /*viaWeight=*/1.0, /*historyVia=*/nullptr,
                         &wireHist.histH, &wireHist.histV}, {edgeLayer, rootLayer, nodeStackRange}),
          "the DP produced a result");
    return edgeLayer[0] == 0;
  }

  /// Round 1: every net gives up its layer-0 charge and picks again; the number that flip to layer 1.
  int flipsInRound1(size_t idx0) {
    int flips = 0;
    for (int i = 0; i < 5; ++i) {
      ru.h[idx0] -= 1; // undo this net's own prior layer-0 charge
      const bool stays = picksLayer0();
      ru.h[idx0] += stays;
      flips += !stays;
    }
    return flips;
  }
};

// The decisive test for this file's own core new claim: historyWire
// (history-driven reprocessing across rounds, using the real layerAssignDP
// and updateWireHistory production functions) fixes real per-layer wire
// overflow that a single pass -- nv1route's own one-shot round 0 -- has no
// way to fix, regardless of net processing order. Direct counterpart to
// nv1route's own testNegotiationReducesViaOverflowASinglePassCannotFix,
// same structure, wire domain instead of via.
inline void testWireHistoryFixesRealOverflowASinglePassCannotFix() {
  Design d = parse("nv2route_selftest_contention.gr", kWireContentionGr);
  WireContention w(d);
  check(buildNetTree({{0, 0, 0, 1, 0, 0}}, w.t), "tree reconstruction succeeded (sanity)");
  check(w.t.edges.size() == 1, "a single straight edge, no branch/via (sanity)");

  size_t idx0 = d.grid.hIndex(0, 0, 0); // layer 0's tile-edge
  size_t idx1 = d.grid.hIndex(0, 0, 1); // layer 1's tile-edge (never used)

  // Round 0: every net picks layer 0 regardless of order -- ratio stays
  // under layer 1's fixed 11/3≈3.667 even at usage=4 ((4+1)/3=1.667).
  for (int i = 0; i < 5; ++i) {
    bool pickedLayer0 = w.picksLayer0();
    check(pickedLayer0, "round 0, net " + std::to_string(i + 1) +
                             " picks layer 0: ratio stays well under layer 1's fixed 11/3 "
                             "for every one of the 5 nets");
    if (pickedLayer0) {
      w.ru.h[idx0] += 1;
    }
  }
  check(w.ru.h[idx0] == 5, "round 0 settles at usage 5 against capacity 3 (sanity)");
  check(w.ru.h[idx1] == 0, "layer 1 never used in round 0 (sanity)");

  updateWireHistory(d.grid, w.wireHist, w.ru, {/*histStep=*/0.0, HistMode::kMultiplicative,
                     /*histFactor=*/3.0, /*streakThreshold=*/1, /*scaleByOverflow=*/true,
                     /*relaxEnabled=*/true, 1.0, 0.0});
  check(std::abs(w.wireHist.histH[idx0] - 13.0 / 3.0) < 1e-9,
        "historyWireH grows to exactly 1*(1+(3-1)*(5/3))=13/3 after round 0's "
        "boundary update (usage/cap ratio 5/3, multiplicative factor 3.0) -- "
        "the real production updateWireHistory function, not a stand-in");
  check(w.wireHist.histH[idx1] == 1.0, "layer 1's own historyWireH never grew (sanity)");

  // Round 1: reprocess all 5 (all still touch the now-overflowed edge),
  // historyWireH held at 13/3 for the whole round. Hand-derived: nets 1-3
  // flip to layer 1 (hist-scaled ratio 65/9, 52/9, 13/3 all exceed 11/3);
  // nets 4-5 stay on layer 0 (26/9 < 11/3). This is the decisive claim:
  // round 0 (any order) could never produce this, since round 0's own
  // ratio never came close to 11/3.
  const int flips = w.flipsInRound1(idx0);
  check(flips == 3, "exactly 3 of the 5 nets flip to layer 1 in round 1");
  check(w.ru.h[idx0] == 2,
        "round 1 reduces layer 0's usage from 5 to 2 -- zero overflow (capacity 3) -- "
        "something no single pass, at any net order, could ever produce");
}

// Direct ports of nv1route's own two decisive via-history relaxation
// tests, applied to updateWireHistory/WirePrices instead of
// updateViaHistory/ViaPrices -- same mechanism, new domain.
inline void testWireHistoryRelaxDisabledReproducesPermanentBehavior() {
  Design d = parse("nv2route_selftest_wirehist_permanent.gr", kModerateViaGr);
  WirePrices wp(d.grid);
  size_t idx = d.grid.hIndex(0, 0, 0);

  RealUsage over(d.grid);
  over.h[idx] = 100; // comfortably over whatever capacity is declared there
  updateWireHistory(d.grid, wp, over, {1.0, HistMode::kAdditive, 1.0, 1, false,
                     /*relaxEnabled=*/false});
  double afterOver = wp.histH[idx];
  check(afterOver > 1.0, "historyWireH grew while the edge was over capacity");

  RealUsage under(d.grid);
  under.h[idx] = 0; // now comfortably clear
  updateWireHistory(d.grid, wp, under, {1.0, HistMode::kAdditive, 1.0, 1, false,
                     /*relaxEnabled=*/false});
  check(wp.histH[idx] == afterOver,
        "with NV2ROUTE_WIRE_HIST_RELAX=0, historyWireH never decreases even "
        "after usage drops back under capacity -- reproduces iroute's exact "
        "permanent behavior, the fallback this mechanism can always be "
        "switched off back to, same as historyVia's own relax test");
}

inline void testWireHistoryRelaxationUndoesExactlyOneStepPerCleanRound() {
  Design d = parse("nv2route_selftest_wirehist_relax.gr", kModerateViaGr);
  WirePrices wp(d.grid);
  size_t idx = d.grid.hIndex(0, 0, 0);

  RealUsage over(d.grid);
  over.h[idx] = 100;
  updateWireHistory(d.grid, wp, over, {0.05, HistMode::kAdditive, 1.0});
  check(std::abs(wp.histH[idx] - 1.05) < 1e-9,
        "one dirty round with step=0.05 grows historyWireH to exactly 1.05");

  RealUsage under(d.grid);
  under.h[idx] = 0;
  updateWireHistory(d.grid, wp, under, {0.05, HistMode::kAdditive, 1.0});
  check(std::abs(wp.histH[idx] - 1.0) < 1e-9,
        "one clean round pops and undoes that exact 0.05 step -- historyWireH "
        "is back to the 1.0 no-op baseline, proving the LIFO stack genuinely "
        "drives this, not just growth being disabled");
}

// NV2ROUTE_WIRE_AWARE=0 must reproduce nv1route's exact output, segment for
// segment -- the regression-continuity test every generation in this
// lineage carries, this file's own version for the new mechanism.
// 5 real, independent 2-pin nets, each with the identical pair of pins --
// each net's own 2D route (a straight, deterministic, no-maze-search leg,
// route()'s own simplest case) lands on the exact same single horizontal
// tile-edge, reproducing kWireContentionGr's own hand-derived scenario
// through the REAL end-to-end pipeline (route() -> negotiateViaAssignment())
// instead of hand-rolled layerAssignDP calls. 2D-collapsed capacity here is
// 4+2=6 against 5 nets' demand, so the 2D stage itself sees no overflow at
// all -- this is purely a real-per-layer distribution problem, exactly the
// gap this generation exists to close. Capacities are deliberately more
// modest than kWireContentionGr's own (which relied on layer 1 never
// actually being committed to -- fine for a hand-rolled DP-only test, but
// a real commit charges layer 1's own declared capacity too, so this
// fixture keeps layer 1 physically able to hold one real net's worth of
// traffic without a separate, larger overflow appearing there instead).
const char *kFiveNetWireContentionGr = R"(grid 4 4 2
vertical capacity 3 3
horizontal capacity 4 2
minimum width 1 1
minimum spacing 0 2
via spacing 10 10
0 0 10 10
num net 5
net0 0 2 1
0 0 1
10 0 1
net1 1 2 1
0 0 1
10 0 1
net2 2 2 1
0 0 1
10 0 1
net3 3 2 1
0 0 1
10 0 1
net4 4 2 1
0 0 1
10 0 1
0
)";

/// The layers of a net's wire legs, in order.
inline std::vector<int> wireLegLayers(const std::vector<RoutedNet> &nets) {
  std::vector<int> out;
  for (const RoutedNet &rn : nets) {
    for (const Seg &s : rn.segs) {
      if (s.l1 == s.l2 && (s.x1 != s.x2 || s.y1 != s.y2)) {
        out.push_back(s.l1);
      }
    }
  }
  return out;
}

// NV2ROUTE_WIRE_AWARE=0 must reproduce nv1route's own structural
// limitation exactly (no memory of wire congestion, so every net keeps
// picking the same layer forever) -- and, on the same real fixture with
// wire-awareness on and a fast-growing history, at least one net's real
// layer choice must differ, proving the flag genuinely changes the real
// end-to-end outcome rather than being an inert switch. (Round cap 1 for
// the "on" case: this fixture's own capacities are tight enough that a
// later round would relax the very history that caused the first round's
// flip and negotiate it back -- an real, honest dynamic, not a bug, but
// this test's own job is only to prove the mechanism is *not inert*, so it
// looks at the first round's own decisive effect rather than long-run
// convergence, which the real-benchmark run is what actually settles.)
inline void testWireAwareOffReproducesNv1routesLimitAndIsNotADeadFlag() {
  Design dOff = parse("nv2route_selftest_wireoff.gr", kFiveNetWireContentionGr);
  setenv("NV2ROUTE_WIRE_AWARE", "0", 1);
  RunReport repOff = route(dOff, {30, 5, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  negotiateViaAssignment(dOff.grid, repOff.nets);
  unsetenv("NV2ROUTE_WIRE_AWARE");
  for (int layer : wireLegLayers(repOff.nets)) {
    check(layer == 0, "with wire-awareness off, every net's wire leg stays on "
                      "layer 0 -- the same round-0 decision repeated forever, "
                      "nv1route's own exact structural limitation");
  }

  Design dOn = parse("nv2route_selftest_wireon.gr", kFiveNetWireContentionGr);
  RunReport repOn = route(dOn, {30, 5, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  HistKnobs fastWireGrowth{/*step=*/0.0, HistMode::kMultiplicative, /*factor=*/3.0,
                            /*streakThreshold=*/1,   /*scaleByOverflow=*/true,
                            /*relaxEnabled=*/true,   /*ratioExponent=*/1.0,
                            /*exponentEscalation=*/0.0};
  negotiateViaAssignment(dOn.grid, repOn.nets, {/*maxRounds=*/1, 20, 1.0, HistKnobs(),
                          fastWireGrowth});
  const std::vector<int> layersOn = wireLegLayers(repOn.nets);
  check(std::count(layersOn.begin(), layersOn.end(), 1) > 0,
        "the SAME fixture, wire-awareness on with a fast-growing history, "
        "moves at least one net's real wire leg to layer 1 after just one "
        "negotiation round -- the flag genuinely changes the real "
        "end-to-end outcome, not a dead switch");
}

/// The .gr text of the giant net and its blocker.
inline std::string giantNetGr() {
  std::string gr = "grid 4 2 1\n"
                    "vertical capacity 10\n"
                    "horizontal capacity 1\n"
                    "minimum width 1\n"
                    "minimum spacing 0\n"
                    "via spacing 0\n"
                    "0 0 1 1\n"
                    "num net 2\n";
  const int giantPins = 1006; // > kGiantNetPins (1000)
  gr += "giant 1 " + std::to_string(giantPins) + " 1\n";
  for (int i = 0; i < giantPins - 1; ++i) {
    gr += "0 0 1\n";
  }
  gr += "3 1 1\n";
  gr += "blocker 2 2 1\n";
  gr += "1 0 1\n";
  gr += "2 0 1\n";
  gr += "0\n";
  return gr;
}

// This file's own decisive claim: a giant net's fixed-corner initial
// commit (routeGiantNet always routes horizontal-then-vertical) can be
// stuck permanently contesting an edge that an alternate corner
// (vertical-then-horizontal) would avoid entirely -- and letting the
// giant net into the fast tier's own price-aware corner choice, not
// merely running more rounds, is what escapes it.
//
// Fixture: a 4x2x1 grid, horizontal capacity 1 (tight), vertical capacity
// 10 (generous, never the bottleneck). "giant" has 1006 raw pins --
// >kGiantNetPins, so `n.pins.size() > kGiantNetPins` is genuinely true,
// not just close -- but only two *unique* points after dedup: 1005
// duplicate pins at (0,0) and one real pin at (3,1), so the routed
// topology itself stays a single trivial two-point leg. routeGiantNet's
// own fixed corner for that leg is horizontal along y=0 from x=0 to 3,
// then vertical along x=3 from y=0 to 1 -- crossing edge (1,0)-(2,0).
// "blocker" is a plain two-pin net occupying exactly that same edge
// (pins at (1,0) and (2,0)), so with capacity 1, both nets sharing it is
// a real overflow of 1, permanently, unless something reroutes. The
// untested alternate corner (vertical along x=0 from y=0 to 1, then
// horizontal along y=1 from x=0 to 3) shares no edge with blocker at all.
inline void testGiantNetJoinsFastTierAndEscapesAPermanentlyCongestedCorner() {
  const std::string gr = giantNetGr();

  Design d = parse("nv3route_selftest_giant.gr", gr.c_str());
  check(d.nets[0].pins.size() > kGiantNetPins,
        "the fixture's giant net genuinely exceeds the giant-net pin threshold");

  setenv("NV3ROUTE_GIANT_FAST_TIER", "0", 1);
  RunReport frozen = route(d, {5, 0, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  unsetenv("NV3ROUTE_GIANT_FAST_TIER");
  check(frozen.bestOverflow == 1,
        "with the giant net excluded from the fast tier (NV3ROUTE_GIANT_FAST_TIER=0, "
        "reproducing nv2route's exact prior behavior), it stays frozen on "
        "routeGiantNet's own fixed corner forever, permanently contesting "
        "blocker's edge -- overflow never resolves");

  RunReport joined = route(d, {5, 0, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  check(joined.bestOverflow == 0,
        "with the giant net included in the fast tier (this file's own new "
        "default), it discovers the untested alternate corner under real "
        "price pressure and moves off blocker's edge entirely -- the flag "
        "genuinely changes the real end-to-end outcome, not a dead switch");
}
