// pd39_selftest8.h -- part 8 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// The decision the score cost changes. A straight 4-tile 2D run with one
// edge exactly full (one layer, capacity 1 track, D = 2 half tracks), versus
// a 2-tile-longer detour on empty edges. Present-demand late in the
// schedule (iteration 40) prices the full edge far above two tiles and
// detours; the score prices one track of overflow at 5 (e^0.5 - 1) = 3.24
// against two more tiles at wl 5 each, and stays straight.
inline void testScore2DPrefersCheapOverflowToDetour() {
  Score2D saved = gScore2D;
  gScore2D.hist = true;
  const double wl = 5.0;
  // present demand, iteration 40, hist 1, raw capacity 2 (one track)
  double f = pdFactorForIter(40);
  double pdFull = presentDemandCost(2, 2, 2, 1, 40, f, f), pdEmpty = presentDemandCost(0, 2, 2, 1, 40, f, f);
  double pdStraight = 3 * pdEmpty + pdFull, pdDetour = 6 * pdEmpty;
  double scFull = score2dCost(wl, 1.0, 1, 5.0, 2, 2, 1), scEmpty = score2dCost(wl, 1.0, 1, 5.0, 0, 2, 1);
  double scStraight = 3 * scEmpty + scFull, scDetour = 6 * scEmpty;
  check(pdDetour < pdStraight, "present demand (iteration 40): the detour around a full edge is cheaper");
  check(scStraight < scDetour, "score 2D: one track of overflow (3.24) beats a 2-tile detour (10)");
  gScore2D = saved;
}

// The seam: with the score cost on, wireCostH/V and the A* scale read it;
// off, present demand exactly as before.
inline void testScore2DSeam() {
  const char *gr = "grid 4 3 2\nvertical capacity 0 4\nhorizontal capacity 4 0\nminimum width 1 1\n"
                   "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 0\n0\n";
  Design d = parse("pd34route_selftest_seam.gr", gr);
  const RoutingGrid &g = d.grid;
  Usage u(g);
  Prices pr(g);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  size_t e = g.hIndex(1, 1, 0);
  u.h[e] = 2;
  double off = wireCostH(pr, e, 2);
  Score2D saved = gScore2D;
  gScore2D.on = true;
  gScore2D.hist = true;
  gScore2D.wlH.assign(h2dCount(g), 7.0);
  gScore2D.wlV.assign(v2dCount(g), 7.0);
  gScore2D.capH.assign(h2dCount(g), 2.0);
  gScore2D.capV.assign(v2dCount(g), 2.0);
  gScore2D.nH.assign(h2dCount(g), 1);
  gScore2D.nV.assign(v2dCount(g), 1);
  gScore2D.minWl = 7.0;
  double on = wireCostH(pr, e, 2);
  check(std::fabs(on - score2dCost(7.0, 2.0, 1, gScore2D.w, 2, 2, 1)) < 1e-12 && heuristicScale(pr) == 7.0,
        "score 2D seam: wireCostH reads the score cost, A* scale = smallest wl");
  gScore2D = saved;
  check(wireCostH(pr, e, 2) == off && off == presentDemandCost(2, 4, 2, 1, 1, pdFactorForIter(1), pdWl(pr)),
        "score 2D seam: off, present demand exactly");
}

/// pd35route: the joint 3D pattern reroute. A 6 x 4 grid, 4 layers: 0 none
/// (pins), 1 horizontal, 2 vertical, 3 horizontal, capacity 2 tracks
/// everywhere (raw 4). Score model: weight 5, unitVia 4, pitch 100,
/// unitLength 0.05 (5 per GCell).
struct P3DFixture {
  Design d; ///< the design (d)
  ViaDemandModel savedV; ///< the saved via-demand model
  ScoreModel savedS; ///< the saved score model
  /// Sets the 3D pattern (P3D) fixture up: one net with the given pins, both models on.
  P3DFixture(const char *name, const char *pins) {
    std::string gr = std::string("grid 6 4 4\nvertical capacity 0 0 4 0\nhorizontal capacity 0 4 0 4\n"
                                 "minimum width 1 1 1 1\nminimum spacing 1 1 1 1\nvia spacing 0 0 0 0\n"
                                 "0 0 10 10\nnum net 1\nnP 0 2 1\n") +
                     pins + "0\n";
    d = parse(name, gr.c_str());
    savedV = gViaDemand;
    savedS = gScore;
    gViaDemand.on = true;
    gViaDemand.dir = {-1, 0, 1, 0};
    gScore.on = true;
    gScore.w = {5, 5, 5, 5};
    gScore.unitVia = 4;
    gScore.unitLength = 0.05;
    gScore.xPitch.assign(5, 100);
    gScore.yPitch.assign(3, 100);
    gScore.capH.assign(d.grid.hCount(), 2.0);
    gScore.capV.assign(d.grid.vCount(), 2.0);
  }
  /// Puts the saved models back (P3D fixture).
  ~P3DFixture() {
    gViaDemand = savedV;
    gScore = savedS;
  }
};

/// Charges one wire segment (2 units per tile edge) and logs it.
inline void p3dChargeWire(const RoutingGrid &g, RealUsage &ru, const Seg &sg, NetCharge &c) {
  if (sg.y1 != sg.y2) {
    for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
      ru.v[g.vIndex(sg.x1, y, sg.l1)] += 2;
      c.ruV.push_back({static_cast<uint32_t>(g.vIndex(sg.x1, y, sg.l1)), 2});
    }
    return;
  }
  for (int x = std::min(sg.x1, sg.x2); x < std::max(sg.x1, sg.x2); ++x) {
    ru.h[g.hIndex(x, sg.y1, sg.l1)] += 2;
    c.ruH.push_back({static_cast<uint32_t>(g.hIndex(x, sg.y1, sg.l1)), 2});
  }
}

// Charges a route the way layer assignment's commit does: wires, vias,
// via demand, all logged.
inline NetCharge p3dCharge(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, const std::vector<Seg> &segs) {
  NetCharge c;
  for (const Seg &sg : segs) {
    if (sg.l1 == sg.l2) {
      p3dChargeWire(g, ru, sg, c);
      continue;
    }
    for (int l = std::min(sg.l1, sg.l2); l < std::max(sg.l1, sg.l2); ++l) {
      rvu.usage[viaIndex(g, sg.x1, sg.y1, l)] += 1;
      c.rvuIdx.push_back(static_cast<uint32_t>(viaIndex(g, sg.x1, sg.y1, l)));
    }
  }
  chargeViaDemand(g, ru, segs, &c);
  return c;
}

/// Whether the net has a horizontal wire in a row (a via there does not count).
inline bool hasWireInRow(const RoutedNet &rn, int row) {
  return std::any_of(rn.segs.begin(), rn.segs.end(),
                     [&](const Seg &sg) { return sg.l1 == sg.l2 && sg.y1 == sg.y2 && sg.y1 == row; });
}

/// Whether a via stack at tile (x, y) reaches down to the pin layer, 0.
inline bool stackReachesPin(const RoutedNet &rn, int x, int y) {
  return std::any_of(rn.segs.begin(), rn.segs.end(), [&](const Seg &sg) {
    return sg.l1 != sg.l2 && std::min(sg.l1, sg.l2) == 0 && sg.x1 == x && sg.y1 == y;
  });
}

// 1. Pins on layer 0 at (0,0) and (4,3); routed horizontal-first along row
// 0 (layer 1), then up column 4 (layer 2). Row 0 is packed on both
// horizontal layers (6 tracks over); row 3 is empty. Layer assignment
// alone cannot leave row 0; the pattern pass flips the L to vertical-first
// (row 3), strictly lowering the score, and leaves usage exactly equal to
// the background plus the kept route's charge.
inline void testPattern3DFlipsOutOfACongestedRow() {
  P3DFixture f("pd35route_selftest_p1.gr", "5 5 1\n45 35 1\n");
  const RoutingGrid &g = f.d.grid;
  RealUsage ru(g);
  RealViaUsage rvu(g);
  for (int x = 0; x < 5; ++x) {
    ru.h[g.hIndex(x, 0, 1)] = 16;
    ru.h[g.hIndex(x, 0, 3)] = 16;
  }
  RealUsage background = ru;
  RoutedNet rn;
  rn.net = &f.d.nets[0];
  rn.segs = {{0, 0, 0, 0, 0, 1}, {0, 0, 1, 4, 0, 1}, {4, 0, 1, 4, 0, 2}, {4, 0, 2, 4, 3, 2}, {4, 3, 0, 4, 3, 2}};
  NetCharge c = p3dCharge(g, ru, rvu, rn.segs);
  RealLayerPlan lp(g);
  double gain = 0;
  bool ok = pattern3DNet({g, ru, rvu, lp}, rn, c, gain);
  check(ok && gain > 0 && hasWireInRow(rn, 3) && !hasWireInRow(rn, 0), "pattern 3D: the L flips out of the congested row, score falls");
  undoCharge(ru, rvu, c);
  check(ru.h == background.h && ru.v == background.v, "pattern 3D: usage = background + the kept route's charge");
  check(stackReachesPin(rn, 0, 0) && stackReachesPin(rn, 4, 3), "pattern 3D: both pins' stacks reach layer 0");
}

// 2. The same net on an empty grid: either L costs the same, so the
// current route stays (a strict gain is required).
inline void testPattern3DKeepsAnEquallyGoodRoute() {
  P3DFixture f("pd35route_selftest_p2.gr", "5 5 1\n45 35 1\n");
  const RoutingGrid &g = f.d.grid;
  RealUsage ru(g);
  RealViaUsage rvu(g);
  RoutedNet rn;
  rn.net = &f.d.nets[0];
  rn.segs = {{0, 0, 0, 0, 0, 1}, {0, 0, 1, 4, 0, 1}, {4, 0, 1, 4, 0, 2}, {4, 0, 2, 4, 3, 2}, {4, 3, 0, 4, 3, 2}};
  std::vector<Seg> before = rn.segs;
  NetCharge c = p3dCharge(g, ru, rvu, rn.segs);
  RealLayerPlan lp(g);
  double gain = 0;
  bool ok = pattern3DNet({g, ru, rvu, lp}, rn, c, gain);
  check(!ok && gain == 0 && rn.segs.size() == before.size(), "pattern 3D: an equally good route is kept");
}

/// Gives net 0 the detour of the two tests below (from row 1 up to row 3, across, back down) and runs the 3D pattern
/// stage on it: true when a new route replaced it, with the gain it reported.
inline bool replaceDetour(P3DFixture &f, RoutedNet &rn, double &gain) {
  const RoutingGrid &g = f.d.grid;
  RealUsage ru(g);
  RealViaUsage rvu(g);
  rn.net = &f.d.nets[0];
  rn.segs = {{0, 1, 0, 0, 1, 2}, {0, 1, 2, 0, 3, 2}, {0, 3, 2, 0, 3, 3}, {0, 3, 3, 4, 3, 3},
             {4, 3, 2, 4, 3, 3}, {4, 1, 2, 4, 3, 2}, {4, 1, 0, 4, 1, 2}};
  NetCharge c = p3dCharge(g, ru, rvu, rn.segs);
  RealLayerPlan lp(g);
  return pattern3DNet({g, ru, rvu, lp}, rn, c, gain);
}

// 3. Pins at (0,1) and (4,1), aligned, routed around a detour (up to row 3,
// across, back down): the straight run on row 1 replaces it.
inline void testPattern3DRemovesADetour() {
  P3DFixture f("pd35route_selftest_p3.gr", "5 15 1\n45 15 1\n");
  RoutedNet rn;
  double gain = 0;
  const bool ok = replaceDetour(f, rn, gain);
  int wireTiles = 0;
  bool straight = true;
  for (const Seg &sg : rn.segs) {
    if (sg.l1 == sg.l2) {
      wireTiles += std::abs(sg.x2 - sg.x1) + std::abs(sg.y2 - sg.y1);
      straight = straight && sg.y1 == 1 && sg.y2 == 1;
    }
  }
  check(ok && straight && wireTiles == 4, "pattern 3D: the detour (8 tiles) becomes the straight run (4)");
}

// pd35route, the 2008 cost: the same fixtures, priced by overflow against
// the .gr capacities (4 raw per layer) and 1 per tile and per via.
inline void testPattern3D2008FlipsToRemoveOverflow() {
  P3DFixture f("pd35route_selftest_p4.gr", "5 5 1\n45 35 1\n");
  Pattern3DSettings saved = gPattern3D;
  gPattern3D.mode2008 = true;
  gViaDemand.on = false;
  const RoutingGrid &g = f.d.grid;
  RealUsage ru(g);
  RealViaUsage rvu(g);
  for (int x = 0; x < 5; ++x) {
    ru.h[g.hIndex(x, 0, 1)] = 4; // full: one more net overflows by 2
    ru.h[g.hIndex(x, 0, 3)] = 4;
  }
  RoutedNet rn;
  rn.net = &f.d.nets[0];
  rn.segs = {{0, 0, 0, 0, 0, 1}, {0, 0, 1, 4, 0, 1}, {4, 0, 1, 4, 0, 2}, {4, 0, 2, 4, 3, 2}, {4, 3, 0, 4, 3, 2}};
  NetCharge c = p3dCharge(g, ru, rvu, rn.segs);
  long long overBefore = 0, overAfter = 0;
  for (size_t i = 0; i < ru.h.size(); ++i) {
    overBefore += std::max(0LL, static_cast<long long>(ru.h[i]) - g.hcap[i]);
  }
  RealLayerPlan lp(g);
  double gain = 0;
  bool ok = pattern3DNet({g, ru, rvu, lp}, rn, c, gain);
  for (size_t i = 0; i < ru.h.size(); ++i) {
    overAfter += std::max(0LL, static_cast<long long>(ru.h[i]) - g.hcap[i]);
  }
  check(ok && overBefore == 8 && overAfter == 0, "pattern 3D, 2008 cost: the flip removes the row's overflow (8 -> 0)");
  gPattern3D = saved;
}

inline void testPattern3D2008RemovesADetour() {
  P3DFixture f("pd35route_selftest_p5.gr", "5 15 1\n45 15 1\n");
  Pattern3DSettings saved = gPattern3D;
  gPattern3D.mode2008 = true;
  gViaDemand.on = false;
  RoutedNet rn;
  double gain = 0;
  const bool ok = replaceDetour(f, rn, gain);
  int tiles = 0, vias = 0;
  for (const Seg &sg : rn.segs) {
    if (sg.l1 == sg.l2) {
      tiles += std::abs(sg.x2 - sg.x1) + std::abs(sg.y2 - sg.y1);
    } else {
      vias += std::abs(sg.l2 - sg.l1);
    }
  }
  // before: 8 tiles + 2 + 1 + 1 + 2 = 6 vias = 14; after: a straight run on
  // layer 1 with a 0-1 via at each end: 4 + 2 = 6.
  check(ok && tiles == 4 && vias == 2 && std::fabs(gain - 8.0) < 1e-9,
        "pattern 3D, 2008 cost: 8 tiles + 6 vias -> 4 tiles + 2 vias (gain 8)");
  gPattern3D = saved;
}

// pd35route: OpStacks, the sparse LIFO history stacks: pushes and pops per
// index in last-in first-out order, sizes per index, nothing stored for an
// index never pushed, and an emptied index forgotten.
inline void testOpStacksIsASparseLifo() {
  OpStacks st;
  check(st.empty(7) && st.size(7) == 0 && st.m.empty(), "OpStacks: an untouched index is empty, nothing stored");
  st.push(7, {1.5, false});
  st.push(7, {2.0, true});
  st.push(3, {0.25, false});
  check(st.size(7) == 2 && st.size(3) == 1 && st.m.size() == 2, "OpStacks: sizes per index, two indices stored");
  HistOp a = st.pop(7), b = st.pop(7);
  check(a.amountOrFactor == 2.0 && a.multiplicative && b.amountOrFactor == 1.5 && !b.multiplicative &&
            st.empty(7) && st.m.size() == 1,
        "OpStacks: LIFO order; an emptied index is erased");
}

// pd35route (memory): NetDelta reproduces a full copy. Nets 0..2; mark;
// change net 1 twice and net 2 once; restore -> exactly the marked state.
// mark() after the change makes the changed state the snapshot.
inline void testNetDeltaMatchesAFullCopy() {
  std::vector<RoutedNet> nets(3);
  for (int i = 0; i < 3; ++i) {
    nets[i].segs = {{i, 0, 0, i + 1, 0, 0}};
  }
  std::vector<RoutedNet> copy = nets;
  NetDelta d;
  d.save(nets, 1);
  nets[1].segs.push_back({5, 5, 0, 6, 5, 0});
  d.save(nets, 1); // a second save keeps the first original
  nets[1].escalated = true;
  d.save(nets, 2);
  nets[2].boxMargin = 9;
  bool sizeOk = d.orig.size() == 2;
  d.restore(nets);
  bool same = nets.size() == copy.size();
  for (size_t i = 0; same && i < nets.size(); ++i) {
    same = nets[i].segs.size() == copy[i].segs.size() && nets[i].escalated == copy[i].escalated &&
           nets[i].boxMargin == copy[i].boxMargin;
  }
  check(sizeOk && same && d.orig.empty(), "NetDelta: restore returns exactly the marked state");
  d.save(nets, 0);
  nets[0].giant = true;
  d.mark();
  d.restore(nets);
  check(nets[0].giant, "NetDelta: mark() makes the current state the snapshot");
}

// pd35route (memory): NetSpill round trip -- pointers (as indices), flags,
// margin and all four vectors.
// pd38route: a ChargeRecord built over dirty memory, by either constructor,
// has every byte set -- the one after the bool is zero -- so writing whole
// records (NetSpill) writes no uninitialised bytes.
inline void testChargeRecordHasNoUninitialisedBytes() {
  alignas(ChargeRecord) unsigned char buf[sizeof(ChargeRecord)];
  std::memset(buf, 0xAB, sizeof buf);
  ChargeRecord *c = new (buf) ChargeRecord(true, 1, 2, 3, 4, 5);
  bool ok = buf[1] == 0 && c->horizontal && c->cross == 1 && c->amount == 5;
  std::memset(buf, 0xAB, sizeof buf);
  new (buf) ChargeRecord();
  ok = ok && buf[1] == 0;
  check(ok, "ChargeRecord: the byte after the bool is zero whichever constructor runs, even over dirty memory");
}

inline void testNetSpillRoundTrip() {
  const char *gr = "grid 4 3 2\nvertical capacity 0 4\nhorizontal capacity 4 0\nminimum width 1 1\n"
                   "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 2\n"
                   "n0 0 2 1\n5 5 1\n35 5 1\nn1 1 2 1\n5 15 1\n35 25 1\n0\n";
  Design d = parse("pd35route_selftest_spill.gr", gr);
  std::vector<RoutedNet> nets(2);
  for (int i = 0; i < 2; ++i) {
    nets[i].net = &d.nets[i];
  }
  prepareFor2DRefine(d, nets);
  nets[0].segs = {{0, 0, 0, 3, 0, 0}};
  nets[0].charges = {{true, 0, 0, 3, 0, 2}};
  nets[1].escalated = true;
  nets[1].boxMargin = 17;
  nets[1].mst = {{0, 1}};
  NetSpill sp;
  sp.write(nets, d.nets.data());
  std::vector<RoutedNet> back;
  sp.read(back, d.nets.data());
  bool same = back.size() == 2;
  for (size_t i = 0; same && i < 2; ++i) {
    same = back[i].net == nets[i].net && back[i].giant == nets[i].giant && back[i].escalated == nets[i].escalated &&
           back[i].boxMargin == nets[i].boxMargin && back[i].pts.size() == nets[i].pts.size() &&
           back[i].mst == nets[i].mst && back[i].segs.size() == nets[i].segs.size() &&
           back[i].charges.size() == nets[i].charges.size();
  }
  same = same && back[0].segs[0].x2 == 3 && back[0].charges[0].amount == 2 && back[0].charges[0].horizontal;
  check(same, "NetSpill: a spilled and re-read state equals the original");
}

/// The shift fixture's nets as routed: A and B sharing row 2, L along row 3, M along row 4.
inline std::vector<RoutedNet> shiftNets(Design &d) {
  std::vector<RoutedNet> nets(4);
  for (int i = 0; i < 4; ++i) {
    nets[i].net = &d.nets[i];
  }
  nets[0].segs = {{2, 2, 0, 5, 2, 0}};
  nets[1].segs = {{2, 2, 0, 5, 2, 0}};
  nets[2].segs = {{1, 3, 0, 6, 3, 0}};
  nets[3].segs = {{1, 4, 0, 6, 4, 0}};
  prepareFor2DRefine(d, nets);
  return nets;
}

/// With k 1, L is boxed in and stays while M moves to the free row; the overflow is returned.
inline long long checkShiftByOneRow(Design &d) {
  std::vector<RoutedNet> nets = shiftNets(d);
  Usage u = usageFromCharges(d.grid, nets);
  const long long ov0 = totalOverflow(d.grid, u);
  const auto Lsegs = nets[2].segs;
  const long long wireM0 = totalWire2D(std::vector<RoutedNet>{nets[3]});
  ShiftOutcome o = shiftLegalPieces(d.grid, u, nets, 1, 2);
  Usage again = usageFromCharges(d.grid, nets);
  const bool Lsame = sameWires({nets[2].segs}, {Lsegs});
  check(o.candidates == 2 && o.shifted == 1 && o.wireAdded == 2 && usesRow(nets[3], 5) && Lsame && segsConnected(nets[3].segs) &&
            totalOverflow(d.grid, u) == ov0 && ov0 > 0 && again.h == u.h && again.v == u.v &&
            totalWire2D(std::vector<RoutedNet>{nets[3]}) == wireM0 + 2,
        "lateral shifts (k 1): the boxed-in net stays, the other moves to the free row; connected, +2 wire, "
        "overflow unchanged, usage = the charges");
  return ov0;
}

// Part 152: lateral shifts. An 8 x 6 grid, one track per horizontal edge. Nets A and B share row 2 between
// columns 2 and 5 (over capacity there); legal net L runs along row 3 from column 1 to 6 and M along row 4 --
// full edges within 2 rows of the overflow. With k 1, L cannot move (row 2 over, row 4 full) and stays as it
// was, while M moves to row 5 (free): a U through columns 1 and 6, two edges longer, still connected; overflow is
// unchanged and the usage equals what the nets' charges add up to. With k 2, L also moves (two rows down). With
// no overflow anywhere, nothing is a candidate.
inline void testLateralShifts() {
  const char *gr = "grid 8 6 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 4\n"
                   "nA 0 2 1\n25 25 1\n55 25 1\n"
                   "nB 1 2 1\n25 25 1\n55 25 1\n"
                   "nL 2 2 1\n15 35 1\n65 35 1\n"
                   "nM 3 2 1\n15 45 1\n65 45 1\n0\n";
  Design d = parse("pd39route_selftest_shift.gr", gr);
  const long long ov0 = checkShiftByOneRow(d);
  std::vector<RoutedNet> nets = shiftNets(d);
  Usage u2 = usageFromCharges(d.grid, nets);
  ShiftOutcome o2 = shiftLegalPieces(d.grid, u2, nets, 2, 2);
  const bool Lmoved = usesRow(nets[2], 5) || usesRow(nets[2], 1);
  check(o2.shifted >= 1 && Lmoved && segsConnected(nets[2].segs) && totalOverflow(d.grid, u2) == ov0,
        "lateral shifts (k 2): the first net can now move two rows, still connected, overflow unchanged");
  // no overflow anywhere: A and B removed
  nets = shiftNets(d);
  std::vector<RoutedNet> two = {nets[2], nets[3]};
  Usage u3 = usageFromCharges(d.grid, two);
  ShiftOutcome o3 = shiftLegalPieces(d.grid, u3, two, 2, 2);
  check(o3.candidates == 0 && o3.shifted == 0, "lateral shifts: no overflow, no candidates");
}

// Part 191: blocker eviction chains. One track per edge. Nets A and B share row 0 from column 0 to 5 (over
// capacity: 10 units); legal net L fills row 1 between the same columns. With box margin 1, A and B see rows 0-1
// only, so plain refinement cannot clear them (every way across is full); L's box reaches row 2, which is free.
// (1) Control: refinement's reroute of B leaves the overflow at 10. (2) The chain: A's wanted route takes row 1,
// L is evicted to row 2, the total falls to 0 and the chain is kept -- every net connected and covering its pins,
// usage equal to what the charges add up to, +4 wire (two vias' worth of jogs each for A and L). (3) On a grid
// without row 2, L cannot leave: no chain is kept, and every net's route and the usage are exactly as before.
// (4) No overflow: nothing is tried.
// testEvictChains, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void testEvictChainsPart1(T0 &gr, T1 &setup, T2 &covers, T3 &wire) {
  {
    const std::string t3 = gr(3);
    Design d = parse("pd39route_selftest_evict3.gr", t3.c_str());
    std::vector<RoutedNet> nets;
    setup(d, nets);
    Usage u = usageFromCharges(d.grid, nets);
    Prices pr(d.grid);
    pr.model = CostModel::kRefine;
    pr.live = &u;
    LayerPlan lp(d.grid);
    SearchRegion region;
    const long long ov0 = totalOverflow(d.grid, u);
    nets[1].boxMargin = 1;
    routeNetSlowMSMV(d.grid, pr, u, lp, region, 0.0, nets[1]);
    check(ov0 == 10 && totalOverflow(d.grid, u) == 10,
          "eviction chains, control: refinement's own reroute of B (margin 1) cannot clear the overflow (10)");
    setup(d, nets);
    Usage u2 = usageFromCharges(d.grid, nets);
    pr.live = &u2;
    const long long w0 = wire(nets);
    const EvictOutcome eo = evictChains({d.grid, u2, pr, lp, region}, nets, {10, 1, 8});
    const Usage again = usageFromCharges(d.grid, nets);
    check(eo.before == 10 && eo.after == 0 && eo.kept == 1 && eo.blockersMoved == 1 && totalOverflow(d.grid, u2) == 0 &&
              again.h == u2.h && again.v == u2.v && usesRow(nets[2], 2) && covers(nets[0]) && covers(nets[1]) && covers(nets[2]) &&
              wire(nets) == w0 + 4 && eo.wireAdded == 4,
          "eviction chains: A takes row 1, L is evicted to row 2, overflow 10 -> 0, connected, usage = the charges, "
          "+4 wire");
  }
}

// testEvictChains, part 2: the next statements of the test
template <class T0, class T1, class T2> void testEvictChainsPart2(T0 &gr, T1 &setup, T2 &sameSegs) {
  {
    const std::string t2 = gr(2);
    Design d = parse("pd39route_selftest_evict2.gr", t2.c_str());
    std::vector<RoutedNet> nets;
    setup(d, nets);
    const std::vector<RoutedNet> start = nets;
    Usage u = usageFromCharges(d.grid, nets);
    const Usage u0 = u;
    Prices pr(d.grid);
    pr.model = CostModel::kRefine;
    pr.live = &u;
    LayerPlan lp(d.grid);
    SearchRegion region;
    const EvictOutcome eo = evictChains({d.grid, u, pr, lp, region}, nets, {10, 1, 8});
    bool same = u.h == u0.h && u.v == u0.v;
    for (size_t i = 0; i < nets.size(); ++i) {
      same = same && sameSegs(nets[i].segs, start[i].segs) && sameCharges2D(nets[i].charges, start[i].charges);
    }
    check(eo.tried >= 1 && eo.kept == 0 && eo.after == 10 && same,
          "eviction chains: L has nowhere to go (no row 2), no chain kept, every route and the usage exactly as "
          "before");
    std::vector<RoutedNet> legal = {nets[0], nets[2]};
    Usage u3 = usageFromCharges(d.grid, legal);
    pr.live = &u3;
    const EvictOutcome e3 = evictChains({d.grid, u3, pr, lp, region}, legal, {10, 1, 8});
    check(e3.tried == 0 && e3.kept == 0 && e3.after == 0, "eviction chains: no overflow, nothing tried");
  }
}

/// Sets up the eviction fixture's nets: A and B sharing row 0, L filling row 1.
inline void setUpEviction(Design &d, std::vector<RoutedNet> &nets) {
  nets.assign(3, RoutedNet());
  for (int i = 0; i < 3; ++i) {
    nets[i].net = &d.nets[i];
  }
  nets[0].segs = {{0, 0, 0, 5, 0, 0}};
  nets[1].segs = {{0, 0, 0, 5, 0, 0}};
  nets[2].segs = {{0, 1, 0, 5, 1, 0}};
  prepareFor2DRefine(d, nets);
}

/// Whether one of the net's segments ends at a point.
inline bool endsAt(const RoutedNet &rn, const Point &p) {
  return std::any_of(rn.segs.begin(), rn.segs.end(), [&](const Seg &sg) {
    return (sg.x1 == p.x && sg.y1 == p.y) || (sg.x2 == p.x && sg.y2 == p.y);
  });
}

/// Whether the net's wiring is connected and covers all its pins.
inline bool coversPins(const RoutedNet &rn) {
  return std::all_of(rn.pts.begin(), rn.pts.end(), [&](const Point &p) { return endsAt(rn, p); }) && segsConnected(rn.segs);
}

/// The wire the nets' charge records cover.
inline long long chargedWire(const std::vector<RoutedNet> &ns) {
  long long w = 0;
  for (const RoutedNet &rn : ns) {
    for (const ChargeRecord &c : rn.charges) {
      w += c.b - c.a;
    }
  }
  return w;
}

inline void testEvictChains() {
  auto gr = [](int rows) {
    return std::string("grid 6 ") + std::to_string(rows) +
           " 2\nvertical capacity 0 2\nhorizontal capacity 2 0\nminimum width 1 1\nminimum spacing 1 1\n"
           "via spacing 0 0\n0 0 10 10\nnum net 3\n"
           "nA 0 2 1\n5 5 1\n55 5 1\nnB 1 2 1\n5 5 1\n55 5 1\nnL 2 2 1\n5 15 1\n55 15 1\n0\n";
  };
  auto sameSegs = [](const std::vector<Seg> &a, const std::vector<Seg> &b) { return sameSegLists({a}, {b}); };
  testEvictChainsPart1(gr, setUpEviction, coversPins, chargedWire);
  testEvictChainsPart2(gr, setUpEviction, sameSegs);
}

/// Part 150: the wall-aware heuristic. (1) On 40 present-demand fixtures with a congested wall (gaps at varied
/// rows, a decayed WL term, history), the search with the coarse bound finds exactly the cost the plain search
/// finds, and expands fewer nodes in all. (2) Consistency, checked edge by edge: h(u) <= cost(u, v) + h(v) with h =
/// max(Manhattan bound, coarse bound). (3) After coarseLower, a boundary's minimum is at most the cost its edge
/// has once the net's usage is removed. (4) The region stage with the bound clears the row fixture; the key parses.
/// Part 154: SearchHeap expands what the old lazy std::priority_queue did. A lockstep search on random graphs: the
/// old queue (comparator: priority, then index, then dist; stale entries skipped) against SearchHeap, sharing one
/// distance array; each expansion relaxes random neighbours (strictly shorter distances only, as the searches do),
/// with priorities from a coarse random heuristic so ties are common, and sources listed twice. Fails if the
/// sequence of expanded (node, priority) pairs differs, or the count of expansions does (the work-gated stops
/// count them); also checks the priority encoding round-trips, -0.0 and negatives included.
struct QE {
  double priority, dist; ///< the priority, and the distance (dist)
  int index; ///< the node's index
};

/// The reference queue's order (cmp).
struct Cmp {
  /// Whether a comes out after b: by priority, then index, then distance.
  bool operator()(const QE &a, const QE &b) const {
    if (a.priority != b.priority) {
      return a.priority > b.priority;
    }
    if (a.index != b.index) {
      return a.index > b.index;
    }
    return a.dist > b.dist;
  }
};

/// One graph searched in lockstep by the old queue (the reference) and SearchHeap, sharing one distance array.
struct HeapLockstep {
  int n;                                                   ///< the number of nodes (n)
  std::vector<double> hv, distRef;                         ///< each node's heuristic value (hv), and its distance
  std::vector<int> pos;                                    ///< each node's position (pos) in the heap
  std::priority_queue<QE, std::vector<QE>, Cmp> ref;       ///< the old queue, the reference
  SearchHeap hp;                                           ///< the heap (hp) under test

  /// A lockstep search of a random graph, its sources pushed; sources may repeat.
  template <class Next>
  explicit HeapLockstep(Next &next)
      : n(20 + static_cast<int>(next() % 400)), hv(n), distRef(n, std::numeric_limits<double>::infinity()), pos(n, -1) {
    for (double &v : hv) {
      v = static_cast<double>(next() % 4) * 0.5;
    }
    hp.start(pos.data());
    const int ns = 1 + static_cast<int>(next() % 4);
    for (int k = 0; k < ns; ++k) {
      const int v = static_cast<int>(next() % std::min(n, 6)); // small range: sources repeat
      distRef[v] = 0.0;
      ref.push({hv[v], 0.0, v});
      hp.push(hv[v], v, /*source=*/true);
    }
  }

  /// Pops the reference's next node that is not stale; index -1 when it is empty.
  QE popReference() {
    while (!ref.empty()) {
      const QE a = ref.top();
      ref.pop();
      if (a.dist <= distRef[a.index]) {
        return a;
      }
    }
    return {0, 0, -1};
  }

  /// Pops the heap's next node; index -1 when it is empty (Part 158: entries never go stale, so no skipping here).
  SearchHeap::Item popHeap() {
    if (hp.empty()) {
      return {0, -1};
    }
    const SearchHeap::Item b = hp.top();
    hp.pop();
    return b;
  }

  /// Relaxes up to four random neighbours of node v in both queues.
  template <class Next> void relax(Next &next, int v) {
    const int deg = static_cast<int>(next() % 5);
    for (int k = 0; k < deg; ++k) {
      const int u = static_cast<int>(next() % n);
      const double w = static_cast<double>(next() % 3); // zero-cost edges too: ties and equal f
      const double nd = distRef[v] + w;
      if (nd < distRef[u]) {
        distRef[u] = nd;
        ref.push({nd + hv[u], nd, u});
        hp.push(nd + hv[u], u);
      }
    }
  }
};

// testSearchHeapMatchesPriorityQueue, part 1: 300 lockstep searches, their mismatches and expansions counted
template <class T0, class T1, class T2> void testSearchHeapMatchesPriorityQueuePart1(T0 &next, T1 &mismatches, T2 &expansions) {
  for (int trial = 0; trial < 300; ++trial) {
    HeapLockstep s(next);
    for (;;) {
      const QE a = s.popReference();
      const SearchHeap::Item b = s.popHeap();
      if (a.index != b.index || (a.index >= 0 && !(a.priority == b.priority))) {
        ++mismatches;
        break;
      }
      if (a.index < 0) {
        break;
      }
      ++expansions;
      s.relax(next, a.index);
    }
    if (s.ref.empty() != s.hp.empty()) {
      ++mismatches;
    }
  }
}

// testSearchHeapMatchesPriorityQueue, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void testSearchHeapMatchesPriorityQueuePart2(T0 &mismatches, T1 &expansions, T2 &decodeBad, T3 &specials) {
  for (double p : specials) {
    if (SearchHeap::fromOrdered(SearchHeap::orderedBits(p)) != p) {
      ++decodeBad;
    }
  }
  for (double p : specials) {
    for (double q : specials) {
      if ((SearchHeap::orderedBits(p) < SearchHeap::orderedBits(q)) != (p < q)) {
        ++decodeBad;
      }
    }
  }
  check(mismatches == 0, "SearchHeap expands the old queue's nodes in its order (" + std::to_string(mismatches) +
                             " mismatching trials, " + std::to_string(expansions) + " expansions)");
  check(decodeBad == 0, "SearchHeap's priority key keeps the order and decodes exactly");
}

inline void testSearchHeapMatchesPriorityQueue() {
  uint64_t seed = 12345;
  auto next = [&]() {
    uint64_t z = (seed += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  };
  int mismatches = 0;
  long long expansions = 0;
  testSearchHeapMatchesPriorityQueuePart1(next, mismatches, expansions);
  int decodeBad = 0;
  const double specials[] = {0.0, -0.0, -1.5, 1e-300, 3.0, std::numeric_limits<double>::infinity(), 1e300};
  testSearchHeapMatchesPriorityQueuePart2(mismatches, expansions, decodeBad, specials);
}

/// What the wall-aware heuristic's fixtures gave (a tally).
struct WallTally {
  int same = 0, cases = 0, consistentBad = 0;  ///< the cases with the same cost, all cases, and the consistency violations (bad)
  long long popsPlain = 0, popsCoarse = 0;     ///< the expansions (pops) with the plain and with the coarse heuristic
};

/// Fixture f's congested wall, 3 columns wide: a gap in even fixtures, none in odd ones.
inline void raiseCongestedWall(const RoutingGrid &g, Usage &u, Prices &pr, int f) {
  const int wx = 16 + f % 6, gap = 3 + (f * 7) % 33;
  for (int y = 0; y < g.ny; ++y) {
    for (int x = wx; x < wx + 3; ++x) {
      const size_t e = g.hIndex(x, y, 0);
      if (f % 2 == 1 || std::abs(y - gap) > 1) { // odd fixtures: a wall with no gap (every route must cross it)
        u.h[e] = u.capH[e] * (5 + f % 3) / 4;
        pr.pdHistH[e] = 1 + (x + y + f) % 8;
      }
    }
  }
}

/// The edges on which the wall-aware bound to a sink breaks consistency, with the distances this search used.
inline int wallInconsistencies(const RoutingGrid &g, const Prices &pr, const WallBound &wb, const Point &sink) {
  int bad = 0;
  // consistency over every edge, with the distances this search used
  auto h = [&](int x, int y) { // the box is the whole grid here (margin 60), so P / Q start at 0
    return std::abs(wb.P[x] - wb.P[sink.x]) + std::abs(wb.Q[y] - wb.Q[sink.y]);
  };
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      const double c = wireCostH(pr, g.hIndex(x, y, 0), 2);
      bad += h(x, y) > c + h(x + 1, y) + 1e-9 || h(x + 1, y) > c + h(x, y) + 1e-9;
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      const double c = wireCostV(pr, g.vIndex(x, y, 0), 2);
      bad += h(x, y) > c + h(x, y + 1) + 1e-9 || h(x, y + 1) > c + h(x, y) + 1e-9;
    }
  }
  return bad;
}

/// The prices of one wall case f: present demand at iteration 40, with a congested wall raised.
template <class T0> void setWallCase(T0 &g, Usage &u, Prices &pr, int f) {
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  pr.pdIter = 40;
  pr.pdFactor = pdFactorForIter(pr.pdIter);
  raiseCongestedWall(g, u, pr, f);
}

// testWallAwareHeuristic, part 1: consistency over every edge, with the distances this search used
template <class T0, class T1, class T2> void testWallAwareHeuristicPart1(T0 &g, T1 &lp, T2 &region, WallTally &tally) {
  auto &[same, cases, consistentBad, popsPlain, popsCoarse] = tally;
  for (int f = 0; f < 40; ++f) {
    Usage u = usageFromCharges(g, std::vector<RoutedNet>{});
    Prices pr(g);
    setWallCase(g, u, pr, f);
    std::vector<PathNode> src = {{3 + f % 5, 5 + (f * 3) % 30, 0}};
    std::vector<Point> snk = {{34 + f % 4, 4 + (f * 11) % 32}};
    WallBound wb;
    wb.B = 4 + 4 * ((f / 2) % 2);
    wb.amount = 2;
    wallBuild(wb, g, pr);
    const long long p0 = gSearchPops;
    MSMVResult a = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, 60);
    const double ca = foundCost(a, region);
    const long long p1 = gSearchPops;
    WallBound *saved = gWall;
    gWall = &wb;
    MSMVResult b = multiSourceDijkstra({g, pr, lp, region}, src, snk, 1, 60);
    const double cbst = foundCost(b, region);
    consistentBad += wallInconsistencies(g, pr, wb, snk[0]);
    gWall = saved;
    const long long p2 = gSearchPops;
    ++cases;
    same += a.found && b.found && std::abs(ca - cbst) <= 1e-9 * std::max(1.0, ca);
    popsPlain += p1 - p0;
    popsCoarse += p2 - p1;
  }
}

/// A rip-up lowers its wall boundary first, so the table stays a lower bound.
inline void checkWallLoweredByRipUp(const RoutingGrid &g) {
  // (3) a rip-up lowers what an edge costs; coarseLower must have lowered its boundary to at most that
  Usage u = usageFromCharges(g, std::vector<RoutedNet>{});
  Prices pr(g);
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  configureCostModel(pr, u, cs);
  for (int y = 0; y < g.ny; ++y) {
    u.h[g.hIndex(7, y, 0)] = u.capH[g.hIndex(7, y, 0)] * 2; // every edge crossing boundary x 7|8 over capacity
  }
  WallBound wb;
  wb.B = 8;
  wb.amount = 2;
  wallBuild(wb, g, pr);
  const size_t slot = static_cast<size_t>(7) * wb.nby + 3 / wb.B;
  const double before = wb.minH[slot];
  std::vector<ChargeRecord> net = {{true, 3, 6, 9, 0, 6}}; // a net of amount 6 crossing 7 -> 8 in row 3
  wallLower(wb, g, pr, u, net);
  u.h[g.hIndex(7, 3, 0)] -= 6; // the rip-up
  const double after = wireCostH(pr, g.hIndex(7, 3, 0), 2);
  check(wb.minH[slot] <= after + 1e-12 && wb.minH[slot] < before && u.h[g.hIndex(6, 3, 0)] == 0,
        "wall-aware heuristic: a rip-up's boundary is lowered first, so the table stays a lower bound");
}

/// The region stage clears the row fixture with the wall bound on.
inline void checkWallRegionStage() {
  Design dr = parse("pd39route_selftest_coarseh_row.gr", kThreeOnOneRowGr);
  std::vector<RoutedNet> nets = rowNets(dr, 1);
  RegionSettings rs;
  rs.enabled = true;
  rs.wallB = 2;
  RegionReport rr = regionNegotiate(dr, nets, rs, false);
  const bool conn = allConnected(nets);
  RegionSettings v;
  std::string err;
  check(rr.after == 0 && conn && rr.wallBuilds > 0 && gWall == nullptr && applyRegionVariant("wall=4", v, err) &&
            v.wallB == 4,
        "wall-aware heuristic: the region stage clears the row fixture with it (and leaves it off afterwards)");
}

// testWallAwareHeuristic, part 2: (3) a rip-up lowers what an edge costs; coarseLower must have lowered its boundary to at most that
template <class T0> void testWallAwareHeuristicPart2(T0 &g, const WallTally &tally) {
  const auto &[same, cases, consistentBad, popsPlain, popsCoarse] = tally;
  check(cases == 40 && same == 40 && popsCoarse < popsPlain,
        "wall-aware heuristic: the same cheapest cost on 40 walled fixtures (" + std::to_string(same) +
            "/40), expansions " + std::to_string(popsCoarse) + " vs " + std::to_string(popsPlain));
  check(consistentBad == 0, "wall-aware heuristic: consistent on every edge (" + std::to_string(consistentBad) + " violations)");
  checkWallLoweredByRipUp(g);
  checkWallRegionStage();
}
