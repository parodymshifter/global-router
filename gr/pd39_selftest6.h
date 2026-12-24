// pd39_selftest6.h -- part 6 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// A staircase (0,1) -> (6,4) with 5 corners and minimum length 9 is
// replaced by a one-corner route of the same length: bends alone pay.
inline void testWlRecoveryRemovesCornersAtEqualLength() {
  const char *gr = "grid 12 8 2\nvertical capacity 0 4\nhorizontal capacity 4 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nnS 0 2 1\n5 15 1\n65 45 1\n0\n";
  Design d = parse("pd7route_selftest_stair.gr", gr);
  std::vector<RoutedNet> nets(1);
  nets[0].net = &d.nets[0];
  nets[0].segs = {{0, 1, 0, 2, 1, 0}, {2, 1, 0, 2, 2, 0}, {2, 2, 0, 4, 2, 0},
                  {4, 2, 0, 4, 3, 0}, {4, 3, 0, 6, 3, 0}, {6, 3, 0, 6, 4, 0}};
  prepareFor2DRefine(d, nets);
  WlSettings ws;
  WlReport r = wlRecover2D(d, nets, ws, false);
  std::map<std::pair<int, int>, int> o;
  for (const Seg &sg : nets[0].segs) {
    int bit = sg.y1 == sg.y2 ? 1 : 2;
    o[{sg.x1, sg.y1}] |= bit;
    o[{sg.x2, sg.y2}] |= bit;
  }
  int corners = 0;
  for (auto &[t, b] : o) {
    corners += b == 3;
  }
  check(r.wireBefore == 9 && r.wireAfter == 9, "length unchanged at the minimum 9");
  check(corners == 1, "corners 5 -> " + std::to_string(corners));
  check(segsConnected(nets[0].segs), "still connected");
}

inline void testParseWlSettings() {
  WlSettings w;
  std::string err;
  check(parseWlSettings(nullptr, nullptr, nullptr, nullptr, w, err) && w.enabled && w.passes == 4 && w.bend == 3.0 &&
            w.margin == 8,
        "defaults: on, 4 passes, bend 3, margin 8");
  check(parseWlSettings("0", "5", "2.5", "0", w, err) && !w.enabled && w.passes == 5 && w.bend == 2.5 && w.margin == 0,
        "explicit values parse exactly");
  check(!parseWlSettings("yes", nullptr, nullptr, nullptr, w, err) && !parseWlSettings(nullptr, "-1", nullptr, nullptr, w, err) &&
            !parseWlSettings(nullptr, nullptr, "-1", nullptr, w, err) && !parseWlSettings(nullptr, nullptr, "nan", nullptr, w, err),
        "bad flag, negative passes, negative or NaN bend rejected");
}

/// What a layer-assignment test's runs share.
struct LayerAssignSetup {
  const RoutingGrid &g;           ///< the grid (g)
  const RealLayerPlan &lp;        ///< the layer plan (lp)
  const std::vector<int> &viaCap; ///< the via capacity per layer pair
  const NetTree &t;               ///< the net's tree (t)
};

/// Assigns the row net with layer 0 half full, the pins' layers known (pins) or not.
inline bool assignPinRow(const LayerAssignSetup &s, bool pins, std::vector<int> &edgeLayer, std::vector<std::pair<int, int>> &ranges) {
  const auto &[g, lp, viaCap, t] = s;
  RealUsage ru(g);
  RealViaUsage rvu(g);
  for (int x = 0; x < 4; ++x) {
    ru.h[g.hIndex(x, 0, 0)] = 2;
  }
  std::vector<std::pair<int, int>> pr(t.nodes.size(), {-1, -1});
  for (size_t u = 0; u < t.nodes.size(); ++u) {
    if (t.nodes[u].y == 0 && (t.nodes[u].x == 0 || t.nodes[u].x == 4)) {
      pr[u] = {0, 0};
    }
  }
  int root = 0;
  return layerAssignDP({g, ru, rvu, viaCap, lp, 1, t, 1.0, nullptr, nullptr, nullptr,
                       true, pins ? &pr : nullptr}, {edgeLayer, root, ranges});
}

// Pin-aware layer assignment: a straight two-pin net on row 0 whose pins
// are on layer 0; horizontal layers 0 and 2, layer 0 half full, layer 2
// empty. Blind to pins, the nthu DP takes the emptier layer 2 (its fill
// tie-break) and the pins then need 2 vias each. With pin ranges the DP
// counts that and stays on layer 0: no via at either end.
inline void testPinAwareLayerAssignmentAvoidsPinStacks() {
  const char *gr = "grid 6 2 3\nvertical capacity 0 4 0\nhorizontal capacity 4 0 4\n"
                   "minimum width 1 1 1\nminimum spacing 1 1 1\nvia spacing 1 1 1\n0 0 10 10\n"
                   "num net 1\nnP 0 2 1\n5 5 1\n45 5 1\n0\n";
  Design d = parse("pd7route_selftest_pins.gr", gr);
  const RoutingGrid &g = d.grid;
  RealLayerPlan lp(g);
  std::vector<int> viaCap = viaCapacityPerLayerPair(g);
  NetTree legs, t;
  buildNetTree({{0, 0, 0, 4, 0, 0}}, legs);
  splitToUnitEdges(legs, t);
  std::vector<int> blind, aware;
  std::vector<std::pair<int, int>> rb, ra;
  const LayerAssignSetup setup{g, lp, viaCap, t};
  check(assignPinRow(setup, false, blind, rb) && assignPinRow(setup, true, aware, ra), "both DPs find assignments (sanity)");
  bool blindHigh = true, awareLow = true;
  for (size_t e = 0; e < t.edges.size(); ++e) {
    blindHigh = blindHigh && blind[e] == 2;
    awareLow = awareLow && aware[e] == 0;
  }
  check(blindHigh, "blind to pins: the emptier layer 2 (then 2 pin vias per end)");
  check(awareLow, "pin-aware: layer 0, where the pins are");
  int stacks = 0;
  for (auto &r : ra) {
    stacks += r.second - r.first;
  }
  check(stacks == 0, "pin-aware: no via stack anywhere on the net");
}

// pd8route: whole-net tree rebuild.
// shapeCost: tile edges + bend * corner tiles. An L of 3 + 2 tile edges has
// one corner: 5 + 3 * 1 = 8 at bend 3.
inline void testShapeCostCountsCornerTiles() {
  std::set<UnitEdge> l = unitEdgesOf({{0, 0, 0, 3, 0, 0}, {3, 0, 0, 3, 2, 0}});
  check(l.size() == 5 && std::abs(shapeCost(l, 3.0) - 8.0) < 1e-9, "L of 5 tile edges, 1 corner: cost 8 at bend 3");
  std::set<UnitEdge> straight = unitEdgesOf({{0, 0, 0, 5, 0, 0}});
  check(std::abs(shapeCost(straight, 3.0) - 5.0) < 1e-9, "straight 5: cost 5");
}

// A 3-pin net -- pins (0,0), (6,0), (3,4) -- wired as a wasteful tree:
// row 0 from 0 to 6, plus a separate staircase from (0,0) up to (3,4).
// Rebuild must replace it with a cheaper tree (a stub up from row 0),
// connected, covering all pins, charges consistent with usage.
inline void testRebuildReplacesAWastefulTree() {
  const char *gr = "grid 10 8 2\nvertical capacity 0 4\nhorizontal capacity 4 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nnR 0 3 1\n5 5 1\n65 5 1\n35 45 1\n0\n";
  Design d = parse("pd8route_selftest_rb.gr", gr);
  std::vector<RoutedNet> nets(1);
  nets[0].net = &d.nets[0];
  nets[0].segs = {{0, 0, 0, 6, 0, 0}, {0, 0, 0, 0, 1, 0}, {0, 1, 0, 1, 1, 0}, {1, 1, 0, 1, 2, 0},
                  {1, 2, 0, 2, 2, 0}, {2, 2, 0, 2, 3, 0}, {2, 3, 0, 3, 3, 0}, {3, 3, 0, 3, 4, 0}};
  prepareFor2DRefine(d, nets);
  double before = shapeCost(unitEdgesOf(nets[0].segs), 3.0);
  RebuildSettings rs;
  RebuildReport r = rebuild2D(d, nets, 3.0, rs, false);
  double after = shapeCost(unitEdgesOf(nets[0].segs), 3.0);
  check(r.rebuilt == 1 && after < before, "rebuilt, shape cost " + std::to_string(before) + " -> " + std::to_string(after));
  check(r.wireAfter == 10, "optimal: row 0 (6) + stub (4) = 10 tile edges (got " + std::to_string(r.wireAfter) + ")");
  check(segsConnected(nets[0].segs), "connected");
  Usage u = usageFromCharges(d.grid, nets);
  check(totalOverflow(d.grid, u) == 0, "no overflow");
}

// Already optimal: an L-shaped 2-pin net. Rebuild must keep it untouched
// (no strict gain), segs byte for byte.
inline void testRebuildKeepsAnOptimalTree() {
  const char *gr = "grid 10 8 2\nvertical capacity 0 4\nhorizontal capacity 4 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nnK 0 2 1\n5 5 1\n35 25 1\n0\n";
  Design d = parse("pd8route_selftest_keep.gr", gr);
  std::vector<RoutedNet> nets(1);
  nets[0].net = &d.nets[0];
  nets[0].segs = {{0, 0, 0, 3, 0, 0}, {3, 0, 0, 3, 2, 0}};
  prepareFor2DRefine(d, nets);
  std::vector<Seg> before = nets[0].segs;
  RebuildReport r = rebuild2D(d, nets, 3.0, RebuildSettings{}, false);
  bool same = nets[0].segs.size() == before.size();
  for (size_t i = 0; same && i < before.size(); ++i) {
    same = nets[0].segs[i].x1 == before[i].x1 && nets[0].segs[i].y1 == before[i].y1 &&
           nets[0].segs[i].x2 == before[i].x2 && nets[0].segs[i].y2 == before[i].y2;
  }
  check(r.rebuilt == 0 && same, "optimal L: not rebuilt, segs unchanged");
}

// pd9route: search-stage piece reroutes still clear the detour-only
// fixture (three nets on a one-net row) under present-demand pricing and
// keep, with every net connected; and PD9ROUTE_STOP_AT ends the slow tier
// once overflow is at or below it (a huge threshold: stop after slow
// round 0, so fewer rounds than without it).
inline void testSlowPiecesAndStopAt() {
  const char *gr = "grid 8 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 3\nnA 0 2 1\n5 15 1\n75 15 1\nnB 1 2 1\n5 15 1\n75 15 1\n"
                   "nC 2 2 1\n5 15 1\n75 15 1\n0\n";
  Design d = parse("pd9route_selftest_detour.gr", gr);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  RunReport rep = route(d, {10, 20, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0}, true, true,
                        true, 8, BoxGrowth{}, cs, AcceptMode::kKeep, true, -1});
  bool connected = rep.nets.size() == 3;
  for (const RoutedNet &rn : rep.nets) {
    connected = connected && segsConnected(rn.segs);
  }
  check(rep.bestOverflow == 0 && connected, "slow-tier pieces + keep: zero 2D overflow, every net connected");
  // Stop-at needs a run that cannot converge: the same three nets on a
  // single row (no room to detour), so keep mode runs every slow round.
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  Design d2 = parse("pd9route_selftest_row.gr", row);
  RunReport full = route(d2, {1, 20, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0}, true, true,
                         true, 8, BoxGrowth{}, cs, AcceptMode::kKeep, false, -1});
  Design d3 = parse("pd9route_selftest_row.gr", row);
  RunReport early = route(d3, {1, 20, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0}, true, true,
                          true, 8, BoxGrowth{}, cs, AcceptMode::kKeep, false, 1000000});
  check(!full.convergedToZero && full.roundsRun == 21, "without a threshold: 1 fast + all 20 slow rounds (" +
                                                           std::to_string(full.roundsRun) + ")");
  check(early.roundsRun == 2, "threshold above the overflow: stops after slow round 0 (" +
                                  std::to_string(early.roundsRun) + " rounds)");
}

/// Fills the edges from x = 4 on every row but row 1.
inline void fillOtherRows(const RoutingGrid &g, Usage &u) {
  for (int y = 0; y < g.ny; ++y) {
    if (y != 1) {
      u.h[g.hIndex(4, y, 0)] = u.capH[g.hIndex(4, y, 0)];
    }
  }
}

/// One pattern-first reroute of the L net, with only its own row blocked at x = 4 or every row (blockRows).
inline void checkPatternFirst(bool blockRows) {
  std::string gr = "grid 12 5 2\nvertical capacity 0 4\nhorizontal capacity 4 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 1\nnL 0 2 1\n5 15 1\n85 35 1\n0\n";
  Design d = parse("pd10route_selftest_l.gr", gr.c_str());
  const RoutingGrid &g = d.grid;
  std::vector<RoutedNet> nets(1);
  nets[0].net = &d.nets[0];
  nets[0].segs = {{0, 1, 0, 8, 1, 0}, {8, 1, 0, 8, 3, 0}};
  prepareFor2DRefine(d, nets);
  Usage u = usageFromCharges(g, nets);
  size_t hot = g.hIndex(4, 1, 0);
  u.h[hot] += u.capH[hot];
  if (blockRows) {
    fillOtherRows(g, u);
  }
  Prices pr(g);
  pr.model = CostModel::kRefine;
  pr.live = &u;
  LayerPlan lp(g);
  SearchRegion region;
  patternFirst = true;
  PieceStats ps = rerouteNetPieces({g, u, pr, lp, region}, nets[0], 10, AcceptMode::kKeep, nullptr);
  patternFirst = false;
  check(ps.ok && ps.pieces == 1 && ps.patterned == (blockRows ? 0 : 1),
        blockRows ? "every L/Z shape blocked: the maze search takes over" : "a fitting L exists: rerouted by pattern, no maze");
  if (!blockRows) {
    check(!usesRowEdge(nets[0], 4, 1) && segsConnected(nets[0].segs), "avoids the full edge; net still connected");
    check(totalOverflow(g, u) == 0, "no overflow left");
  }
}

// pd10route: pattern-first piece reroutes. A 2-pin net (0,1) -> (8,3)
// wired as the L along row 1 then up column 8, with row 1's tile edge
// (4,1)-(5,1) full: the other L (up column 0, along row 3) fits, so the
// piece is rerouted by a pattern -- no maze -- avoids the full edge, and
// the net stays connected. With the (4,y)-(5,y) edge full on every row, no
// L or Z shape can cross x = 4..5, and the maze search takes over.
// (Endpoints on one row admit only the straight shape, NTHU's monotonic
// routing likewise -- a piece along a blocked row always goes to the maze.)
inline void testPatternFirstPieceReroute() {
  for (int blockRows = 0; blockRows < 2; ++blockRows) {
    checkPatternFirst(blockRows != 0);
  }
}

// pd11route: the batched pattern stage. Two nets with identical corner
// pins (0,0) -> (5,3) on a grid whose tile edges hold one net each: the
// only zero-overflow answer is one net on each L. The stage (CPU backend,
// run through route() with no slow rounds) must find it -- the two pieces'
// boxes overlap, so they land in different color batches and the second
// sees the first's usage -- and leave both nets connected.
inline void testPatternStageSeparatesTwoNetsOntoTheTwoLs() {
  const char *gr = "grid 8 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 2\nnA 0 2 1\n5 5 1\n55 35 1\nnB 1 2 1\n5 5 1\n55 35 1\n0\n";
  Design d = parse("pd11route_selftest_ls.gr", gr);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  PatternStageSettings ps;
  RunReport rep = route(d, {60, 0, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0}, true, true, true,
                        8, BoxGrowth{}, cs, AcceptMode::kKeep, false, -1, &ps});
  check(rep.bestOverflow == 0, "pattern stage alone: zero 2D overflow (got " + std::to_string(rep.bestOverflow) + ")");
  bool connected = rep.nets.size() == 2;
  for (const RoutedNet &rn : rep.nets) {
    connected = connected && segsConnected(rn.segs);
  }
  check(connected, "both nets connected");
  std::set<std::pair<bool, std::pair<int, int>>> a, b;
  for (const ChargeRecord &c : rep.nets[0].charges) {
    a.insert({c.horizontal, {c.cross, c.a}});
  }
  for (const ChargeRecord &c : rep.nets[1].charges) {
    b.insert({c.horizontal, {c.cross, c.a}});
  }
  bool disjoint = true;
  for (auto &e : a) {
    disjoint = disjoint && !b.count(e);
  }
  check(disjoint && a.size() == 8 && b.size() == 8, "the two nets take the two disjoint 8-edge Ls");
}

// pd12route: the plateau rule itself, then both stages on a fixture that
// cannot improve (three nets on a one-row grid with room for one: every
// round leaves overflow exactly where it was) -- without the rule each runs
// its whole budget; with window N it stops after exactly N rounds, keeping
// the same (best) state -- and on the three-nets-on-one-row fixture that
// can reach zero, where the rule must not cut the stage short.
// testPlateauStop, part 1: the next statements of the test
template <class T0> void testPlateauStopPart1(T0 &h) {
  check(!plateauReached(h, 0, 0.01), "window 0: never stops");
  check(!plateauReached(h, 3, 0.01), "window 3 after 3 rounds: 100 -> 89 is a real gain, continue");
  check(!plateauReached({100, 90, 89}, 2, 0.01),
        "window 2: 100 -> 89 gains 11 >= max(1, 1% of 100) = 1, continue");
  check(!plateauReached(h, 2, 0.01), "window 2: 90 -> 89 gains 1 = the 1-unit floor, continue");
  check(plateauReached({100, 90, 89, 89, 89}, 2, 0.01), "window 2: 89 -> 89, no gain, stop");
  check(plateauReached({100, 100, 100}, 2, 0.0), "gain 0 still needs 1 unit: flat for 2 rounds stops");
  check(!plateauReached({100, 100, 99}, 2, 0.0), "gain 0: one unit in the window is enough to continue");
  check(plateauReached({1000, 995, 990}, 2, 0.02) && !plateauReached({1000, 990, 980}, 2, 0.02),
        "gain 2%: 1000 -> 990 (1%) stops, 1000 -> 980 (2%) continues");
  check(!plateauReached({5}, 1, 0.5), "no rounds run yet: never stops");
  check(plateauReached({100, 100, 100}, 2, 0.0, 100) && !plateauReached({100, 100, 100}, 2, 0.0, 101),
        "floor: a flat best of 100 stops with floor 100, not with floor 101");
}

/// One run of a 2D stage on the stuck fixture: rounds run, best overflow, whether the plateau rule stopped it, and the
/// overflow its returned nets really carry.
struct StuckRun {
  int run = -1; ///< rounds run
  long long after = 0; ///< the best overflow, after the stage
  bool plateaued = false; ///< whether the plateau rule stopped it (plateaued)
  long long carried = 0; ///< the overflow the returned nets carry
};

/// The three runs of testPlateauStop: no window, window 5 with the floor at the stuck overflow, and one above it.
struct StuckRuns {
  StuckRun full, stop, floorAbove; ///< the three runs: the full one, the stopped one, and the one with its floor above
};

/// Runs a stage on a fresh copy of the stuck fixture without the plateau rule, with it, and with it out of reach.
template <class T0, class T1, class Settings, class Stage>
StuckRuns stuckRuns(T0 &row, T1 &stuck, Settings rs, long long start, Stage stage) {
  auto runOnce = [&] {
    Design d = parse("pd12route_selftest_stuck.gr", row);
    std::vector<RoutedNet> nets = stuck(d);
    StuckRun out = stage(d, nets, rs);
    out.carried = totalOverflow(d.grid, usageFromCharges(d.grid, nets));
    return out;
  };
  StuckRuns r;
  r.full = runOnce();
  rs.plateau = 5;
  rs.plateauMin = start; // the stuck overflow itself: the rule applies
  r.stop = runOnce();
  rs.plateauMin = start + 1; // above it: the rule never applies
  r.floorAbove = runOnce();
  return r;
}

/// The stuck fixture through the region stage or the refinement, by pieces or whole nets, with and without the plateau stop.
template <class Row, class Stuck> StuckRuns stuckStageRuns(const Row &row, Stuck &stuck, long long start, bool regionStage, bool pieces) {
  if (regionStage) {
    RegionSettings rs;
    rs.enabled = true;
    rs.pieces = pieces;
    rs.rounds = 40;
    return stuckRuns(row, stuck, rs, start, [](Design &d, std::vector<RoutedNet> &n, const RegionSettings &s) {
      const RegionReport rep = regionNegotiate(d, n, s, false);
      return StuckRun{rep.roundsRun, rep.after, rep.plateaued};
    });
  }
  RefineSettings rs;
  rs.pieces = pieces;
  rs.iters = 40;
  return stuckRuns(row, stuck, rs, start, [](Design &d, std::vector<RoutedNet> &n, const RefineSettings &s) {
    const RefineReport rep = refine2D(d, n, s, false);
    return StuckRun{rep.itersRun, rep.after, rep.plateaued};
  });
}

/// One stage's plateau stop on the stuck fixture: when it stops, and that the result is the same.
template <class Row, class Stuck> void checkStuckStage(const Row &row, Stuck &stuck, bool regionStage, bool pieces) {
  std::string name = std::string(regionStage ? "region" : "refinement") + (pieces ? " (pieces)" : " (whole nets)");
  Design d1 = parse("pd12route_selftest_stuck.gr", row);
  long long start = totalOverflow(d1.grid, usageFromCharges(d1.grid, stuck(d1)));
  const StuckRuns r = stuckStageRuns(row, stuck, start, regionStage, pieces);
  check(start > 0 && r.full.run == 40 && !r.full.plateaued,
        name + ", stuck fixture, no window: runs all 40 rounds (" + std::to_string(r.full.run) + ")");
  check(r.stop.run == 5 && r.stop.plateaued, name + ", window 5, floor = the stuck overflow " + std::to_string(start) +
                                    ": stops after exactly 5 rounds (" + std::to_string(r.stop.run) + ")");
  check(r.floorAbove.run == 40, name + ", window 5, floor one above it: runs all 40 rounds (" +
                                 std::to_string(r.floorAbove.run) + ")");
  check(r.stop.after == r.full.after && r.stop.after == r.stop.carried,
        name + ": same best overflow either way, and the returned nets really carry it");
}

// testPlateauStop, part 2: the next statements of the test
template <class T0, class T1> void testPlateauStopPart2(T0 &row, T1 &stuck) {
  for (int stage = 0; stage < 2; ++stage) {
    for (int pieces = 0; pieces < 2; ++pieces) {
      checkStuckStage(row, stuck, stage == 0, pieces != 0);
    }
  }
}

// testPlateauStop, part 3: the next statements of the test
template <class T0, class T1> void testPlateauStopPart3(T0 &dz, T1 &nz) {
  for (int i = 0; i < 3; ++i) {
    nz[i].net = &dz.nets[i];
    nz[i].segs = {{0, 1, 0, 7, 1, 0}};
  }
  prepareFor2DRefine(dz, nz);
}

// testPlateauStop, part 4: the next statements of the test
template <class T0> void testPlateauStopPart4(T0 &rz) {
  rz.enabled = true;
  rz.plateau = 3;
}

// testPlateauStop, part 5: the next statements of the test
template <class T0> void testPlateauStopPart5(T0 &rr) {
  check(rr.after == 0 && !rr.plateaued, "solvable fixture with window 3: region still reaches zero (" +
                                             std::to_string(rr.after) + " after " + std::to_string(rr.roundsRun) +
                                             " rounds)");
}

// testPlateauStop, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testPlateauStopPart6(T0 &rw, T1 &fw, T2 &gf, T3 &mn, T4 &err) {
  check(parsePlateauSettings({"50", "10", "2.5", "1000"}, rw, fw, gf, mn, err) && rw == 50 && fw == 10 &&
            gf == 0.025 && mn == 1000,
        "plateau settings parse exactly (percent -> fraction)");
  rw = 7;
  check(parsePlateauSettings({nullptr, nullptr, nullptr, nullptr}, rw, fw, gf, mn, err) && rw == 7 && mn == 1000,
        "unset values leave the defaults alone");
  check(!parsePlateauSettings({"-1", nullptr, nullptr, nullptr}, rw, fw, gf, mn, err) &&
            !parsePlateauSettings({nullptr, "x", nullptr, nullptr}, rw, fw, gf, mn, err) &&
            !parsePlateauSettings({nullptr, nullptr, "101", nullptr}, rw, fw, gf, mn, err) &&
            !parsePlateauSettings({nullptr, nullptr, "-0.5", nullptr}, rw, fw, gf, mn, err) &&
            !parsePlateauSettings({nullptr, nullptr, nullptr, "-3"}, rw, fw, gf, mn, err),
        "negative or non-numeric windows or floor, gain outside [0, 100] rejected");
}

inline void testPlateauStop() {
  std::vector<long long> h{100, 90, 89, 89};
  testPlateauStopPart1(h);
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  auto stuck = [&](Design &d) {
    std::vector<RoutedNet> nets = rowNets(d, 0);
    return nets;
  };
  testPlateauStopPart2(row, stuck);
  Design dz = parse("pd12route_selftest_row.gr", kThreeOnOneRowGr);
  std::vector<RoutedNet> nz(3);
  testPlateauStopPart3(dz, nz);
  RegionSettings rz;
  testPlateauStopPart4(rz);
  RegionReport rr = regionNegotiate(dz, nz, rz, false);
  testPlateauStopPart5(rr);
  int rw = 0, fw = 0;
  double gf = 0.01;
  long long mn = 0;
  std::string err;
  testPlateauStopPart6(rw, fw, gf, mn, err);
}

/// The last margin and the overflow after 40 rounds of one stage on the stuck fixture, its box capped at 20 or not.
inline std::pair<int, long long> marginRun(const char *row, bool regionStage, bool capped) {
  Design d = parse("pd13route_selftest_stuck.gr", row);
  std::vector<RoutedNet> nets = rowNets(d, 0);
  if (regionStage) {
    RegionSettings rs;
    rs.enabled = true;
    rs.rounds = 40;
    rs.boxCap = capped ? 20 : 0;
    RegionReport rr = regionNegotiate(d, nets, rs, false);
    return {rr.lastMargin, rr.after};
  }
  RefineSettings rs;
  rs.iters = 40;
  rs.boxCap = capped ? 20 : 0;
  RefineReport fr = refine2D(d, nets, rs, false);
  return {fr.lastMargin, fr.after};
}

/// One stage's margin with and without a cap of 20.
inline void checkMarginCap(const char *row, bool regionStage) {
  const auto open = marginRun(row, regionStage, false), capped = marginRun(row, regionStage, true);
  std::string name = regionStage ? "region" : "refinement";
  int uncappedWant = regionStage ? 88 : 595;
  check(open.first == uncappedWant, name + " uncapped: last margin " + std::to_string(open.first) + " (want " +
                                          std::to_string(uncappedWant) + ")");
  check(capped.first == 20, name + " with cap 20: last margin " + std::to_string(capped.first));
  check(open.second == capped.second, name + ": same best overflow capped and uncapped on a fixture with no detour");
}

// pd13route: the margin formula and its cap, then both stages on the stuck
// fixture (each stage reports the margin of its last round): 40 rounds grow the region margin 10 + 2r to 88 and the
// refinement margin 10 + 15i to 595 uncapped; with a cap of 20 neither
// goes past 20, and the best overflow is unchanged (the fixture has no
// detour at any margin).
inline void testStageMarginCap() {
  check(stageMargin(10, 2, 0, 0) == 10 && stageMargin(10, 2, 499, 0) == 1008,
        "uncapped: 10 + 2r, 1008 by round 499");
  check(stageMargin(10, 2, 499, 200) == 200 && stageMargin(10, 2, 94, 200) == 198 && stageMargin(10, 2, 95, 200) == 200,
        "cap 200: follows 10 + 2r up to round 94 (198), 200 from round 95 on");
  check(stageMargin(10, 0, 1000000, 5) == 5 && stageMargin(300, 5, 0, 200) == 200,
        "a cap below the starting margin still caps it");
  check(stageMargin(10, 1000000, 1000000, 0) == std::numeric_limits<int>::max(),
        "a huge uncapped product saturates instead of wrapping");
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  for (int stage = 0; stage < 2; ++stage) {
    checkMarginCap(row, stage == 0);
  }
  int rc = 7, fc = 9;
  std::string err;
  check(parseBoxCaps("200", "150", rc, fc, err) && rc == 200 && fc == 150, "box caps parse exactly");
  check(parseBoxCaps(nullptr, nullptr, rc, fc, err) && rc == 200 && fc == 150, "unset caps leave values alone");
  check(!parseBoxCaps("-1", nullptr, rc, fc, err) && !parseBoxCaps(nullptr, "big", rc, fc, err),
        "negative or non-numeric caps rejected");
}

// Part 168: PD39ROUTE_REFINE_STOP. On the stuck one-row fixture (no gain is possible) refinement stops after W
// iterations without gain and returns what all 40 iterations return; with the best at or above the floor the rule
// does not act; on the clearing fixture it changes nothing. The gain trace: no gain -> -1, else the last one.
// Part 213: PD39ROUTE_REFINE_KEEP_ABOVE -- off (0) leaves the configured acceptance; at or above N a revert stage
// keeps; below N it stays revert; a keep stage stays keep.
inline void testRefineKeepAbove() {
  RefineSettings rs;
  rs.accept = AcceptMode::kRevert;
  bool ok = refineAcceptFor(rs, 1000000) == AcceptMode::kRevert;
  rs.keepAbove = 1000;
  ok = ok && refineAcceptFor(rs, 1000) == AcceptMode::kKeep && refineAcceptFor(rs, 33000) == AcceptMode::kKeep &&
       refineAcceptFor(rs, 999) == AcceptMode::kRevert && refineAcceptFor(rs, 0) == AcceptMode::kRevert;
  rs.accept = AcceptMode::kKeep;
  ok = ok && refineAcceptFor(rs, 5) == AcceptMode::kKeep;
  check(ok, "refine keep-above: off leaves revert; >= N keeps, < N reverts; keep stays keep");
}

/// Refines three nets wired along row y, up to 40 iterations with this low stop and floor; their routes.
inline std::vector<std::vector<Seg>> lowStopRun(const char *name, const char *text, int y, int lowStop, long long floor, RefineReport &rr) {
  Design d = parse(name, text);
  std::vector<RoutedNet> nets(3);
  for (int i = 0; i < 3; ++i) {
    nets[i].net = &d.nets[i];
    nets[i].segs = {{0, y, 0, 7, y, 0}};
  }
  prepareFor2DRefine(d, nets);
  RefineSettings rs;
  rs.iters = 40;
  rs.accept = AcceptMode::kRevert;
  rs.lowStop = lowStop;
  rs.plateauMin = floor;
  rr = refine2D(d, nets, rs, false);
  std::vector<std::vector<Seg>> out;
  for (const RoutedNet &rn : nets) {
    out.push_back(rn.segs);
  }
  return out;
}

inline void testRefineLowStop() {
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  const auto &same = sameSegLists;
  RefineReport full, stop, above;
  const auto sFull = lowStopRun("pd39route_selftest_lowstop.gr", row, 0, 0, 1000, full);
  const auto sStop = lowStopRun("pd39route_selftest_lowstop.gr", row, 0, 5, 1000, stop);
  const auto sAbove = lowStopRun("pd39route_selftest_lowstop.gr", row, 0, 5, 0, above);
  check(full.itersRun == 40 && full.after == full.before && full.lastGain == -1 && !full.lowStopped,
        "stuck fixture, no stop: all 40 iterations, no gain (trace: last gain -1)");
  check(stop.itersRun == 5 && stop.lowStopped && stop.after == full.after && same(sFull, sStop),
        "PD39ROUTE_REFINE_STOP 5 below the floor: stops after 5 iterations without gain, the same routes as 40");
  check(above.itersRun == 40 && !above.lowStopped, "PD39ROUTE_REFINE_STOP does not act at or above the floor");
  RefineReport cFull, cStop;
  const auto tFull = lowStopRun("pd39route_selftest_lowstop_clear.gr", kThreeOnOneRowGr, 1, 0, 1000, cFull);
  const auto tStop = lowStopRun("pd39route_selftest_lowstop_clear.gr", kThreeOnOneRowGr, 1, 1, 1000, cStop);
  check(cFull.after == 0 && cFull.lastGain >= 0 && cStop.after == 0 && !cStop.lowStopped && same(tFull, tStop),
        "clearing fixture: PD39ROUTE_REFINE_STOP 1 changes nothing (trace: last gain at iteration " +
            std::to_string(cFull.lastGain) + ")");
}

// pd14route: the work-gated rule itself, the expansion counter, and the
// region stage on the stuck fixture: no window -> all 40 rounds; window 5
// with a work threshold the rounds clear -> exactly 5; the same window with
// a threshold above the work actually done -> all 40.
// testWorkGatedPlateau, part 1: the next statements of the test
template <class T0, class T1> void testWorkGatedPlateauPart1(T0 &flat, T1 &pops) {
  check(!workGatedPlateau(flat, pops, 0, 0, 0.01), "window 0: never stops");
  check(workGatedPlateau(flat, pops, 3, 30, 0.01) && !workGatedPlateau(flat, pops, 3, 31, 0.01),
        "flat for 3 rounds: stops when those rounds did >= 30 expansions, not when 31 are required");
  check(!workGatedPlateau({100, 90, 80, 70}, pops, 3, 0, 0.01), "still improving: never stops, however much work");
  check(!workGatedPlateau(flat, {0, 10, 20}, 3, 0, 0.01), "mismatched histories: never stops");
}

// testWorkGatedPlateauLambdaRunRegion: the body of the helper runRegion of testWorkGatedPlateau.
template <class T0> auto testWorkGatedPlateauLambdaRunRegion(T0 &row, int window, long long popsNeeded) {
  Design d = parse("pd14route_selftest_stuck.gr", row);
  std::vector<RoutedNet> nets = rowNets(d, 0);
  RegionSettings rs;
  rs.enabled = true;
  rs.rounds = 40;
  rs.costWindow = window;
  rs.costPops = popsNeeded;
  return regionNegotiate(d, nets, rs, false);
}

// testWorkGatedPlateau, part 2: the next statements of the test
template <class T0, class T1> void testWorkGatedPlateauPart2(T0 &full, T1 &again) {
  check(full.roundsRun == 40 && !full.costStopped && full.pops > 0,
        "no window: all 40 rounds, " + std::to_string(full.pops) + " expansions counted");
  check(again.pops == full.pops, "the expansion count is deterministic (same fixture, same count)");
}

// testWorkGatedPlateau, part 3: the next statements of the test
template <class T0, class T1> void testWorkGatedPlateauPart3(T0 &full, T1 &stop) {
  check(stop.roundsRun == 5 && stop.costStopped && stop.after == full.after,
        "window 5, threshold = the work of 5 rounds: stops after exactly 5, same best (" +
            std::to_string(stop.roundsRun) + " rounds)");
}

// testWorkGatedPlateau, part 4: the next statements of the test
template <class T0, class T1, class T2> void testWorkGatedPlateauPart4(T0 &row, T1 &full, T2 &cheap) {
  check(cheap.roundsRun == 40 && !cheap.costStopped,
        "window 5, threshold above all the work done: all 40 rounds (" + std::to_string(cheap.roundsRun) + ")");
  { // Part 199: the same stop counted in reroutes (the fixture reroutes its 3 nets every round)
    auto runReroutes = [&](long long n) {
      Design d = parse("pd14route_selftest_stuck.gr", row);
      std::vector<RoutedNet> nets = rowNets(d, 0);
      RegionSettings rs;
      rs.enabled = true;
      rs.rounds = 40;
      rs.costWindow = 5;
      rs.costPops = full.pops + 1; // the expansion rule cannot fire
      rs.costReroutes = n;
      return regionNegotiate(d, nets, rs, false);
    };
    RegionReport few = runReroutes(1), many = runReroutes(1000000);
    check(few.roundsRun == 5 && few.costStopped && few.after == full.after && many.roundsRun == 40 && !many.costStopped,
          "work-gated stop counted in reroutes: window 5 at >= 1 reroute stops after 5 rounds (" +
              std::to_string(few.roundsRun) + "), at a million never (" + std::to_string(many.roundsRun) + ")");
  }
}

// testWorkGatedPlateau, part 5: pd38route: the threshold scaled to the design (PD38ROUTE_REGION_COST_REL).
template <class T0, class T1, class T2, class T3, class T4, class T5> void testWorkGatedPlateauPart5(T0 &runRegion, T1 &full, T2 &perWindow, T3 &w, T4 &p, T5 &err) {
  check(parseCostPlateau("100", "2000000000", w, p, err) && w == 100 && p == 2000000000LL,
        "work-gated settings parse exactly");
  // pd38route: the threshold scaled to the design (PD38ROUTE_REGION_COST_REL).
  check(relativeCostPops(32000000000LL, 0.0, 5) == 32000000000LL, "relative scale off: the absolute threshold");
  check(relativeCostPops(32000000000LL, 10.0, 150000) == 1500000,
        "small design: 10 x 150000 expansions before = 1.5M, below the absolute threshold");
  check(relativeCostPops(32000000000LL, 10.0, 8000000000LL) == 32000000000LL,
        "large design: 10 x 8e9 is above the absolute threshold, which stays");
  check(relativeCostPops(32000000000LL, 10.0, 0) == 0, "no search before the region stage: threshold 0");
  check(relativeCostPops(0, 4.0, 25) == 100, "no absolute threshold: the scaled one alone");
  check(relativeCostPops(0, 1.0e6, 9000000000000000000LL) == std::numeric_limits<long long>::max(),
        "a huge product saturates instead of overflowing");
  check(relativeCostPops(500, 2.0, -7) == 0, "a negative count is treated as 0");
  {
    // The scaled threshold drives the same stop: the stuck fixture's 40 rounds
    // with `before` = a quarter of a window's work and F = 4 stop after 5.
    RegionReport rel = runRegion(5, relativeCostPops(full.pops + 1, 4.0, perWindow / 4));
    check(rel.roundsRun == 5 && rel.costStopped && rel.after == full.after,
          "scaled threshold (4 x a quarter window) stops the stuck fixture after 5 rounds, same best");
  }
}

// testWorkGatedPlateau, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3> void testWorkGatedPlateauPart6(T0 &w, T1 &p, T2 &err, T3 &rel) {
  check(parseCostRel(nullptr, rel, err) && rel == 3.0, "unset relative scale leaves the value");
  check(parseCostRel("10", rel, err) && rel == 10.0 && parseCostRel("0.5", rel, err) && rel == 0.5,
        "relative scale parses");
  check(!parseCostRel("-1", rel, err) && !parseCostRel("x", rel, err) && !parseCostRel("nan", rel, err) &&
            !parseCostRel("1e7", rel, err),
        "negative, non-numeric, NaN or huge relative scale rejected");
  check(parseCostPlateau(nullptr, nullptr, w, p, err) && w == 100, "unset settings leave values alone");
  check(!parseCostPlateau("-1", nullptr, w, p, err) && !parseCostPlateau(nullptr, "lots", w, p, err),
        "negative or non-numeric settings rejected");
}

inline void testWorkGatedPlateau() {
  std::vector<long long> flat{100, 100, 100, 100}, pops{0, 10, 20, 30};
  testWorkGatedPlateauPart1(flat, pops);
  const char *row = "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                    "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                    "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                    "nC 2 2 1\n5 5 1\n75 5 1\n0\n";
  auto runRegion = [&](int window, long long popsNeeded) { return testWorkGatedPlateauLambdaRunRegion(row, window, popsNeeded); };
  RegionReport full = runRegion(0, 0);
  RegionReport again = runRegion(0, 0);
  testWorkGatedPlateauPart2(full, again);
  long long perWindow = full.pops / 8; // 5 of 40 identical rounds
  RegionReport stop = runRegion(5, perWindow);
  testWorkGatedPlateauPart3(full, stop);
  RegionReport cheap = runRegion(5, full.pops + 1);
  testWorkGatedPlateauPart4(row, full, cheap);
  int w = 7;
  long long p = 9;
  std::string err;
  testWorkGatedPlateauPart5(runRegion, full, perWindow, w, p, err);
  double rel = 3.0;
  testWorkGatedPlateauPart6(w, p, err, rel);
}

// pd15route: the detour statistics on hand-built nets. Net A: pins (0,0),
// (3,0), wire straight along row 0 -> wire 3 = MST 3. Net B: pins (0,2),
// (2,2), wired up to row 4 and back (0,2)-(0,4)-(2,4)-(2,2) -> wire 6, MST
// 2, > 1.5x. Net C: three pins at (5,0), (7,0), (5,0) again -> MST counts
// distinct tiles: 2. A giant net is skipped.
inline void testDetourStats() {
  std::vector<RoutedNet> nets(4);
  nets[0].pts = {{0, 0}, {3, 0}};
  nets[0].charges = {{true, 0, 0, 3, 0, 1}};
  nets[1].pts = {{0, 2}, {2, 2}};
  nets[1].charges = {{false, 0, 2, 4, 0, 1}, {true, 4, 0, 2, 0, 1}, {false, 2, 2, 4, 0, 1}};
  nets[2].pts = {{5, 0}, {7, 0}, {5, 0}};
  nets[2].charges = {{true, 0, 5, 7, 0, 1}};
  nets[3].pts = {{0, 0}, {9, 9}};
  nets[3].giant = true;
  nets[3].charges = {{true, 0, 0, 9, 0, 1}};
  DetourStats st = detourStats(nets);
  check(st.nets == 3 && st.wire == 3 + 6 + 2 && st.mst == 3 + 2 + 2,
        "wire 11, pin-tile MST 7 over the three non-giant nets (got " + std::to_string(st.wire) + ", " +
            std::to_string(st.mst) + ")");
  check(st.netsHigh == 1 && st.excessHigh == 4, "one net over 1.5x its MST, carrying all 4 of the excess");
  check(pinTileMst({{0, 0}, {4, 0}, {4, 3}, {0, 3}}) == 10 && pinTileMst({{1, 1}, {1, 1}}) == 0,
        "MST of a 4 x 3 rectangle's corners 10; duplicate pins cost nothing");
}

/// Builds the reclaim fixture: net A the long way round, with or without net B along row 1.
inline void buildReclaimRow(bool withB, Design &d, std::vector<RoutedNet> &nets) {
  d = parse("pd16route_selftest_row.gr", kThreeOnOneRowGr);
  nets.assign(withB ? 2 : 1, RoutedNet{});
  nets[0].net = &d.nets[0];
  nets[0].segs = {{0, 1, 0, 0, 0, 0}, {0, 0, 0, 7, 0, 0}, {7, 0, 0, 7, 1, 0}};
  if (withB) {
    nets[1].net = &d.nets[1];
    nets[1].segs = {{0, 1, 0, 7, 1, 0}};
  }
  prepareFor2DRefine(d, nets);
}

/// The reclaim settings parse exactly and refuse bad values.
inline void checkReclaimSettingsParse() {
  ReclaimSettings p;
  std::string err;
  check(parseReclaimSettings({"1", "2", "6", "0", "24", "3"}, p, err) && p.enabled && p.ratio == 2 && p.minExcess == 6 &&
            p.mu == 0 && p.margin == 24 && p.passes == 3,
        "reclaim settings parse exactly");
  check(!parseReclaimSettings({"yes", nullptr, nullptr, nullptr, nullptr, nullptr}, p, err) &&
            !parseReclaimSettings({nullptr, "1", nullptr, nullptr, nullptr, nullptr}, p, err) &&
            !parseReclaimSettings({nullptr, nullptr, nullptr, "-1", nullptr, nullptr}, p, err) &&
            !parseReclaimSettings({nullptr, nullptr, nullptr, nullptr, "0", nullptr}, p, err) &&
            !parseReclaimSettings({nullptr, nullptr, nullptr, nullptr, nullptr, "0"}, p, err),
        "bad flag, ratio <= 1, negative mu, margin 0, passes 0 rejected");
}

// pd16route: the reclaim pass. On the 8 x 3 one-track fixture, net A runs
// (0,1) -> (7,1) the long way: down to row 0, along it, back up (wire 9,
// MST 7; ratio 1.2 and minimum excess 2 for this small case). With row 1
// free the pass reroutes it straight (wire 7) and keeps
// it. With net B occupying row 1 end to end (row 1 then has no room), A's
// straight route would overflow every edge, so A is left as it was (the
// search prefers its detour, and a shorter route that overflows is not worth
// it at mu 8). A net within the ratio is never a candidate.
inline void testDetourReclaim() {
  Design d1;
  std::vector<RoutedNet> n1;
  buildReclaimRow(false, d1, n1);
  check(netWire(n1[0]) == 9 && pinTileMst(n1[0].pts) == 7, "fixture: A's wire 9 against an MST of 7");
  ReclaimSettings rs;
  rs.enabled = true;
  rs.ratio = 1.2; // 9 / 7 = 1.29: a candidate at 1.2 (not at the default 1.5)
  rs.minExcess = 2;
  ReclaimReport r1 = reclaimDetours(d1, n1, rs);
  check(r1.candidates == 1 && r1.kept == 1 && netWire(n1[0]) == 7 && segsConnected(n1[0].segs),
        "row 1 free: A rerouted straight (wire 7), kept, still connected (wire " + std::to_string(netWire(n1[0])) + ")");
  check(r1.overflowBefore == 0 && r1.overflowAfter == 0, "no overflow before or after");
  Design d2;
  std::vector<RoutedNet> n2;
  buildReclaimRow(true, d2, n2);
  ReclaimReport r2 = reclaimDetours(d2, n2, rs);
  check(r2.candidates == 1 && r2.kept == 0 && netWire(n2[0]) == 9 && r2.overflowAfter == r2.overflowBefore,
        "row 1 full: A left as it was, overflow unchanged (kept " + std::to_string(r2.kept) + ")");
  Design d3;
  std::vector<RoutedNet> n3;
  buildReclaimRow(false, d3, n3);
  ReclaimSettings loose = rs;
  loose.ratio = 1.4; // 9 > 1.4 * 7 = 9.8? no
  ReclaimReport r3 = reclaimDetours(d3, n3, loose);
  check(r3.candidates == 0 && netWire(n3[0]) == 9, "ratio 1.4: 9 is not > 9.8, A is not a candidate");
  checkReclaimSettingsParse();
}

// pd17route: on a 16 x 5 one-track grid, nets A (x 0-5) and D (x 10-15)
// each run row 1 the long way (down to row 0 and back: wire 7, MST 5),
// while B and C share row 3 from x 10 to 15, overflowing it. With avoid
// off both A and D are rerouted straight; with avoid 2, D (its tiles 2 rows
// from the overflow) is skipped and only A is rerouted; with avoid 1 both
// are rerouted again (row 1 is 2 rows from row 3).
inline void testReclaimAvoidsOverflow() {
  const char *gr = kDetourGr;
  auto run = [&](int avoid, long long &avoided, long long &wireA, long long &wireD, long long &ovBefore) {
    Design d = parse("pd17route_selftest_avoid.gr", gr);
    std::vector<RoutedNet> nets = detourNets(d);
    ReclaimSettings rs;
    rs.enabled = true;
    rs.ratio = 1.2;
    rs.minExcess = 2;
    rs.avoid = avoid;
    ReclaimReport r = reclaimDetours(d, nets, rs);
    avoided = r.avoided;
    wireA = netWire(nets[0]);
    wireD = netWire(nets[1]);
    ovBefore = r.overflowBefore;
  };
  long long av, wa, wd, ov;
  run(-1, av, wa, wd, ov);
  check(ov > 0 && av == 0 && wa == 5 && wd == 5, "avoid off: overflow on row 3, both A and D rerouted straight (" +
                                                       std::to_string(wa) + ", " + std::to_string(wd) + ")");
  run(2, av, wa, wd, ov);
  check(av == 1 && wa == 5 && wd == 7, "avoid 2: D (2 rows from the overflow) skipped, only A rerouted");
  run(1, av, wa, wd, ov);
  check(av == 0 && wa == 5 && wd == 5, "avoid 1: row 1 is 2 rows from row 3, so neither is skipped");
  ReclaimSettings p;
  std::string err;
  check(parseReclaimAvoid("5", p, err) && p.avoid == 5 && parseReclaimAvoid(nullptr, p, err) && p.avoid == 5,
        "avoid parses; unset leaves it");
  check(!parseReclaimAvoid("-2", p, err) && !parseReclaimAvoid("near", p, err), "avoid below -1 or non-numeric rejected");
}
