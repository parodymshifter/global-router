// sroute_selftest.h -- sroute's self test: instances with known answers
// Part of sroute.cpp (Part 286: split so no file or function exceeds Teamscale's size limits); included once,
// from sroute.cpp, after its includes.

#pragma once

// ---------------------------------------------------------------------------
// Self test
// ---------------------------------------------------------------------------

namespace selftest {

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

int countVias(const std::vector<Seg> &segs) {
  int n = 0;
  for (const Seg &s : segs) {
    if (s.x1 == s.x2 && s.y1 == s.y2 && s.l1 != s.l2) {
      ++n;
    }
  }
  return n;
}

bool hasViaAt(const std::vector<Seg> &segs, int x, int y) {
  for (const Seg &s : segs) {
    if (s.x1 == x && s.y1 == y && s.x2 == x && s.y2 == y && s.l1 != s.l2) {
      return true;
    }
  }
  return false;
}

// Proves the actual point of stage 6: CLAUDE.md's "priority divides the
// price, so a critical net ignores congestion" is a real, running-code
// behavior here, not just a computed score (see netRichRisk-style tests
// elsewhere in this project for the established pattern this follows).
//
// netCrit and netNorm are identical 2-pin nets (same span, same width) --
// only their net.id differs, which is the sole input to the synthetic
// slack/detour-freedom pipeline. Their span (dx=6, dy=3) has 7 equally-short
// Manhattan candidates in this router's fast tier: two 2-leg L-shapes (one
// layer change each) and five 3-leg Z-shapes (two layer changes each, a
// fixed +1.0 cost the price term never touches). Two specific edges are
// congested: one used *only* by the direct L-shape's H-run (unique among
// all 7 candidates -- not shared by any Z-shape or the other L-shape), and
// one used *only* by the other L-shape's V-run, chosen by inspecting which
// of jogPositions' {1,3,4}x{1,2} candidates reach past them. Confirmed
// directly (not assumed) that this leaves the Z-shapes as the only
// candidates immune to both congested edges, and that the router's own
// tie-break puts the direct L-shape first at baseline.
//
// With this arrangement, a net's own local price sensitivity to that
// congestion is divided by its weight before comparing against the fixed
// +1.0 Z-shape penalty: netCrit (weight 16) finds the L-shape still cheaper
// than any Z-shape despite the congestion; netNorm (weight 1) does not, and
// switches to a Z-shape instead. maxSlowRounds=0 and disabling the post-
// convergence cleanup pass (setenv below -- its own threshold/pass-count
// are cached from the environment on first use, and this is the first test
// in the suite to reach it) keep the check anchored to this one round's
// price state rather than however many further rounds of compounding
// congestion it would take to eventually erode the distinction too -- CLAUDE.md's
// own point is that priority buys a critical net *more* tolerance, not
// infinite tolerance.
// grid widened to 20 (from 8) and three extra long-span pads added so this
// fixture's own HPWL population puts netCrit/netNorm (hpwl 9) safely under
// sroute's nested-capacity long-range cutoff (hpwl 9 without them would
// tie right at the boundary, at the mercy of >= vs > and this population's
// exact size) -- keeps this test isolated to priority weighting alone,
// unaffected by the second, independent classification sroute adds.
const char *kPriorityGr = R"(grid 20 5 2
vertical capacity 0 4
horizontal capacity 4 0
minimum width 1 1
minimum spacing 0 0
via spacing 0 0
0 0 10 10
num net 18
fillerH0 100 2 4
45 5 1
55 5 1
fillerH1 101 2 4
45 5 1
55 5 1
fillerV0 102 2 4
5 25 1
5 35 1
fillerV1 103 2 4
5 25 1
5 35 1
fillerV2 104 2 4
5 25 1
5 35 1
pad0 200 2 1
5 45 1
15 45 1
pad1 201 2 1
5 45 1
25 45 1
pad2 202 2 1
5 45 1
35 45 1
pad3 203 2 1
5 45 1
45 45 1
pad4 204 2 1
5 45 1
55 45 1
pad5 205 2 1
5 45 1
65 45 1
pad6 206 2 1
5 15 1
105 15 1
pad7 207 2 1
5 15 1
125 15 1
pad8 208 2 1
5 15 1
145 15 1
pad9 209 2 1
5 15 1
165 15 1
pad10 210 2 1
5 15 1
185 15 1
netCrit 11 2 1
5 5 1
65 35 1
netNorm 2 2 1
5 5 1
65 35 1
0
)";

void testPriorityWeightIgnoresCongestion() {
  setenv("SROUTE_CLEANUP_PASSES", "0", 1);
  Design d = parse("sroute_selftest_priority.gr", kPriorityGr);
  RunReport rep = route(d, 1, 0, 0.1);
  check(rep.nets.size() == 18, "netCrit, netNorm, and all 16 filler/padding nets produced a route");
  const RoutedNet *netCrit = nullptr, *netNorm = nullptr;
  for (const RoutedNet &rn : rep.nets) {
    if (rn.net->name == "netCrit") {
      netCrit = &rn;
    }
    if (rn.net->name == "netNorm") {
      netNorm = &rn;
    }
  }
  check(netCrit != nullptr && netNorm != nullptr, "both netCrit and netNorm are present in the report");
  check(netCrit && netCrit->priorityWeight == kPriorityWeights[4],
        "netCrit's synthetic detour-freedom score lands it in the most-critical bucket");
  check(netNorm && netNorm->priorityWeight == kPriorityWeights[0],
        "netNorm's synthetic detour-freedom score lands it in the least-critical bucket");
  check(netCrit && segsConnected(netCrit->segs), "netCrit is one connected component");
  check(netNorm && segsConnected(netNorm->segs), "netNorm is one connected component");
  // Both pins declare layer 1 (index 0, the H-only layer), so whichever
  // candidate's path actually lands on the V-only layer at an endpoint
  // needs a free reconcile() via there on top of its own bend vias -- the
  // direct L-shape (1 bend, ending on the V layer) needs exactly one; the
  // Z-shape (2 bends, starting *and* ending on the V layer) needs two, for
  // 4 total. The counts differ either way; this is what they actually are.
  check(netCrit && countVias(netCrit->segs) == 2,
        "netCrit (weight 16, price effectively divided by 16) stays on the "
        "direct L-shape through both congested edges -- one bend plus one "
        "endpoint reconcile via -- instead of paying the fixed layer-change "
        "cost of a Z-shape detour");
  check(netNorm && countVias(netNorm->segs) == 4,
        "netNorm (weight 1, full price) finds the same congestion expensive "
        "enough to prefer a Z-shape instead -- two bends plus two endpoint "
        "reconcile vias -- exactly the 'critical net ignores congestion' "
        "contrast CLAUDE.md's cost model promises");
}

// Proves the actual point of stage 6 step 2: a long-range net feels a
// second, additional price (mu, against its own smaller alpha*cap
// sub-budget) that a local net sharing the same edges never pays at all.
// netTest (span (0,0)-(6,3), same 7-candidate structure as the priority
// test above -- two 1-layer-change L-shapes, five 2-layer-change Z-shapes)
// is classified long-range by its own HPWL. Two groups of nets touch its
// two uniquely-used L-shape edges (the same ones identified for the
// priority test): a few long-range fillers (each carrying an inflated
// HPWL via a distant third pin, so they count toward longRangeH/V without
// changing which two tiles they actually route between) and several more
// local "shadow" nets on the identical tiles, chosen so alpha (the
// long-range share of predicted demand there) lands around 0.4-0.5 rather
// than saturating near 1.0 -- a genuine nested sub-budget, not a wash of
// the real one. Total usage on those edges stays modest (comfortably
// below outright overflow), but the *long-range* usage alone already
// presses against its own, smaller alpha*cap share. netTest's own
// candidate costs confirm the direct L-shape stops being cheapest under
// that combined pressure, and it takes a Z-shape jog instead (via at
// tile 1, not tile 6 -- the two L-shapes' distinct bend points), directly
// observed from the router's own routing, not asserted from the formula.
const char *kNestedCapacityGr = R"(grid 16 5 2
vertical capacity 0 4
horizontal capacity 4 0
minimum width 1 1
minimum spacing 0 0
via spacing 0 0
0 0 10 10
num net 30
fillerH0 100 3 1
45 5 1
55 5 1
145 5 1
fillerH1 101 3 1
45 5 1
55 5 1
145 5 1
fillerH2 102 3 1
45 5 1
55 5 1
145 5 1
fillerV0 110 3 1
5 25 1
5 35 1
145 25 1
fillerV1 111 3 1
5 25 1
5 35 1
145 25 1
fillerV2 112 3 1
5 25 1
5 35 1
145 25 1
fillerV3 113 3 1
5 25 1
5 35 1
145 25 1
shadowH0 300 2 1
45 5 1
55 5 1
shadowH1 301 2 1
45 5 1
55 5 1
shadowH2 302 2 1
45 5 1
55 5 1
shadowH3 303 2 1
45 5 1
55 5 1
shadowH4 304 2 1
45 5 1
55 5 1
shadowH5 305 2 1
45 5 1
55 5 1
shadowV0 310 2 1
5 25 1
5 35 1
shadowV1 311 2 1
5 25 1
5 35 1
shadowV2 312 2 1
5 25 1
5 35 1
shadowV3 313 2 1
5 25 1
5 35 1
shadowV4 314 2 1
5 25 1
5 35 1
shadowV5 315 2 1
5 25 1
5 35 1
pad0 200 2 1
105 45 1
115 45 1
pad1 201 2 1
105 45 1
115 45 1
pad2 202 2 1
105 45 1
115 45 1
pad3 203 2 1
105 45 1
115 45 1
pad4 204 2 1
105 45 1
115 45 1
pad5 205 2 1
105 45 1
115 45 1
pad6 206 2 1
105 45 1
115 45 1
pad7 207 2 1
105 45 1
115 45 1
pad8 208 2 1
105 45 1
115 45 1
pad9 209 2 1
105 45 1
115 45 1
netTest 50 2 1
5 5 1
65 35 1
0
)";

void testNestedCapacitySqueezesLongRangeFirst() {
  setenv("SROUTE_CLEANUP_PASSES", "0", 1);
  Design d = parse("sroute_selftest_nested.gr", kNestedCapacityGr);
  RunReport rep = route(d, 1, 0, 0.1);
  check(rep.nets.size() == 30, "netTest and all 29 filler/shadow/padding nets produced a route");
  const RoutedNet *netTest = nullptr;
  for (const RoutedNet &rn : rep.nets) {
    if (rn.net->name == "netTest") {
      netTest = &rn;
    }
  }
  check(netTest != nullptr, "netTest is present in the report");
  check(netTest && netTest->longRange,
        "netTest's own HPWL puts it in the top quarter of this fixture's netlist by span");
  check(netTest && segsConnected(netTest->segs), "netTest is one connected component");
  check(netTest && hasViaAt(netTest->segs, 1, 0),
        "netTest -- squeezed by its own long-range sub-budget nearing "
        "exhaustion, well before either edge's real total capacity is "
        "close to overflowing -- takes a Z-shape jog (via at tile 1) "
        "instead of the direct L-shape (via at tile 6), the literal "
        "'long nets get squeezed out of a contested edge before local "
        "nets feel anything' CLAUDE.md describes");
  check(netTest && !hasViaAt(netTest->segs, 6, 0),
        "confirms it, rather than some other candidate, that was avoided");
}

void testBasicShapesStayOnFastTier() {
  Design d = parse("sroute_selftest_basic.gr", kBasicGr);
  RunReport rep = route(d, 30, 5, 0.02);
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
const char *kZigzagGr = R"(grid 10 3 3
vertical capacity 0 4 0
horizontal capacity 4 0 4
minimum width 1 1 1
minimum spacing 0 0 0
via spacing 0 0 0
0 0 10 10
num net 1
netZigzag 0 2 1
5 5 1
95 5 1
2
3 0 1 4 0 1 0
6 0 3 7 0 3 0
)";

void testEscalationSolvesWhatFastTierCannot() {
  Design d = parse("sroute_selftest_zigzag.gr", kZigzagGr);
  RunReport rep = route(d, 30, 5, 0.02);
  check(rep.nets.size() == 1, "netZigzag produced a route");
  check(rep.escalatedCount == 1,
        "the fast tier cannot legalize this net with any single-layer "
        "choice, so it gets escalated to the slow tier");
  check(rep.bestOverflow == 0,
        "the slow tier's real search finds the zigzag path the fast tier's "
        "fixed-layer-per-run candidates structurally cannot represent");
  check(segsConnected(rep.nets[0].segs), "netZigzag is one connected component");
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
  Design d = parse("sroute_selftest_priceoverflow.gr", kPriceOverflowGr);
  RunReport rep = route(d, 5, 5, 0.5);
  check(rep.nets.size() == 1,
        "netWide still finds a route across multiple rounds on both tiers "
        "even though its own width alone drives its one shared edge far "
        "enough past capacity to overflow price to infinity without the "
        "clamp");
  check(segsConnected(rep.nets[0].segs), "netWide is one connected component");
}

// Proves droute/croute's ordering mechanism actually changes which
// escalated net the slow tier tries first, the same way croute's own
// fixtures proved it for mroute's round loop -- but hroute's slow tier
// (unlike mroute's) never adopted via pricing/capacity, so the shared-via-
// site mechanism those fixtures use isn't available here. This uses a
// property specific to a genuine multi-path search instead: netX and netY
// are identical copies of testEscalationSolvesWhatFastTierCannot's own
// zigzag net (same pins, same forced-escalation blockages), which the fast
// tier cannot legalize with any fixed-layer choice, so both escalate.
// Within the blocked span there are two equally-cheap places to jog across
// layers (this router's Dijkstra treats any position in the gap as equally
// short) -- confirmed directly (not asserted from theory) by running this
// exact fixture with netX and netY's file order swapped: whichever net is
// visited *first* always claims tile x=4, and the other is pushed to x=6
// once x=4's edges are priced up from the first net's commit. Fillers
// (width 10 each, tiny individually but overwhelming netX's small
// bounding box once summed) inflate only netY's own risk score above
// netX's, via a third pin extending its bbox into the filler cluster --
// under plain netlist order (netX listed first) netX would claim x=4;
// under eroute's risk-based reordering netY should be visited first
// instead and take x=4, pushing netX to x=6 -- the reverse assignment.
const char *kEscalationOrderGr = R"(grid 10 3 3
vertical capacity 0 4 0
horizontal capacity 4 0 4
minimum width 1 1 1
minimum spacing 0 0 0
via spacing 0 0 0
0 0 10 10
num net 7
netX 0 2 1
5 5 1
95 5 1
netY 1 3 1
5 5 1
95 5 1
5 25 1
fillerA 2 2 10
5 15 1
15 15 1
fillerB 3 2 10
25 15 1
35 15 1
fillerC 4 2 10
45 15 1
55 15 1
fillerD 5 2 10
65 15 1
75 15 1
fillerE 6 2 10
85 15 1
95 15 1
2
3 0 1 4 0 1 0
6 0 3 7 0 3 0
)";

void testEscalationOrderChangesJogPosition() {
  Design d = parse("sroute_selftest_escorder.gr", kEscalationOrderGr);
  RunReport rep = route(d, 30, 5, 0.02);
  check(rep.nets.size() == 7, "netX, netY, and all five filler nets produced a route");
  const RoutedNet *netX = nullptr, *netY = nullptr;
  for (const RoutedNet &rn : rep.nets) {
    if (rn.net->name == "netX") {
      netX = &rn;
    }
    if (rn.net->name == "netY") {
      netY = &rn;
    }
  }
  check(netX != nullptr && netY != nullptr, "both netX and netY are present in the report");
  check(netX && segsConnected(netX->segs), "netX is one connected component");
  check(netY && segsConnected(netY->segs), "netY is one connected component");
  check(netY && hasViaAt(netY->segs, 4, 0),
        "netY -- listed second in the file, but ranked first by risk "
        "because its bounding box reaches into the filler cluster -- is "
        "visited first in the slow tier and claims the tile-4 jog");
  check(netX && !hasViaAt(netX->segs, 4, 0) && hasViaAt(netX->segs, 6, 0),
        "netX, now visited second despite being first in the netlist, "
        "finds tile 4's edges already priced up and jogs at tile 6 instead "
        "-- the reverse of plain netlist order");
}

int run() {
  std::cout << "self test\n";
  testPriorityWeightIgnoresCongestion();
  testNestedCapacitySqueezesLongRangeFirst();
  testBasicShapesStayOnFastTier();
  testEscalationSolvesWhatFastTierCannot();
  testPriceClampPreventsInfinity();
  testEscalationOrderChangesJogPosition();
  std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
  return failures == 0 ? 0 : 1;
}

} // namespace selftest

