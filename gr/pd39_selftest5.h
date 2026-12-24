// pd39_selftest5.h -- part 5 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


/// The tile edges a route's wires cross, each as (horizontal, row or column, position).
inline std::set<std::tuple<bool, int, int>> tileEdges(const std::vector<Seg> &segs) {
  std::set<std::tuple<bool, int, int>> out;
  for (const Seg &sg : segs) {
    if (sg.l1 != sg.l2) {
      continue;
    }
    if (sg.y1 == sg.y2) {
      for (int x = std::min(sg.x1, sg.x2); x < std::max(sg.x1, sg.x2); ++x) {
        out.insert({true, sg.y1, x});
      }
    } else {
      for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
        out.insert({false, sg.x1, y});
      }
    }
  }
  return out;
}

// End to end, nthu mode: route() -> nthu layer assignment on the
// multi-net, multi-layer fixture. Every net is connected in 3D, real
// overflow is zero when 2D overflow is, and projecting the written solution
// back gives exactly the 2D stage's tile edges -- the round trip
// PD3ROUTE_LA_FROM relies on.
inline void testNthuLayerAssignmentEndToEndAndRoundTrip() {
  Design d = parse("pd3route_selftest_e2e.gr", kMultiNetMultiLayerGr);
  RunReport rep = route(d, {30, 5, 0.02, {1.0, HistMode::kAdditive, 1.0}});
  std::vector<std::set<std::tuple<bool, int, int>>> twoD;
  for (const RoutedNet &rn : rep.nets) {
    twoD.push_back(tileEdges(rn.segs));
  }
  ViaNegotiationReport vr = negotiateViaAssignment(d.grid, rep.nets, {60, 20, 1.0, HistKnobs(), HistKnobs(),
                                                   LaMode::kNthu});
  bool connected = rep.nets.size() == 3;
  for (const RoutedNet &rn : rep.nets) {
    connected = connected && segsConnected(rn.segs);
  }
  check(connected, "nthu: every net is one connected component in 3D");
  check(rep.bestOverflow == 0 && vr.bestOverflow == 0, "nthu: zero 2D overflow gives zero real overflow here");
  std::string path = "pd3route_selftest_rt.route";
  writeSolution(path, d.grid, rep.nets);
  std::vector<RoutedNet> back = readRouteAs2D(d, path);
  bool same = back.size() == twoD.size();
  for (size_t i = 0; i < back.size() && same; ++i) {
    same = tileEdges(back[i].segs) == twoD[i];
  }
  check(same, "written -> projected solution has exactly the 2D stage's tile edges, net by net");
}

// A net whose wires form a cycle -- a square ring, with a pin partway along
// its bottom side. The inherited reconstruction rejects it (and the net
// falls back to greedy per-segment layers); dropCycles keeps a spanning
// tree of the same nodes, with the pin as a node of degree >= 1, so no
// dropped stretch can have cut it off.
inline void testDropCyclesKeepsARingNetAndItsPin() {
  std::vector<Seg> ring = {{0, 0, 0, 4, 0, 0}, {4, 0, 0, 4, 4, 0}, {4, 4, 0, 0, 4, 0}, {0, 4, 0, 0, 0, 0}};
  std::vector<Point> pins = {{2, 0}, {4, 4}};
  NetTree t;
  check(!buildNetTree(ring, t), "inherited reconstruction rejects a ring (sanity)");
  check(buildNetTree(ring, t, true, &pins), "dropCycles reconstruction accepts it");
  check(t.nodes.size() == 5 && t.edges.size() == 4, "5 nodes (4 corners + the pin), 4 edges: a spanning tree");
  int pinNode = -1;
  for (size_t i = 0; i < t.nodes.size(); ++i) {
    if (t.nodes[i].x == 2 && t.nodes[i].y == 0) {
      pinNode = static_cast<int>(i);
    }
  }
  check(pinNode >= 0 && !t.adj[pinNode].empty(), "the mid-side pin is a node, still attached");
  NetTree loose;
  check(!buildNetTree({{0, 0, 0, 4, 0, 0}, {0, 2, 0, 4, 2, 0}}, loose, true),
        "two disjoint wires are still rejected -- dropCycles never hides a real disconnection");
}

inline void testParseLaMode() {
  LaMode m = LaMode::kInherited;
  std::string err;
  check(parseLaMode(nullptr, m, err) && m == LaMode::kNthu, "unset -> nthu (this file's default)");
  check(parseLaMode("inherited", m, err) && m == LaMode::kInherited, "inherited parses");
  check(parseLaMode("nthu", m, err) && m == LaMode::kNthu, "nthu parses");
  check(!parseLaMode("fast", m, err), "unknown value rejected");
  check(!parseLaMode("", m, err), "empty value rejected");
}

// ---------------------------------------------------------------------------
// pd4route's own mechanism: the refinement stage.
// ---------------------------------------------------------------------------

// NTHU's refinement cost: 1 for an edge one more net would overflow, a
// length tie-break otherwise; zero/negative capacity counts as full.
inline void testRefineCostCountsOnlyFullEdges() {
  check(refineCost(8, 10, 2) == kRefineEps, "demand 8 + 2 = cap 10: fits exactly, not full -> tie-break only");
  check(refineCost(9, 10, 2) == 1.0, "demand 9 + 2 > cap 10: full -> 1");
  check(refineCost(0, 0, 2) == 1.0 && refineCost(0, -4, 2) == 1.0, "zero or negative capacity is full");
  Design d = parse("pd4route_selftest_basic.gr", kBasicGr);
  Prices pr(d.grid);
  pr.model = CostModel::kRefine;
  check(heuristicScale(pr) == kRefineEps, "A* scale under refinement is kRefineEps, a true per-edge lower bound");
}

// A wall of full edges at x=10 on every row but row 0. Under refinement cost
// the search crosses at row 0 -- a 10-tile detour -- because length only
// breaks ties; the inherited lambda search (all prices 1) goes straight
// through the wall.
inline void testRefineDetoursAroundFullEdgesRegardlessOfLength() {
  std::string gr = "grid 30 10 2\nvertical capacity 0 4\nhorizontal capacity 4 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nn0 0 2 1\n25 55 1\n205 55 1\n0\n";
  Design d = parse("pd4route_selftest_wall.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  Usage u(g);
  for (int y = 1; y < g.ny; ++y) {
    u.h[g.hIndex(10, y, 0)] = u.capH[g.hIndex(10, y, 0)];
  }
  LayerPlan lp(g);
  SearchRegion region;
  std::vector<PathNode> src = {{2, 5, -1}};
  std::vector<Point> snk = {{20, 5}};
  auto crossing = [&](const MSMVResult &r) {
    for (size_t i = 1; i < r.path.size(); ++i) {
      if (r.path[i].y == r.path[i - 1].y && std::min(r.path[i].x, r.path[i - 1].x) == 10) {
        return r.path[i].y;
      }
    }
    return -1;
  };
  Prices refine(g);
  refine.model = CostModel::kRefine;
  refine.live = &u;
  MSMVResult r = routeStepMSMV({g, refine, lp, region}, src, snk, 1, 10);
  check(r.found && crossing(r) == 0, "refinement crosses the wall at the free row 0, a 10-tile detour");
  Prices lambda(g);
  MSMVResult l = routeStepMSMV({g, lambda, lp, region}, src, snk, 1, 10);
  check(l.found && crossing(l) == 5, "the lambda search (no usage awareness at price 1) goes straight through");
}

inline void testRefineOrderMatchesNthu() {
  std::vector<size_t> order = refineOrder({0, 5, 5, 2}, {9, 3, 7, 1});
  check(order == std::vector<size_t>({2, 1, 3}),
        "overflow-free net 0 skipped; 5-overflow nets by larger bbox first (2 before 1); then net 3");
}

const char *kThreeOnOneRowGr = "grid 8 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                               "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                               "num net 3\nnA 0 2 1\n5 15 1\n75 15 1\nnB 1 2 1\n5 15 1\n75 15 1\n"
                               "nC 2 2 1\n5 15 1\n75 15 1\n0\n";

// A route file's nets, given pts/charges/giant by prepareFor2DRefine,
// charge exactly the tiles their wires cover.
inline void testPrepareFor2DRefineChargesExactlyTheWires() {
  Design d = parse("pd4route_selftest_row.gr", kThreeOnOneRowGr);
  std::vector<RoutedNet> nets = rowNets(d, 1);
  Usage u = usageFromCharges(d.grid, nets);
  bool row1 = true, elsewhere = true;
  for (int x = 0; x + 1 < 8; ++x) {
    row1 = row1 && u.h[d.grid.hIndex(x, 1, 0)] == 6;
    elsewhere = elsewhere && u.h[d.grid.hIndex(x, 0, 0)] == 0 && u.h[d.grid.hIndex(x, 2, 0)] == 0;
  }
  check(row1 && elsewhere, "three nets x amount 2 on each row-1 tile edge, nothing elsewhere");
  check(nets[0].pts.size() == 2 && !nets[0].giant, "two unique pin tiles, not giant");
}

// End to end: all three nets start straight along the one-net row (7 tile
// edges at 3x demand, 2D overflow 28). Refinement must spread them onto
// rows 0, 1 and 2 -- zero overflow -- with every net still connected.
inline void testRefine2DClearsTheThreeOnOneRowFixture() {
  Design d = parse("pd4route_selftest_row.gr", kThreeOnOneRowGr);
  std::vector<RoutedNet> nets = rowNets(d, 1);
  RefineSettings rs;
  RefineReport rr = refine2D(d, nets, rs, false);
  check(rr.before == 28, "starts at 2D overflow 28 (sanity)");
  check(rr.after == 0, "refinement reaches zero (got " + std::to_string(rr.after) + ")");
  check(totalOverflow(d.grid, usageFromCharges(d.grid, nets)) == 0, "and the returned nets really are overflow-free");
  const bool connected = allConnected(nets);
  check(connected, "every net still connects its pins");
}

inline void testParseRefineSettings() {
  RefineSettings r;
  std::string err;
  check(parseRefineSettings(nullptr, nullptr, nullptr, nullptr, nullptr, r, err) && r.enabled && r.iters == 20 &&
            r.boxInit == 10 && r.boxInc == 15 && r.accept == AcceptMode::kKeep,
        "unset -> NTHU's refinement: on, 20 iterations, box 10 + 15, keep");
  check(parseRefineSettings("0", "5", "4", "0", "revert", r, err) && !r.enabled && r.iters == 5 && r.boxInit == 4 &&
            r.boxInc == 0 && r.accept == AcceptMode::kRevert,
        "explicit values parse exactly");
  check(!parseRefineSettings("yes", nullptr, nullptr, nullptr, nullptr, r, err), "PD4ROUTE_REFINE must be 0 or 1");
  check(!parseRefineSettings(nullptr, "-1", nullptr, nullptr, nullptr, r, err), "negative iterations rejected");
  check(!parseRefineSettings(nullptr, nullptr, "0", nullptr, nullptr, r, err), "box init 0 rejected");
  check(!parseRefineSettings(nullptr, nullptr, nullptr, "x", nullptr, r, err), "non-numeric box inc rejected");
  check(!parseRefineSettings(nullptr, nullptr, nullptr, nullptr, "always", r, err), "unknown accept rejected");
}

// pd5route: the shuffled refinement order is a permutation of NTHU's set,
// reproducible for a seed and iteration, different across iterations and
// seeds; nthu order is unchanged.
inline void testRefineShuffleIsASeededPermutation() {
  std::vector<long long> ov(40);
  std::vector<int> bb(40);
  for (int i = 0; i < 40; ++i) {
    ov[i] = (i % 5 == 0) ? 0 : 1 + (i * 7) % 11;
    bb[i] = (i * 13) % 17;
  }
  RefineSettings nthu, sh;
  sh.shuffle = true;
  sh.seed = 3;
  std::vector<size_t> base = refineOrder(ov, bb);
  check(refineOrderFor(ov, bb, nthu, 4) == base, "nthu mode: exactly refineOrder, every iteration");
  std::vector<size_t> a = refineOrderFor(ov, bb, sh, 0), b = refineOrderFor(ov, bb, sh, 0),
                      c = refineOrderFor(ov, bb, sh, 1);
  std::vector<size_t> sa = a, sb = base;
  std::sort(sa.begin(), sa.end());
  std::sort(sb.begin(), sb.end());
  check(sa == sb, "shuffle: the same nets (only overflowed ones), permuted");
  check(a == b, "shuffle: reproducible for the same seed and iteration");
  check(a != c && a != base, "shuffle: differs across iterations and from NTHU's order");
  RefineSettings other = sh;
  other.seed = 4;
  check(refineOrderFor(ov, bb, other, 0) != a, "shuffle: differs across seeds");
  RefineSettings r;
  std::string err;
  check(parseRefineOrder("shuffle", "7", r, err) && r.shuffle && r.seed == 7, "shuffle / seed 7 parse");
  check(!parseRefineOrder("random", nullptr, r, err) && !parseRefineOrder(nullptr, "-2", r, err) &&
            !parseRefineOrder(nullptr, "x", r, err),
        "unknown order, negative and non-numeric seeds rejected");
}

// pd5route mechanism 2: the region is the overflow's bbox (both ends of
// each overflowed edge), expanded and clipped; netTouchesBox picks the nets
// with wire in it; and on the three-nets-on-one-row fixture the region
// negotiation alone reaches zero with every net connected.
inline void testRegionNegotiationClearsTheThreeOnOneRowFixture() {
  Design d = parse("pd5route_selftest_row.gr", kThreeOnOneRowGr);
  std::vector<RoutedNet> nets = rowNets(d, 1);
  Usage u = usageFromCharges(d.grid, nets);
  TileBox b;
  check(overflowRegion(d.grid, u, 0, b) && b.x0 == 0 && b.x1 == 7 && b.y0 == 1 && b.y1 == 1,
        "unexpanded region: tiles x 0-7 of row 1 (both ends of every overflowed edge)");
  check(overflowRegion(d.grid, u, 5, b) && b.x0 == 0 && b.x1 == 7 && b.y0 == 0 && b.y1 == 2,
        "expanded by 5 and clipped to the 8 x 3 grid");
  TileBox corner{6, 2, 7, 2};
  check(netTouchesBox(nets[0], TileBox{3, 1, 3, 1}) && !netTouchesBox(nets[0], corner),
        "a net touches a box its wire passes through, not one it misses");
  RegionSettings rs;
  rs.enabled = true;
  RegionReport rr = regionNegotiate(d, nets, rs, false);
  check(rr.before == 28 && rr.regionNets == 3, "starts at 28 with all three nets in the region");
  check(rr.after == 0 && totalOverflow(d.grid, usageFromCharges(d.grid, nets)) == 0,
        "region negotiation reaches zero, and the returned nets really are overflow-free");
  const bool connected = allConnected(nets);
  check(connected, "every net still connects its pins");
  Usage clean = usageFromCharges(d.grid, nets);
  check(!overflowRegion(d.grid, clean, 5, b), "no overflow -> no region");
  RegionSettings p;
  std::string err;
  check(parseRegionSettings("1", "8", "30", "12", "3", p, err) && p.enabled && p.expand == 8 && p.rounds == 30 &&
            p.boxInit == 12 && p.boxGrow == 3,
        "region settings parse exactly");
  check(!parseRegionSettings("on", nullptr, nullptr, nullptr, nullptr, p, err) &&
            !parseRegionSettings(nullptr, "-1", nullptr, nullptr, nullptr, p, err) &&
            !parseRegionSettings(nullptr, nullptr, nullptr, "0", nullptr, p, err),
        "bad enable flag, negative expand, zero box init rejected");
}

/// Wiring in two pieces: the piece reroute refuses it and leaves the usage alone.
inline void checkLooseWiringIsRefused(Design &d, Prices &pr) {
  const RoutingGrid &g = d.grid;
  LayerPlan lp(g);
  SearchRegion region;
  std::vector<RoutedNet> loose(1);
  loose[0].net = &d.nets[0];
  loose[0].segs = {{0, 0, 0, 3, 0, 0}, {0, 4, 0, 3, 4, 0}};
  prepareFor2DRefine(d, loose);
  Usage u2 = usageFromCharges(g, loose);
  Usage u2copy = u2;
  PieceStats bad = rerouteNetPieces({g, u2, pr, lp, region}, loose[0], 10, AcceptMode::kKeep, nullptr);
  check(!bad.ok && u2.h == u2copy.h, "wiring that is not a tree: not ok, usage untouched (caller falls back)");
}

/// Whether one of the net's row segments starts at tile edge (x, y).
inline bool usesRowEdge(const RoutedNet &rn, int x, int y) {
  return std::any_of(rn.segs.begin(), rn.segs.end(), [&](const Seg &sg) {
    return sg.y1 == y && sg.y2 == y && std::min(sg.x1, sg.x2) == x;
  });
}

/// Whether the net has a segment covering exactly the tile edge from (x, y) to (x + 1, y).
inline bool hasUnitRowEdge(const RoutedNet &rn, int x, int y) {
  return std::any_of(rn.segs.begin(), rn.segs.end(), [&](const Seg &sg) {
    return sg.y1 == y && sg.y2 == y && std::min(sg.x1, sg.x2) == x && std::max(sg.x1, sg.x2) == x + 1;
  });
}

/// Whether the live usage is exactly the nets' charges plus the other nets' horizontal usage.
inline bool usageIsSum(const Usage &u, const Usage &charges, const Usage &other) {
  bool same = u.v == charges.v;
  for (size_t i = 0; i < u.h.size(); ++i) {
    same = same && u.h[i] == charges.h[i] + other.h[i];
  }
  return same;
}

// pd6route: 2-pin-piece reroutes.
// A T-shaped net -- pins (0,2), (10,2), (5,4); wire (0,2)-(10,2) and
// (5,2)-(5,4) -- has three pieces meeting at the branch tile (5,2). Other
// nets fill tile edge (7,2)-(8,2). Refinement-cost piece rerouting must
// reroute only the piece through that edge, reach zero overflow, leave the
// left piece exactly where it was, keep the net a connected tree covering
// its pins, and keep live usage equal to the charges.
inline void testPieceRerouteMovesOnlyTheOverflowedPiece() {
  std::string gr = "grid 12 5 2\nvertical capacity 0 4\nhorizontal capacity 4 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nnT 0 3 1\n5 25 1\n105 25 1\n55 45 1\n0\n";
  Design d = parse("pd6route_selftest_tee.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  std::vector<RoutedNet> nets(1);
  nets[0].net = &d.nets[0];
  nets[0].segs = {{0, 2, 0, 10, 2, 0}, {5, 2, 0, 5, 4, 0}};
  prepareFor2DRefine(d, nets);
  Usage u = usageFromCharges(g, nets);
  size_t hot = g.hIndex(7, 2, 0);
  u.h[hot] += u.capH[hot]; // other nets fill it to capacity; this net's wire pushes it over
  Usage other(g);
  other.h[hot] = u.capH[hot];
  Prices pr(g);
  pr.model = CostModel::kRefine;
  pr.live = &u;
  LayerPlan lp(g);
  SearchRegion region;
  PieceStats ps = rerouteNetPieces({g, u, pr, lp, region}, nets[0], 10, AcceptMode::kKeep, nullptr);
  check(ps.ok && ps.pieces == 1, "exactly one piece rerouted (" + std::to_string(ps.pieces) + ")");
  check(totalOverflow(g, u) == 0, "zero overflow after");
  const std::array<int, 5> left = {0, 1, 2, 3, 4};
  check(std::all_of(left.begin(), left.end(), [&](int x) { return hasUnitRowEdge(nets[0], x, 2); }), "the left piece (0,2)-(5,2) is untouched, tile edge by tile edge");
  check(!usesRowEdge(nets[0], 7, 2), "the rerouted piece avoids the full tile edge");
  check(segsConnected(nets[0].segs), "the net is still one connected tree");
  check(usageIsSum(u, usageFromCharges(g, nets), other), "live usage = this net's charges + the other nets', exactly");
  checkLooseWiringIsRefused(d, pr);
}

// The box heuristic (distance to the sinks' bounding box) must find paths
// of exactly the same cost as the nearest-sink heuristic: both admissible.
// Part 138: the box-limit signal (MSMVResult::boxLimited) and the region stage's evidence rule.
// (1) A walled grid whose cheap gap lies outside a margin-6 box: limited; the same search over the whole
// grid (no growable edge): not limited. (2) A straight, uncongested route: not limited. (3) The claim the
// rule rests on, on the region stage's own cost model (present demand, a decayed WL term, history and
// hot spots): whenever a search reports "not limited", a whole-grid search finds exactly the same cost --
// with both heuristics; and some limited searches really were cheaper outside (the fixtures have teeth).
// (4) The region stage with the evidence rule clears the three-nets-on-one-row fixture; (5) the variant key.
// testBoxLimitSignalAndEvidenceRule, part 1: the next statements of the test
inline void testBoxLimitSignalAndEvidenceRulePart1() {
  {
    Design d = wallDesign("pd39route_selftest_boxlimit_wall.gr");
    const RoutingGrid &g = d.grid;
    Prices pr(g);
    LayerPlan lp(g);
    SearchRegion region;
    raiseWall(g, pr);
    std::vector<PathNode> src = {{5, 20, -1}};
    std::vector<Point> snk = {{15, 20}};
    MSMVResult narrow = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, 6);
    MSMVResult whole = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, 100);
    check(narrow.found && narrow.boxLimited, "box-limit signal: the wall's cheap gap outside a margin-6 box -> limited");
    check(whole.found && !whole.boxLimited, "box-limit signal: a box covering the whole grid is never limited");
    Prices flat(g);
    MSMVResult open = multiSourceDijkstra({g, flat, lp, region}, src, snk, 1, 6);
    check(open.found && !open.boxLimited, "box-limit signal: a straight route on an uncongested grid -> not limited");
  }
}

/// Puts usage at level / 4 of the capacity, and history to match, on every edge within r tiles of a centre.
inline void raiseHotSpot(const RoutingGrid &g, Usage &u, Prices &pr, int f, Point centre, int r, int level) {
  const int cx = centre.x, cy = centre.y;
  for (int y = std::max(0, cy - r); y <= std::min(g.ny - 1, cy + r); ++y) {
    for (int x = std::max(0, cx - r); x + 1 < g.nx && x <= cx + r; ++x) {
      const size_t e = g.hIndex(x, y, 0);
      u.h[e] = u.capH[e] * level / 4;
      pr.pdHistH[e] = 1 + (x + y + f) % 6;
    }
  }
  for (int y = std::max(0, cy - r); y + 1 < g.ny && y <= cy + r; ++y) {
    for (int x = std::max(0, cx - r); x <= std::min(g.nx - 1, cx + r); ++x) {
      const size_t e = g.vIndex(x, y, 0);
      u.v[e] = u.capV[e] * level / 4;
      pr.pdHistV[e] = 1 + (x * 3 + y + f) % 6;
    }
  }
}

/// Fixture f's terminals, with one or two hot spots raised between them.
inline std::pair<std::vector<PathNode>, std::vector<Point>> hotSpotTerminals(const RoutingGrid &g, Usage &u, Prices &pr, int f) {
  const int sx = 4 + (f * 7) % 20, sy = 4 + (f * 11) % 20;
  const int tx = 4 + (f * 13 + 9) % 20, ty = 4 + (f * 5 + 3) % 20;
  raiseHotSpot(g, u, pr, f, {(sx + tx) / 2, (sy + ty) / 2}, 1 + f % 3, 5 + f % 4);
  if (f % 2) {
    raiseHotSpot(g, u, pr, f, {(sx + tx) / 2 + 3, (sy + ty) / 2 - 2}, 1, 7);
  }
  std::vector<PathNode> src = {{sx, sy, 0}};
  std::vector<Point> snk = {{tx, ty}};
  if (f % 3 == 0) {
    snk.push_back({(tx + 5) % g.nx, ty});
  }
  return {src, snk};
}

/// What the box-limit signal said over the fixtures, against searches of the whole grid.
struct BoxLimitCounts {
  int notLimited = 0;     ///< searches signalled as not limited by the box
  int sameWhenNot = 0;    ///< of those, the ones with the whole grid's cost (same when not limited)
  int limitedCheaper = 0; ///< limited searches with a cheaper path outside the box
  int cases = 0;          ///< fixtures (cases) where both searches found a path
};

/// The cost of a search's path at its end; 0 without a path.
inline double foundCost(const MSMVResult &r, SearchRegion &region) {
  return r.found ? region.distAt(region.idx(r.path.back().x, r.path.back().y, 0)) : 0;
}

/// One box-limit case, fixture f: a boxed search against one of the whole grid, counted.
inline void countBoxLimitCase(const RoutingGrid &g, int f, BoxLimitCounts &n) {
  LayerPlan lp(g);
  SearchRegion region;
  Usage u = usageFromCharges(g, std::vector<RoutedNet>{});
  Prices pr(g);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  pr.pdIter = 40; // a late region round: the WL term has decayed to ~0.07
  pr.pdFactor = pdFactorForIter(pr.pdIter);
  const auto [src, snk] = hotSpotTerminals(g, u, pr, f);
  const int margin = 1 + f % 4;
  const bool boxH = f % 2 == 0;
  MSMVResult a = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, margin, boxH);
  const double ca = foundCost(a, region);
  MSMVResult b = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, 100, boxH);
  const double cb = foundCost(b, region);
  if (!a.found || !b.found) {
    return;
  }
  ++n.cases;
  if (!a.boxLimited) {
    ++n.notLimited;
    n.sameWhenNot += std::abs(ca - cb) <= 1e-9 * std::max(1.0, cb);
  } else if (cb < ca - 1e-9 * std::max(1.0, ca)) {
    ++n.limitedCheaper;
  }
}

// testBoxLimitSignalAndEvidenceRule, part 2: the next statements of the test
inline void testBoxLimitSignalAndEvidenceRulePart2() {
  {
    std::string gr = "grid 30 30 2\nvertical capacity 0 20\nhorizontal capacity 20 0\n"
                     "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                     "num net 1\nn0 0 2 1\n5 5 1\n15 5 1\n0\n";
    Design d = parse("pd39route_selftest_boxlimit_pd.gr", gr.c_str());
    const RoutingGrid &g = d.grid;
    BoxLimitCounts n;
    for (int f = 0; f < 80; ++f) {
      countBoxLimitCase(g, f, n);
    }
    check(n.cases == 80 && n.notLimited >= 10 && n.sameWhenNot == n.notLimited && n.limitedCheaper >= 1,
          "box-limit signal is sound on 80 present-demand fixtures: every 'not limited' search (" +
              std::to_string(n.sameWhenNot) + "/" + std::to_string(n.notLimited) +
              ") has the whole-grid cost; " + std::to_string(n.limitedCheaper) + " limited ones were cheaper outside");
  }
}

/// The region stage's WL floor, on one price vector and on the row fixture.
inline void checkRegionWlFloor() {
  // The region WL floor: a late round's decayed factor is held at the floor, the heuristic's scale with
  // it (so every edge still costs at least the scale), and the stage still clears the row fixture.
  Design d = parse("pd39route_selftest_wlfloor_row.gr", kThreeOnOneRowGr);
  Usage u = usageFromCharges(d.grid, std::vector<RoutedNet>{});
  Prices pr(d.grid);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  cs.wlFloor = 0.2;
  configureCostModel(pr, u, cs);
  pr.pdIter = 100;
  pr.pdFactor = pdFactorForIter(pr.pdIter);
  double minCost = std::numeric_limits<double>::infinity();
  for (size_t e = 0; e < u.h.size(); ++e) {
    minCost = std::min(minCost, wireCostH(pr, e, 2));
  }
  check(pr.pdFactor < 0.001 && heuristicScale(pr) == 0.2 && minCost >= 0.2,
        "region WL floor: a decayed factor is held at the floor, as is the heuristic's scale");
  std::vector<RoutedNet> nets = rowNets(d, 1);
  RegionSettings rs;
  rs.enabled = true;
  rs.wlFloor = 0.2;
  RegionReport rr = regionNegotiate(d, nets, rs, false);
  check(rr.after == 0, "region stage with a WL floor of 0.2: zero overflow on the row fixture");
}

// testBoxLimitSignalAndEvidenceRule, part 3: The region WL floor: a late round's decayed factor is held at the floor, the heuristic's scale with
inline void testBoxLimitSignalAndEvidenceRulePart3() {
  {
    Design d = parse("pd39route_selftest_evidence_row.gr", kThreeOnOneRowGr);
    std::vector<RoutedNet> nets = rowNets(d, 1);
    RegionSettings rs;
    rs.enabled = true;
    rs.evidenceStep = 2;
    RegionReport rr = regionNegotiate(d, nets, rs, false);
    const bool conn = allConnected(nets);
    check(rr.after == 0 && conn && rr.evReroutes > 0 && rr.evMeanMargin >= rs.boxInit,
          "region stage with the evidence rule: zero overflow, every net connected, margins from boxInit");
  }
  checkRegionWlFloor();
}

// testBoxLimitSignalAndEvidenceRule, part 4: Part 167: the batched stage's sequential rerun. On the row fixture as path A: with a fallback gain no
inline void testBoxLimitSignalAndEvidenceRulePart4() {
  {
    // Part 167: the batched stage's sequential rerun. On the row fixture as path A: with a fallback gain no
    // batched stage can reach, the batched rounds run, the members go back to their entry routes, and the
    // result is the sequential stage's exactly; with a gain of 1, a batched stage that beats its start keeps
    // its own result (no rerun).
    auto runRow = [&](int batch, long long fallback, std::vector<std::vector<Seg>> &out) {
      Design d = parse("pd39route_selftest_fallback_row.gr", kThreeOnOneRowGr);
      std::vector<RoutedNet> nets = rowNets(d, 1);
      RegionSettings rs;
      rs.enabled = true;
      rs.dumpTag = "A";
      rs.batch = batch;
      rs.batchFallback = fallback;
      RegionReport rr = regionNegotiate(d, nets, rs, false);
      out.clear();
      for (const RoutedNet &rn : nets) {
        out.push_back(rn.segs);
      }
      return rr;
    };
    const auto &sameSegs = sameSegLists;
    std::vector<std::vector<Seg>> seqSegs, batchSegs, forcedSegs, keptSegs;
    const RegionReport seqR = runRow(0, 0, seqSegs);
    const RegionReport batchR = runRow(2, 0, batchSegs);
    const RegionReport forcedR = runRow(2, 1LL << 40, forcedSegs);
    const RegionReport keptR = runRow(2, 1, keptSegs);
    check(seqR.after == 0 && seqR.fallbackFrom == -1 && batchR.threadsMax > 0 && batchR.after < batchR.before &&
              forcedR.fallbackFrom == batchR.roundsRun && forcedR.threadsMax > 0 && sameSegs(forcedSegs, seqSegs) &&
              forcedR.after == seqR.after && forcedR.roundsRun == seqR.roundsRun &&
              forcedR.seconds >= forcedR.fallbackSeconds && keptR.fallbackFrom == -1 && sameSegs(keptSegs, batchSegs),
          "batched region stage short of PD39ROUTE_REGION_BATCH_FALLBACK reruns as the sequential stage exactly (" +
              std::to_string(forcedR.fallbackFrom) + " batched rounds first); one that beats its start keeps "
              "its own routes");
  }
}

/// The row fixture's routes after the region stage, its dump on or off.
inline std::vector<std::vector<Seg>> rowRegionRoutes(bool on) {
  Design d = parse("pd39route_selftest_dump_row.gr", kThreeOnOneRowGr);
  std::vector<RoutedNet> nets = rowNets(d, 1);
  RegionSettings rs;
  rs.enabled = true;
  const std::string saved = gRegionDumpPrefix;
  gRegionDumpPrefix = on ? "pd39route_selftest_dump" : "";
  regionNegotiate(d, nets, rs, false);
  gRegionDumpPrefix = saved;
  std::vector<std::vector<Seg>> out;
  for (const RoutedNet &rn : nets) {
    out.push_back(rn.segs);
  }
  return out;
}

/// Whether two sets of routes have the same wire ends, layers aside.
inline bool sameWires(const std::vector<std::vector<Seg>> &a, const std::vector<std::vector<Seg>> &b) {
  auto sameEnds = [](const Seg &p, const Seg &q) {
    return p.x1 == q.x1 && p.y1 == q.y1 && p.x2 == q.x2 && p.y2 == q.y2;
  };
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [&](const std::vector<Seg> &p, const std::vector<Seg> &q) {
    return std::equal(p.begin(), p.end(), q.begin(), q.end(), sameEnds);
  });
}

/// The region dump writes a header and round lines, and changes no route.
inline void checkRegionDumpChangesNothing() {
  // The dump changes nothing: the region stage on the row fixture, dump on and off.
  const auto off = rowRegionRoutes(false), on = rowRegionRoutes(true);
  std::ifstream df("pd39route_selftest_dump.A.txt");
  std::string first;
  std::getline(df, first);
  int rLines = 0;
  for (std::string ln; std::getline(df, ln);) {
    rLines += ln.rfind("R ", 0) == 0;
  }
  df.close();
  std::remove("pd39route_selftest_dump.A.txt");
  check(sameWires(off, on) && first.rfind("G 8 3 members 3 start 28", 0) == 0 && rLines >= 1,
        "region dump: same routes with it on; a header and one R line per round");
}

// testBoxLimitSignalAndEvidenceRule, part 5: Part 140: the halo. A 6 x 3 grid, one-track horizontal edges (capacity 2, a net needs 2), all full but
inline void testBoxLimitSignalAndEvidenceRulePart5() {
  {
    // Part 140: the halo. A 6 x 3 grid, one-track horizontal edges (capacity 2, a net needs 2), all full but
    // edge (4,1): its distances run 0 at (4,1), 1 beside it, ...; the vertical edges all have room (0).
    const char *gr6 = "grid 6 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                      "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 0\n0\n";
    Design d6 = parse("pd39route_selftest_halo.gr", gr6);
    const RoutingGrid &g6 = d6.grid;
    Usage u6(g6);
    for (size_t e = 0; e < u6.h.size(); ++e) {
      u6.h[e] = u6.capH[e];
    }
    u6.h[g6.hIndex(4, 1, 0)] = 0;
    u6.h[g6.hIndex(0, 0, 0)] = u6.capH[g6.hIndex(0, 0, 0)] + 2; // over capacity, 4 + 1 = 5 steps from room
    std::vector<int> hh, hv;
    edgeHalo(g6, u6, 2, hh, hv);
    bool vRoom = true;
    for (int x : hv) {
      vRoom = vRoom && x == 0;
    }
    check(hh[g6.hIndex(4, 1, 0)] == 0 && hh[g6.hIndex(3, 1, 0)] == 1 && hh[g6.hIndex(4, 0, 0)] == 1 &&
              hh[g6.hIndex(0, 0, 0)] == 5 && hh[g6.hIndex(0, 2, 0)] == 5 && vRoom,
          "halo: distance to the nearest same-direction edge with room (0 there, 5 at the far corner)");
    checkRegionDumpChangesNothing();
  }
}

// testBoxLimitSignalAndEvidenceRule, part 6: the next statements of the test
template <class T0, class T1> void testBoxLimitSignalAndEvidenceRulePart6(T0 &v, T1 &err) {
  check(applyRegionVariant("evidence=3", v, err) && v.evidenceStep == 3 && !applyRegionVariant("evidence=1.5", v, err),
        "portfolio variant parse: evidence (an integer step)");
  check(applyRegionVariant("wlfloor=0.05", v, err) && v.wlFloor == 0.05 && !applyRegionVariant("wlfloor=-1", v, err),
        "portfolio variant parse: wlfloor (a number >= 0)");
}

inline void testBoxLimitSignalAndEvidenceRule() {
  testBoxLimitSignalAndEvidenceRulePart1();
  testBoxLimitSignalAndEvidenceRulePart2();
  testBoxLimitSignalAndEvidenceRulePart3();
  testBoxLimitSignalAndEvidenceRulePart4();
  testBoxLimitSignalAndEvidenceRulePart5();
  RegionSettings v;
  std::string err;
  testBoxLimitSignalAndEvidenceRulePart6(v, err);
}

/// The summed wire cost of a found path.
inline double pathWireCost(const RoutingGrid &g, const Prices &pr, const MSMVResult &r) {
  double c = 0;
  for (size_t i = 1; i < r.path.size(); ++i) {
    c += r.path[i].y == r.path[i - 1].y
             ? wireCostH(pr, g.hIndex(std::min(r.path[i].x, r.path[i - 1].x), r.path[i].y, 0), 2)
             : wireCostV(pr, g.vIndex(r.path[i].x, std::min(r.path[i].y, r.path[i - 1].y), 0), 2);
  }
  return c;
}

inline void testBoxHeuristicFindsTheSameCost() {
  std::string gr = "grid 30 30 2\nvertical capacity 0 20\nhorizontal capacity 20 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nn0 0 2 1\n5 5 1\n15 5 1\n0\n";
  Design d = parse("pd6route_selftest_boxh.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  LayerPlan lp(g);
  SearchRegion region;
  int same = 0;
  for (int f = 0; f < 20; ++f) {
    Prices pr(g);
    for (size_t e = 0; e < pr.h.size(); ++e) {
      pr.h[e] = 1.0 + static_cast<double>((e * 2654435761u + f * 97u) % 17);
    }
    for (size_t e = 0; e < pr.v.size(); ++e) {
      pr.v[e] = 1.0 + static_cast<double>((e * 40503u + f * 131u) % 13);
    }
    std::vector<PathNode> src = {{3 + f % 5, 4, 0}, {4, 6 + f % 3, 0}};
    std::vector<Point> snk;
    for (int k = 0; k < 12; ++k) {
      snk.push_back({18 + (k * 7 + f) % 9, 15 + (k * 5 + f) % 11});
    }
    MSMVResult a = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, 40, false);
    MSMVResult b = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, 40, true);
    same += a.found && b.found && std::abs(pathWireCost(g, pr, a) - pathWireCost(g, pr, b)) < 1e-9;
  }
  check(same == 20, "box heuristic: same optimal cost as nearest-sink on 20 multi-sink fixtures (" +
                        std::to_string(same) + "/20)");
}

// End to end on the three-nets-on-one-row fixture: refinement and region
// negotiation in piece mode each reach zero with every net connected.
inline void testPieceModeStagesClearTheThreeOnOneRowFixture() {
  for (int stage = 0; stage < 2; ++stage) {
    Design d = parse("pd6route_selftest_row.gr", kThreeOnOneRowGr);
    std::vector<RoutedNet> nets = rowNets(d, 1);
    long long after;
    if (stage == 0) {
      RefineSettings rs;
      rs.pieces = true;
      after = refine2D(d, nets, rs, false).after;
    } else {
      RegionSettings rs;
      rs.enabled = rs.pieces = true;
      after = regionNegotiate(d, nets, rs, false).after;
    }
    const bool connected = allConnected(nets);
    std::string name = stage == 0 ? "refinement" : "region negotiation";
    check(after == 0 && totalOverflow(d.grid, usageFromCharges(d.grid, nets)) == 0,
          name + " in piece mode reaches zero");
    check(connected, name + " in piece mode keeps every net connected");
  }
}

// ---------------------------------------------------------------------------
// pd7route: wirelength and bend recovery.
// ---------------------------------------------------------------------------

// (0,0) -> (3,3) with everything usable: 6 tile edges, and the cheapest
// shape has one corner, so cost 6 + 1 * bend.
inline void testBendAwareSearchCountsCorners() {
  auto all = [](bool, int, int) { return true; };
  double c = 0;
  std::vector<Point> p = bendAwareSearch({0, 0, 5, 5}, {{0, 0}}, {{3, 3}}, 1.0, all, c);
  check(p.size() == 7 && std::abs(c - 7.0) < 1e-9, "L connection: 7 tiles, cost 6 + 1 corner = 7");
  int corners = 0;
  for (size_t i = 1; i + 1 < p.size(); ++i) {
    corners += (p[i - 1].y == p[i].y) != (p[i].y == p[i + 1].y);
  }
  check(corners == 1, "exactly one corner on the returned path");
  double c0 = 0;
  bendAwareSearch({0, 0, 5, 5}, {{0, 0}}, {{3, 3}}, 0.0, all, c0);
  check(std::abs(c0 - 6.0) < 1e-9, "bend 0: cost is plain length 6");
  auto wall = [](bool h, int x, int) { return !(h && x == 1); }; // no horizontal edge (1,y)-(2,y) anywhere
  double cw = 0;
  check(bendAwareSearch({0, 0, 5, 5}, {{0, 0}}, {{3, 3}}, 1.0, wall, cw).empty(),
        "a full column wall with no gap: no path");
}

const char *kWlGr = "grid 12 8 2\nvertical capacity 0 4\nhorizontal capacity 4 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 1\nnW 0 2 1\n5 15 1\n85 15 1\n0\n";

// A two-pin net (1,1)-(8,1) routed as a detour: up to row 5 and back
// (8 + 2 * 4 = 16 tile edges, 2 corners). Recovery must straighten it to
// the 8-edge row-1 route, keep usage exact, keep the net connected.
inline void testWlRecoveryShortensADetour() {
  Design d = parse("pd7route_selftest_wl.gr", kWlGr);
  std::vector<RoutedNet> nets(1);
  nets[0].net = &d.nets[0];
  nets[0].segs = {{0, 1, 0, 0, 5, 0}, {0, 5, 0, 8, 5, 0}, {8, 5, 0, 8, 1, 0}};
  // pins are (0,1) and (8,1): tiles of "5 15" and "85 15"
  prepareFor2DRefine(d, nets);
  WlSettings ws;
  WlReport r = wlRecover2D(d, nets, ws, false);
  check(r.wireBefore == 16 && r.wireAfter == 8, "detour of 16 tile edges straightened to 8 (" +
                                                    std::to_string(r.wireBefore) + " -> " + std::to_string(r.wireAfter) + ")");
  check(segsConnected(nets[0].segs), "still connected");
  Usage u = usageFromCharges(d.grid, nets);
  check(totalOverflow(d.grid, u) == 0, "no overflow");
}

// Same detour, but the straight row is full at tile edge (4,1)-(5,1) (other
// nets fill it to capacity). Recovery must never route through it: the
// result may shorten via row 0 or 2, but never uses the full edge, and 2D
// overflow does not rise.
inline void testWlRecoveryNeverUsesAFullEdge() {
  Design d = parse("pd7route_selftest_wl.gr", kWlGr);
  std::vector<RoutedNet> nets(2);
  nets[0].net = &d.nets[0];
  nets[0].segs = {{0, 1, 0, 0, 5, 0}, {0, 5, 0, 8, 5, 0}, {8, 5, 0, 8, 1, 0}};
  // A second "net" is just two parallel blockers occupying (4,1)-(5,1): same
  // Net record, used only for its charges -- width 1 + spacing 1 = 2 each.
  nets[1].net = &d.nets[0];
  nets[1].giant = true; // never touched by recovery
  nets[1].charges = {{true, 1, 4, 5, 0, 2}, {true, 1, 4, 5, 0, 2}};
  nets[1].segs = {{4, 1, 0, 5, 1, 0}};
  std::vector<RoutedNet> one(nets.begin(), nets.begin() + 1);
  prepareFor2DRefine(d, one);
  nets[0] = one[0];
  WlSettings ws;
  WlReport r = wlRecover2D(d, nets, ws, false);
  bool usesFull = false;
  for (const Seg &sg : nets[0].segs) {
    usesFull = usesFull || (sg.y1 == 1 && sg.y2 == 1 && std::min(sg.x1, sg.x2) == 4);
  }
  check(!usesFull, "the full tile edge (4,1)-(5,1) is never used");
  check(r.wireAfter < r.wireBefore, "it still shortens around the blockage (" + std::to_string(r.wireBefore) +
                                         " -> " + std::to_string(r.wireAfter) + ")");
  check(totalOverflow(d.grid, usageFromCharges(d.grid, nets)) == 0, "no overflow created");
  check(segsConnected(nets[0].segs), "still connected");
}
