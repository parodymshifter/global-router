// pd39_selftest12.h -- part 12 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


// Part 266: the pin-density reservation. Density counts nets per tile (two pins of one net in a tile count once);
// an edge is reserved alpha x max(0, mean density of its two tiles - p0) tracks of (1 + spacing) units; no pins,
// alpha 0 or p0 above every density reserve nothing; virtualCap's floor keeps a reserved edge at half its capacity.
inline void testPinReserve() {
  RoutingGrid g;
  g.nx = 3;
  g.ny = 2;
  g.nLayers = 1;
  g.minSpacing = {1};
  std::vector<Net> nets(2);
  nets[0].pins = {Pin{1, 0, 0}, Pin{1, 0, 0}, Pin{2, 1, 0}}; // tile (1,0) once, tile (2,1) once
  nets[1].pins = {Pin{1, 0, 0}, Pin{0, 0, 0}};               // tile (1,0) again, tile (0,0)
  std::vector<int> h, v;
  int mx = -1;
  // densities: (0,0) 1, (1,0) 2, (2,0) 0, (0,1) 0, (1,1) 0, (2,1) 1; unit 2
  size_t n = buildPinReserve(g, nets, 1.0, 0.0, h, v, mx);
  bool ok = h.size() == 4 && v.size() == 3 && h[g.hIndex(0, 0, 0)] == 3 && h[g.hIndex(1, 0, 0)] == 2 &&
            h[g.hIndex(0, 1, 0)] == 0 && h[g.hIndex(1, 1, 0)] == 1 && v[g.vIndex(0, 0, 0)] == 1 &&
            v[g.vIndex(1, 0, 0)] == 2 && v[g.vIndex(2, 0, 0)] == 1 && mx == 3 && n == 6;
  check(ok, "pin reserve: nets per tile, mean of the two tiles, alpha x tracks of (1 + spacing) units");
  n = buildPinReserve(g, nets, 1.0, 1.5, h, v, mx); // only (0,0)-(1,0): mean 1.5 -> 0; none above 1.5
  bool none = n == 0 && mx == 0;
  n = buildPinReserve(g, nets, 0.0, 0.0, h, v, mx);
  none = none && n == 0;
  n = buildPinReserve(g, std::vector<Net>{}, 5.0, 0.0, h, v, mx);
  none = none && n == 0 && mx == 0;
  check(none, "pin reserve: alpha 0, no pins, or p0 above every tile reserve nothing");
  check(virtualCap(10, 3) == 7 && virtualCap(10, 50) == 5 && virtualCap(0, 4) == 0 && virtualCap(7, 0) == 7,
        "pin reserve: a reserved edge keeps at least half its capacity; zero capacity stays zero");
  // Part 269: the 2024 / 2025 cost counts tracks; the reservation is in units of (1 + spacing) per track
  check(pinResCapTracks(10.0, 4, 2.0) == 8.0 && pinResCapTracks(10.0, 40, 2.0) == 5.0 &&
            pinResCapTracks(0.0, 4, 2.0) == 0.0 && pinResCapTracks(7.5, 0, 2.0) == 7.5,
        "pin reserve (2024 cost): units to tracks, never below half, zero capacity and no reservation unchanged");
}

/// The .gr text of a 1006-pin net and its 2-pin blocker.
inline std::string skipGiantGr() {
  std::string gr = "grid 4 2 1\nvertical capacity 10\nhorizontal capacity 1\nminimum width 1\nminimum spacing 0\n"
                   "via spacing 0\n0 0 1 1\nnum net 2\n";
  gr += "giant 1 1006 1\n";
  for (int i = 0; i < 1005; ++i) {
    gr += "0 0 1\n";
  }
  gr += "3 1 1\nblocker 2 2 1\n1 0 1\n2 0 1\n0\n";
  return gr;
}

/// A net of exactly 1000 pins is not a giant and stays.
inline void checkThresholdNetStays(const std::string &gr) {
  Design d2 = parse("pd39route_selftest_skipgiant.gr", gr.c_str());
  std::set<long long> none;
  bool small = true;
  for (Net &n : d2.nets) {
    if (n.name == "giant") {
      n.pins.resize(1000); // exactly the threshold: not exempt
    }
  }
  small = dropGiantNets(d2, none) == 0 && d2.nets.size() == 2;
  check(small, "skip giant nets: a net of exactly 1000 pins is not exempt and stays");
}

inline void testSkipGiant() {
  const std::string gr = skipGiantGr();
  Design d = parse("pd39route_selftest_skipgiant.gr", gr.c_str());
  const bool before = d.nets.size() == 2;
  std::set<long long> ids;
  const size_t k = dropGiantNets(d, ids);
  check(before && k == 1 && ids == std::set<long long>{1} && d.nets.size() == 1 && d.nets[0].name == "blocker",
        "skip giant nets: the 1006-pin net is dropped and its id recorded, the 2-pin net kept");
  const std::string path = "pd39route_selftest_skipgiant.route";
  {
    std::ofstream f(path);
    f << "giant 1 2\n(0,0,1)-(3,0,1)\n(3,0,1)-(3,1,1)\n!\nblocker 2 1\n(1,0,1)-(2,0,1)\n!\n";
  }
  gSkippedIds = ids;
  std::vector<RoutedNet> rn = readRouteAs2D(d, path);
  gSkippedIds.clear();
  std::remove(path.c_str());
  check(rn.size() == 1 && rn[0].net == &d.nets[0] && rn[0].segs.size() == 1,
        "skip giant nets: a route file holding the dropped net reads as the other nets alone");
  checkThresholdNetStays(gr);
}

/// Gives both planes of layers 1 and 2 capacity 4.
inline void fillBothPlanes(const RoutingGrid &g) {
  for (int z = 1; z < 3; ++z) { // both planes of layers 1-2 get capacity 4, as the reader fills them
    for (int i = 0; i < (g.nx - 1) * g.ny; ++i) {
      gScore.capH[g.hIndex(i % (g.nx - 1), i / (g.nx - 1), z)] = 4;
    }
    for (int i = 0; i < g.nx * (g.ny - 1); ++i) {
      gScore.capV[g.vIndex(i % g.nx, i / g.nx, z)] = 4;
    }
  }
}

// Part 214: the stage report's score sums each layer's own-direction plane only. Both planes carry the layer's
// capacity (as the ISPD 2024 reader fills them); with no demand anywhere the score is the idle floor w x exp(-c/2) of
// the own-direction edges -- the old loop added the other plane's floor too (2x on an idle layer).
inline void testRouterScoreOnePlane() {
  Design d = parse("pd39route_selftest_onelane.gr", "grid 4 3 3\nvertical capacity 0 0 10\n"
                                                     "horizontal capacity 0 10 0\nminimum width 1 1 1\n"
                                                     "minimum spacing 0 0 0\nvia spacing 0 0 0\n0 0 10 10\n"
                                                     "num net 0\n0\n");
  const RoutingGrid &g = d.grid;
  const ScoreModel savedScore = gScore;
  const std::vector<int> savedDir = gViaDemand.dir;
  gScore = ScoreModel{};
  gScore.on = true;
  gScore.w = {1, 1, 1};
  gScore.capH.assign(g.hCount(), 0.0);
  gScore.capV.assign(g.vCount(), 0.0);
  fillBothPlanes(g);
  gViaDemand.dir = {-1, 0, 1}; // layer 1 horizontal, layer 2 vertical
  RealUsage ru(g);
  std::vector<RoutedNet> nets;
  const double got = routerScore(g, ru, nets);
  const double floor1 = 3.0 * 3.0 * std::exp(-2.0); // layer 1: 3 rows x 3 H edges, exp(0.5 (0 - 8) / 2)
  const double floor2 = 2.0 * 4.0 * std::exp(-2.0); // layer 2: 2 rows of V edges x 4 columns
  gScore = savedScore;
  gViaDemand.dir = savedDir;
  check(std::fabs(got - (floor1 + floor2)) < 1e-9,
        "router score: each layer's own-direction plane only (" + std::to_string(got) + " vs " +
            std::to_string(floor1 + floor2) + ")");
}

// pd39route (Part 207): the per-net multiplier file: listed nets get their value, the rest 1; an index out of
// range, a non-number, zero, a negative, a value above 1e6 or a trailing field is refused.
inline void testTimingMultFile() {
  const std::string path = "pd39route_selftest_mult.txt";
  auto write = [&](const char *text) {
    std::ofstream f(path);
    f << text;
  };
  std::vector<float> v;
  std::string err;
  size_t listed = 0;
  write("# driver strength\n0 0.25\n3 4\n");
  bool ok = loadTimingMult(path, 4, v, listed, err) && v.size() == 4 && v[0] == 0.25f && v[1] == 1.0f && v[2] == 1.0f &&
            v[3] == 4.0f && listed == 2;
  bool bad = true;
  for (const char *text : {"4 2\n", "1 x\n", "1 0\n", "1 -2\n", "1 2e6\n", "1 2 extra\n", "1 nan\n"}) {
    write(text);
    bad = bad && !loadTimingMult(path, 4, v, listed, err);
  }
  std::remove(path.c_str());
  check(ok, "timing multiplier file: listed nets get their multiplier, unlisted 1");
  check(bad, "timing multiplier file: an index out of range, a non-number, 0, a negative, above 1e6, a trailing field, NaN refused");
  check(!loadTimingMult("pd39route_selftest_no_such_file.txt", 4, v, listed, err), "timing multiplier file: a missing file refused");
}

/// Part 227: PD39ROUTE_TIMING_TREE -- the reader refuses broken files; the per-edge A and B equal the derivatives of
/// the criticality-weighted Elmore delay, found by brute force on the unit steps of a hand-made tree; TreeRowsScope
/// gives a NetTree's edges those rows, and falls back (no rows) when the driver or a sink is off the tree.
struct Step {
  int up, node;   ///< up: the step's upper step (-1: the driver) and node: the tree node its edge leads to
  double r, c; ///< the step's resistance r and capacitance c
};

// testTimingTree, part 1: the next statements of the test
template <class T0> void testTimingTreePart1(T0 &write) {
  write("# path-aware\ntree 2.1 0.5\n2 10 3 2 1 1.5 0.75 2 1 0.25\n0 5 2 1 1 1 1\n");
}

// testTimingTree, part 2: the next statements of the test
template <class T0, class T1> void testTimingTreePart2(T0 &err, T1 &ok) {
  check(ok, "timing tree file: header, nets and sinks read" + (ok ? std::string() : " (" + err + ")"));
}

// testTimingTree, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testTimingTreePart3(T0 &path, T1 &write, T2 &err, T3 &bad, T4 &pinCount) {
  for (const char *text : {"0 5 2 1 1 1 1\n",                    // no header
                           "tree 0 0.5\n", "tree 2 -1\n", "tree 2 1 x\n", "tre 2 1\n", // bad headers
                           "tree 2 1\n4 5 2 1 1 1 1\n",           // index out of range
                           "tree 2 1\n0 0 2 1 1 1 1\n",           // knet 0
                           "tree 2 1\n0 5 2 0\n",                 // no sinks
                           "tree 2 1\n0 5 2 2 1 1 1\n",           // too few sinks
                           "tree 2 1\n0 5 2 1 1 1 1 7\n",         // text after the sinks
                           "tree 2 1\n0 5 2 1 1 1 0.5\n",         // crit sums to 0.5
                           "tree 2 1\n0 5 2 1 1 -1 1\n",          // a negative cap
                           "tree 2 1\n0 5 2 1 0 1 1\n",           // the driver (pin 0) as a sink
                           "tree 2 1\n0 5 2 1 3 1 1\n",           // a pin past the net's pins
                           "tree 2 1\n0 5 nan 1 1 1 1\n",         // NaN
                           "tree 2 1\n0 5 2 1.5 1 1 1\n",         // a fractional sink count
                           "tree 2 1\n0 5 2 1 1 1 1\n0 5 2 1 1 1 1\n"}) { // a net twice
    write(text);
    TimingTree t2;
    bad = bad && !loadTimingTree(path, 4, t2, err, &pinCount);
  }
  std::remove(path.c_str());
  check(bad, "timing tree file: no header, bad headers, index out of range, knet 0, no / too few sinks, trailing "
             "text, crit not summing to 1, a negative cap, pin 0 or a pin past the net's as a sink, NaN, a fractional "
             "count, a net twice refused");
  {
    TimingTree t2;
    check(!loadTimingTree("pd39route_selftest_no_such_file.txt", 4, t2, err), "timing tree file: a missing file refused");
  }
}

// testTimingTree, part 4: the next statements of the test
template <class T0> void testTimingTreePart4(T0 &T) {
  T.um = 2.0;
  T.kp = 0.5;
  T.setLayers({0.9, 0.4, 0.1}, {0.2, 0.3, 0.1});
}

// testTimingTree, part 5: the next statements of the test
template <class T0> void testTimingTreePart5(T0 &e) {
  e.knet = 10;
  e.rdrv = 3;
}

// testTimingTree, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void testTimingTreePart7(T0 &T, T1 &order, T2 &parent, T3 &len, T4 &st, T5 &lastStep) {
  for (int v : order) {
    if (v > 0) {
      for (int k = 0; k < len[static_cast<size_t>(v)]; ++k) {
        const int up = k == 0 ? lastStep[static_cast<size_t>(parent[static_cast<size_t>(v)])] : static_cast<int>(st.size()) - 1;
        st.push_back({up, v, T.rstep, T.um * T.cstepUm});
        lastStep[static_cast<size_t>(v)] = static_cast<int>(st.size()) - 1;
      }
    }
  }
}

/// The capacitance below each step (its own c counted at the step), and the pins' at and below each node.
inline std::pair<std::vector<double>, std::vector<double>> capacitanceBelow(const std::vector<int> &parent, const std::vector<double> &cap,
                                                                            const std::vector<Step> &s) {
  // capacitance below each step: its own c / 2 counted at the step, the steps under it and the pins at and below
  std::vector<double> below(s.size(), 0.0), pinBelow(4, 0.0);
  for (int v = 3; v >= 1; --v) {
    pinBelow[static_cast<size_t>(v)] += cap[static_cast<size_t>(v)];
    if (parent[static_cast<size_t>(v)] > 0) {
      pinBelow[static_cast<size_t>(parent[static_cast<size_t>(v)])] += pinBelow[static_cast<size_t>(v)];
    }
  }
  for (size_t i = s.size(); i-- > 0;) {
    below[i] += s[i].c;
    if (s[i].up >= 0) {
      below[static_cast<size_t>(s[i].up)] += below[i];
    }
  }
  return {below, pinBelow};
}

// testTimingTreeLambdaD: the body of the helper D of testTimingTree.
template <class T0, class T1, class T2, class T3, class T4, class T5> auto testTimingTreeLambdaD(T0 &e, T1 &parent, T2 &cap, T3 &crit, T4 &st, T5 &lastStep, const std::vector<Step> &s) {
  const auto [below, pinBelow] = capacitanceBelow(parent, cap, s);
  double total = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    total += s[i].c;
  }
  for (int v = 1; v <= 3; ++v) {
    total += cap[static_cast<size_t>(v)];
  }
  double d = 0;
  for (int sink : {2, 3}) {
    double delay = e.rdrv * total;
    for (int i = lastStep[static_cast<size_t>(sink)]; i >= 0; i = st[static_cast<size_t>(i)].up) {
      // the steps under it (half its own), and the pins at and below its node
      const Step &f = s[static_cast<size_t>(i)];
      double cb = below[static_cast<size_t>(i)] - f.c / 2.0;
      cb += pinBelow[static_cast<size_t>(f.node)];
      delay += f.r * cb;
    }
    d += crit[static_cast<size_t>(sink)] * delay;
  }
  return d;
}

/// Node v's A and B by brute force: the mean change of D when a step into v gains one unit of c, or of r.
template <class Fn> std::pair<double, double> bruteForceAB(const std::vector<Step> &st, int v, double d0, const Fn &D) {
  double sa = 0, sb = 0;
  int n = 0;
  for (size_t i = 0; i < st.size(); ++i) {
    if (st[i].node == v) {
      std::vector<Step> s2 = st;
      s2[i].c += 1.0;
      sa += D(s2) - d0;
      s2 = st;
      s2[i].r += 1.0;
      sb += D(s2) - d0;
      ++n;
    }
  }
  return {sa / n, sb / n};
}

// testTimingTree, part 8: the per-net row is the special case of one sink at the driver's end: A = R_drv, B = its C_down
template <class T0, class T1, class T2, class T3> void testTimingTreePart8(T0 &T, T1 &e, T2 &A, T2 &B, const std::vector<Step> &st, T3 &D) {
  const double d0 = D(st);
  bool abOk = true;
  for (int v = 1; v <= 3; ++v) {
    const auto [sa, sb] = bruteForceAB(st, v, d0, D);
    abOk = abOk && std::fabs(sa - A[static_cast<size_t>(v)]) < 1e-9 * std::max(1.0, sa) &&
           std::fabs(sb - B[static_cast<size_t>(v)]) < 1e-9 * std::max(1.0, sb);
  }
  check(abOk, "timing tree: each edge's A and B equal the Elmore derivatives found by brute force on its unit steps");
  // the per-net row is the special case of one sink at the driver's end: A = R_drv, B = its C_down
  check(A[2] > A[1] && B[1] > B[2] && B[1] > B[3], "timing tree: A rises away from the driver, B falls toward the leaves");
  check(std::fabs(T.rowAt(e, 1.0, 2.0, 1) - (10 * (0.3 * 1.0 + 0.4 * 2.0) + 0.5 * 0.3 / 0.3)) < 1e-12,
        "timing tree: a step's row is knet x (C_l A + R_l B) + kp x C_l / max C");
  { // Part 245: PD39ROUTE_POWER_MULT scales only the tree row's power term
    TimingTree::Entry ep = e;
    ep.pm = 0.25;
    check(std::fabs(T.rowAt(ep, 1.0, 2.0, 1) - (10 * (0.3 * 1.0 + 0.4 * 2.0) + 0.25 * 0.5 * 0.3 / 0.3)) < 1e-12,
          "power multiplier: a tree step's power term is pm x kp x C_l / max C, its timing term unchanged");
  }
}

/// The global timing tree's contents, kept while a test uses its own.
struct KeptTimingTree {
  TimingTree tree;                                          ///< the kept tree's entries
  const double um = gTimingTree.um, kp = gTimingTree.kp;    ///< its scales (um, kp)
  const std::vector<double> R = gTimingTree.R, C = gTimingTree.C; ///< its layers' resistances (R) and capacitances (C)

  /// Swaps the entries with the global tree's.
  void swapEntries() {
    std::swap(tree.of, gTimingTree.of);
    std::swap(tree.entries, gTimingTree.entries);
    std::swap(tree.sinks, gTimingTree.sinks);
  }
  /// Gives the global tree its contents back (restore).
  void restore() {
    swapEntries();
    gTimingTree.um = um;
    gTimingTree.kp = kp;
    gTimingTree.setLayers(R, C);
  }
};

// testTimingTree, part 10: the next statements of the test
inline void testTimingTreePart10() {
  gTimingTree.um = 2.0;
  gTimingTree.kp = 0.5;
  gTimingTree.setLayers({0.9, 0.4, 0.1}, {0.2, 0.3, 0.1});
  gTimingTree.of = {0};
}

// testTimingTree, part 11: nodes: (0,0) driver, (1,0), (2,0) = node 1 (non-critical pin), (2,1) = sink 2, (3,0) (4,0) (5,0) = sink 3;
template <class T0> void testTimingTreePart11(T0 &ge) {
  ge.s0 = 0;
  ge.s1 = 3;
  gTimingTree.entries = {ge};
  // nodes: (0,0) driver, (1,0), (2,0) = node 1 (non-critical pin), (2,1) = sink 2, (3,0) (4,0) (5,0) = sink 3;
  // the net's pins: 0 the driver, 1 at (2,0), 2 at (2,1), 3 at (5,0)
  gTimingTree.sinks = {{1, 0.5, 0.0}, {2, 2.0, 0.75}, {3, 1.0, 0.25}};
}

// testTimingTree, part 12: the next statements of the test
template <class T0> void testTimingTreePart12(T0 &t) {
  t.nodes = {{0, 0}, {1, 0}, {2, 0}, {2, 1}, {3, 0}, {4, 0}, {5, 0}};
}

// testTimingTree, part 13: the next statements of the test
template <class T0, class T1> void testTimingTreePart13(T0 &t, T1 &edge) {
  edge(1, 0); // listed against the root's direction, so the scope must orient it
  edge(1, 2);
  edge(2, 3);
  edge(2, 4);
  edge(4, 5);
  edge(5, 6);
  t.adj.assign(t.nodes.size(), {});
  for (size_t i = 0; i < t.edges.size(); ++i) {
    t.adj[static_cast<size_t>(t.edges[i].a)].push_back(static_cast<int>(i));
    t.adj[static_cast<size_t>(t.edges[i].b)].push_back(static_cast<int>(i));
  }
}

// testTimingTree, part 14: the next statements of the test
template <class T0> void testTimingTreePart14(T0 &n) {
  n.id = 0;
  n.pins = {Pin{0, 0, 1}, Pin{2, 0, 1}, Pin{2, 1, 1}, Pin{5, 0, 1}};
}

// testTimingTree, part 15: the next statements of the test
template <class T0> void testTimingTreePart15(T0 &rowBias) {
  tLayerBias = rowBias;
}

// testTimingTree, part 16: edge 0 (0-1) and edge 1 (1-2) are the first and second steps of the hand tree's 2-step edge; edge 2 (2-3)
template <class T0, class T1, class T2, class T3, class T4, class T5> void testTimingTreePart16(T0 &A, T1 &B, T2 &ge, T3 &t, T4 &n, T5 &scopeOk) {
  {
    TreeRowsScope sc(&n, t, 3);
    scopeOk = tEdgeRows != nullptr;
    if (scopeOk) {
      // edge 0 (0-1) and edge 1 (1-2) are the first and second steps of the hand tree's 2-step edge; edge 2 (2-3)
      // its 1-step edge to sink 2; edges 3-5 the 3-step edge to sink 3: each step's A, B from nodeAB on unit steps
      const std::vector<int> o2 = {0, 1, 2, 3, 4, 5, 6}, p2 = {-1, 0, 1, 2, 2, 4, 5}, l2 = {0, 1, 1, 1, 1, 1, 1};
      const std::vector<double> c2 = {0, 0, 0.5, 2, 0, 0, 1}, k2 = {0, 0, 0, 0.75, 0, 0, 0.25};
      std::vector<double> A2, B2;
      gTimingTree.nodeAB(ge, {o2, p2, l2, c2, k2}, A2, B2);
      const int child[6] = {1, 2, 3, 4, 5, 6};
      for (int ei = 0; ei < 6; ++ei) {
        for (int l = 0; l < 3; ++l) {
          scopeOk = scopeOk && std::fabs(tEdgeRows[ei * 3 + l] -
                                         gTimingTree.rowAt(ge, A2[static_cast<size_t>(child[ei])],
                                                           B2[static_cast<size_t>(child[ei])], static_cast<size_t>(l))) < 1e-12;
        }
      }
      // and the unit steps averaged per hand-tree edge give nodeAB's A on the 2-step edge
      scopeOk = scopeOk && std::fabs((A2[1] + A2[2]) / 2 - A[1]) < 1e-12 && std::fabs((B2[4] + B2[5] + B2[6]) / 3 - B[3]) < 1e-12;
    }
  }
  check(scopeOk && tEdgeRows == nullptr, "timing tree: TreeRowsScope gives each NetTree edge its path-aware row, "
                                         "oriented from the driver, and restores on exit");
}

// testTimingTree, part 17: the next statements of the test
template <class T0, class T1, class T2> void testTimingTreePart17(KeptTimingTree &kept, T0 &t, T1 &n, T2 &keepBias, size_t fb0) {
  n.pins[2].x = 9; // a sink off the tree
  {
    TreeRowsScope sc(&n, t, 3);
    check(tEdgeRows == nullptr && gTimingTree.fellBack.load() == fb0 + 1,
          "timing tree: a sink off the tree falls back to the net's row (counted)");
  }
  n.pins[2].x = 2;
  tLayerBias = nullptr;
  {
    TreeRowsScope sc(&n, t, 3);
    check(tEdgeRows == nullptr, "timing tree: an unbiased net (no tLayerBias) gets no rows");
  }
  tLayerBias = keepBias;
  kept.restore();
}

/// Adds the unit edge between two nodes of a tree.
inline void addUnitEdge(NetTree &t, int a, int b) {
  NetTree::Edge ed{};
  ed.a = a;
  ed.b = b;
  ed.horizontal = t.nodes[static_cast<size_t>(a)].y == t.nodes[static_cast<size_t>(b)].y;
  ed.cross = ed.horizontal ? t.nodes[static_cast<size_t>(a)].y : t.nodes[static_cast<size_t>(a)].x;
  ed.lo = ed.horizontal ? std::min(t.nodes[static_cast<size_t>(a)].x, t.nodes[static_cast<size_t>(b)].x)
                        : std::min(t.nodes[static_cast<size_t>(a)].y, t.nodes[static_cast<size_t>(b)].y);
  ed.hi = ed.lo + 1;
  t.edges.push_back(ed);
}

/// Whether the timing tree file was read right: two nets with their sinks and constants.
inline bool treeReadRight(const TimingTree &tt) {
  return tt.of == std::vector<int32_t>({1, -1, 0, -1}) &&
         tt.entries.size() == 2 && tt.sinks.size() == 3 && tt.um == 2.1 && tt.kp == 0.5 &&
         tt.entries[0].knet == 10 && tt.entries[0].rdrv == 3 && tt.entries[0].s1 - tt.entries[0].s0 == 2 &&
         tt.sinks[1].pin == 2 && tt.sinks[1].crit == 0.25;
}

/// Reads the timing tree file, and checks that broken ones are refused.
inline void readTreeFile(TimingTree &tt) {
  const std::string path = "pd39route_selftest_tree.txt";
  const auto write = writerTo(path);
  std::string err;
  testTimingTreePart1(write);
  bool ok = loadTimingTree(path, 4, tt, err) && treeReadRight(tt);
  testTimingTreePart2(err, ok);
  bool bad = true;
  const std::vector<size_t> pinCount = {3, 2, 3, 2};
  testTimingTreePart3(path, write, err, bad, pinCount);
}

/// The tree's rows as the layer assignment sees them: a net with a timing entry gets its steps' rows, others fall back.
inline void checkTreeRowsInAssignment(const TimingTree::Entry &e, std::vector<double> &A, std::vector<double> &B) {
  KeptTimingTree kept;
  kept.swapEntries();
  testTimingTreePart10();
  TimingTree::Entry ge = e;
  testTimingTreePart11(ge);
  NetTree t;
  testTimingTreePart12(t);
  auto edge = [&](int a, int b) { addUnitEdge(t, a, b); };
  testTimingTreePart13(t, edge);
  Net n;
  testTimingTreePart14(n);
  const double rowBias[3] = {1, 1, 1};
  const double *keepBias = tLayerBias;
  testTimingTreePart15(rowBias);
  bool scopeOk = true;
  testTimingTreePart16(A, B, ge, t, n, scopeOk);
  const size_t fb0 = gTimingTree.fellBack.load();
  testTimingTreePart17(kept, t, n, keepBias, fb0);
}

inline void testTimingTree() {
  TimingTree T;
  readTreeFile(T);
  testTimingTreePart4(T);
  TimingTree::Entry e;
  testTimingTreePart5(e);
  const std::vector<int> order = {0, 1, 2, 3}, parent = {-1, 0, 1, 1}, len = {0, 2, 1, 3};
  const std::vector<double> cap = {0, 0.5, 2, 1}, crit = {0, 0, 0.75, 0.25};
  std::vector<double> A, B;
  T.nodeAB(e, {order, parent, len, cap, crit}, A, B);
  std::vector<Step> st;
  std::vector<int> lastStep(4, -1); // the last step into each node
  testTimingTreePart7(T, order, parent, len, st, lastStep);
  auto D = [&](const std::vector<Step> &s) { return testTimingTreeLambdaD(e, parent, cap, crit, st, lastStep, s); };
  testTimingTreePart8(T, e, A, B, st, D);
  checkTreeRowsInAssignment(e, A, B);
}

/// A listed net gets its own row and the row's maximum, an unlisted one its class row.
inline void checkTimingRowScopes() {
  TimingLayerModel keep = gTiming;
  gTiming = TimingLayerModel{};
  gTiming.on = true;
  gTiming.slack = {-1.0f, -1.0f};
  gTiming.relR = {1.0, 0.5, 0.01};
  gTiming.k[3] = 10;
  gTiming.classify();
  gTiming.rowOf = {-1, 0};
  gTiming.rowVals = {2.0, 7.0, 1.0};
  gTiming.rowL = 3;
  Net a, b;
  a.id = 0;
  b.id = 1;
  {
    LayerBiasScope sa(&a);
    check(tLayerBias == gTiming.bias[3].data() && tLayerBiasMax == 10.0, "timing rows: an unlisted net keeps its class row");
  }
  {
    LayerBiasScope sb(&b);
    check(tLayerBias && tLayerBias[0] == 2.0 && tLayerBias[1] == 7.0 && tLayerBias[2] == 1.0 && tLayerBiasMax == 7.0,
          "timing rows: a listed net gets its own row and its row's maximum");
  }
  check(tLayerBias == nullptr, "timing rows: the scope restores the previous row");
  gTiming = keep;
}

// Part 215: PD39ROUTE_TIMING_ROWS -- the file's rows reach the nets listed, the rest keep their class rows.
inline void testTimingRowsFile() {
  const std::string path = "pd39route_selftest_rows.txt";
  const auto write = writerTo(path);
  std::vector<int32_t> rowOf;
  std::vector<double> vals;
  std::string err;
  write("# elmore\n2 1 0.5 0\n0 0 0 3\n");
  bool ok = loadTimingRows(path, 4, 3, rowOf, vals, err) && rowOf == std::vector<int32_t>({1, -1, 0, -1}) &&
            vals == std::vector<double>({1, 0.5, 0, 0, 0, 3});
  bool bad = true;
  for (const char *text : {"4 1 1 1\n", "1 1 1\n", "1 1 1 1 1\n", "1 1 x 1\n", "1 1 -1 1\n", "1 1 2e6 1\n",
                           "1 1 nan 1\n", "1 1 1 1\n1 2 2 2\n"}) {
    write(text);
    bad = bad && !loadTimingRows(path, 4, 3, rowOf, vals, err);
  }
  std::remove(path.c_str());
  check(ok, "timing rows file: listed nets get their row, the rest none");
  check(bad, "timing rows file: index out of range, too few / many values, a non-number, a negative, above 1e6, NaN, "
             "a net listed twice refused");
  check(!loadTimingRows("pd39route_selftest_no_such_file.txt", 4, 3, rowOf, vals, err), "timing rows file: a missing file refused");
  checkTimingRowScopes();
}

// Part 279: PD39ROUTE_LA_FIRST -- listed nets first in the file's order, the rest as they were.
inline void testLaFirst() {
  const std::string path = "pd39route_selftest_lafirst.txt";
  auto write = [&](const char *text) {
    std::ofstream f(path);
    f << text;
  };
  std::vector<int32_t> rank;
  size_t listed = 0;
  std::string err;
  write("# most critical first\n3\n1\n");
  bool ok = loadLaFirst(path, 5, rank, listed, err) && listed == 2 && rank == std::vector<int32_t>({-1, 1, -1, 0, -1});
  check(ok, "nets-first file: each listed net gets its line's rank");
  // positions 0..4 hold ids 4, 3, 2, 1, 0; NTHU's order of positions is 2, 0, 4, 3, 1
  std::vector<size_t> order{2, 0, 4, 3, 1};
  check(laApplyFirst(order, {4, 3, 2, 1, 0}, rank) == 2 && order == std::vector<size_t>({1, 3, 2, 0, 4}),
        "nets-first order: by id not position, file order first, the others keep theirs");
  bool bad = true;
  for (const char *text : {"5\n", "-1\n", "x\n", "1 2\n", "1\n1\n"}) {
    write(text);
    bad = bad && !loadLaFirst(path, 5, rank, listed, err);
  }
  check(bad, "nets-first file: index out of range, negative, a non-number, two on a line, a net twice refused");
  std::remove(path.c_str());
  check(!loadLaFirst("pd39route_selftest_no_such_file.txt", 5, rank, listed, err), "nets-first file: a missing file refused");
}

/// A rectilinear walk of random legs, some repeated, a few layer changes and jumps among them.
template <class Rnd> std::vector<Seg> randomWalk(Rnd &rnd, int span, int legsN) {
  std::vector<Seg> segs;
  int x = rnd(span), y = rnd(span);
  for (int k = 0; k < legsN; ++k) {
    const int kind = rnd(20);
    if (kind == 0) { // a via (dropped as a leg)
      segs.push_back({x, y, 0, x, y, 1});
      continue;
    }
    if (kind == 1) { // a jump: a new start, maybe disconnected
      x = rnd(span), y = rnd(span);
      continue;
    }
    if (kind == 2 && !segs.empty()) { // repeat an earlier leg (a cycle)
      segs.push_back(segs[static_cast<size_t>(rnd(static_cast<int>(segs.size())))]);
      continue;
    }
    int nx = x, ny = y;
    if (rnd(2)) {
      nx = rnd(span);
    } else {
      ny = rnd(span);
    }
    segs.push_back({x, y, 0, nx, ny, 0});
    x = nx, y = ny;
  }
  return segs;
}

/// A random tile on a segment, its ends included.
template <class Rnd> Point randomTileOn(Rnd &rnd, const Seg &sg) {
  if (sg.y1 == sg.y2) {
    return {std::min(sg.x1, sg.x2) + rnd(std::abs(sg.x2 - sg.x1) + 1), sg.y1};
  }
  return {sg.x1, std::min(sg.y1, sg.y2) + rnd(std::abs(sg.y2 - sg.y1) + 1)};
}

/// Up to 11 random pins, about half of them on the wire.
template <class Rnd> std::vector<Point> randomPins(Rnd &rnd, const std::vector<Seg> &segs, int span) {
  std::vector<Point> pins;
  for (int k = rnd(12); k-- > 0;) {
    if (!segs.empty() && rnd(2)) { // on a segment's end or interior
      pins.push_back(randomTileOn(rnd, segs[static_cast<size_t>(rnd(static_cast<int>(segs.size())))]));
    } else {
      pins.push_back({rnd(span), rnd(span)});
    }
  }
  return pins;
}

/// Whether two trees are the same: nodes in order, edges and adjacency.
inline bool sameTree(const NetTree &a, const NetTree &b) {
  auto sameNode = [](const Point &p, const Point &q) { return p.x == q.x && p.y == q.y; };
  auto sameEdge = [](const NetTree::Edge &e, const NetTree::Edge &f) {
    return e.a == f.a && e.b == f.b && e.horizontal == f.horizontal && e.cross == f.cross && e.lo == f.lo && e.hi == f.hi;
  };
  return a.adj == b.adj && std::equal(a.nodes.begin(), a.nodes.end(), b.nodes.begin(), b.nodes.end(), sameNode) &&
         std::equal(a.edges.begin(), a.edges.end(), b.edges.begin(), b.edges.end(), sameEdge);
}

// pd39route (Part 133): buildNetTree equals buildNetTreeReference -- nodes
// (order included), edges, adjacency and the return value -- on 3000 random
// nets: rectilinear walks with repeated and overlapping legs (cycles), a few
// layer-change segments, pins on and off the wire, with and
// without dropCycles, from 1 to ~1500 legs.
// testBuildNetTreeMatchesReference, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testBuildNetTreeMatchesReferencePart1(T0 &rnd, T1 &same, T2 &sawCycleFail, T3 &sawPinNode, T4 &trials) {
  for (int trial = 0; trial < 3000; ++trial) {
    const int span = 8 + rnd(60);
    const int legsN = trial % 100 == 0 ? 500 + rnd(1000) : 1 + rnd(40);
    const std::vector<Seg> segs = randomWalk(rnd, span, legsN);
    const std::vector<Point> pins = randomPins(rnd, segs, span);
    for (int mode = 0; mode < 4; ++mode) {
      const bool drop = mode & 1;
      const std::vector<Point> *pp = (mode & 2) ? &pins : nullptr;
      NetTree a, b;
      bool ra = buildNetTree(segs, a, drop, pp), rb = buildNetTreeReference(segs, b, drop, pp);
      const bool eq = ra == rb && sameTree(a, b);
      same = same && eq;
      sawCycleFail = sawCycleFail || (!drop && !rb);
      if (pp) {
        NetTree c;
        buildNetTreeReference(segs, c, drop, nullptr);
        sawPinNode = sawPinNode || c.nodes.size() < b.nodes.size();
      }
      ++trials;
    }
  }
}

// testBuildNetTreeMatchesReference, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void testBuildNetTreeMatchesReferencePart2(T0 &same, T1 &sawCycleFail, T2 &sawPinNode, T3 &trials) {
  check(same, "tree builder (O(n log n)) = the reference on " + std::to_string(trials) +
                  " random nets: nodes in order, edges, adjacency, result");
  check(sawCycleFail && sawPinNode, "tree builder fixtures cover a rejected cycle and a pin that adds a node");
}

inline void testBuildNetTreeMatchesReference() {
  unsigned st = 2026;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  bool same = true, sawCycleFail = false, sawPinNode = false;
  int trials = 0;
  testBuildNetTreeMatchesReferencePart1(rnd, same, sawCycleFail, sawPinNode, trials);
  testBuildNetTreeMatchesReferencePart2(same, sawCycleFail, sawPinNode, trials);
}

/// The 300-box fixture run under priorities: every position once, after every earlier overlapping one.
inline void checkPrioritisedDagOrder() {
  const std::vector<NetBox> b = randomBoxes(77);
  CellsOfFn cellsOf = [&](size_t k, std::vector<uint32_t> &out) {
    for (int cy = b[k].y0 / 4; cy <= b[k].y1 / 4; ++cy) {
      for (int cx = b[k].x0 / 4; cx <= b[k].x1 / 4; ++cx) {
        out.push_back(static_cast<uint32_t>(cy * 16 + cx));
      }
    }
  };
  std::function<double(size_t)> weight = [&](size_t k) { return 1.0 + (k * 7919) % 13; };
  TicketLog log(b.size());
  runCommutingDagFn(b.size(), 256, cellsOf, 4, [&](size_t k) { log.run(k); }, &weight);
  check(log.allRan() && log.inOrder(b), "critical path first: every position runs once, after every earlier overlapping one");
}

// pd39route (Part 132): critical-path-first scheduling. A hand-checked
// graph -- 0 -> 1 -> 3, 0 -> 2, weights 1, 5, 1, 2 -- has bottom levels
// 8, 7, 1, 2; the replay on 1 thread runs every task (finish = total work);
// and the 300-box fixture under priorities still runs each position after
// every earlier overlapping one.
inline void testCriticalPathFirstDag() {
  CommutingDagPlan p;
  p.n = 4;
  p.succStart = {0, 2, 3, 3, 3};
  p.succ = {1, 2, 3};
  p.indeg = {0, 1, 1, 1};
  const std::vector<double> w = {1, 5, 1, 2};
  setCriticalPathPriority(p, [&](size_t k) { return w[k]; });
  check(p.prio == std::vector<float>({8, 7, 1, 2}), "critical path first: bottom levels 8, 7, 1, 2");
  DagReadyOrder o{p.prio.data()};
  check(o(2, 1) && !o(1, 2), "critical path first: the larger bottom level runs first");
  std::vector<float> t = {1, 5, 1, 2};
  check(simulateDagSchedule(p, t, 1, o) == 9.0f, "schedule replay, 1 thread: finishes at the total work (9)");
  check(simulateDagSchedule(p, t, 2, o) == 8.0f, "schedule replay, 2 threads: finishes at the critical path (8)");
  checkPrioritisedDagOrder();
}

// pd37route: threaded layer assignment equals the sequential one byte for
// byte -- 2008 cost (NTHU) and the 2024 score with via demand -- on a
// congested 48 x 48 x 4 fixture with 400 random nets, at 1 and 4 threads.
// Control: the same nets taken in reverse, ignoring overlap, must route
// differently, or the fixture would not show that order matters.
// testThreadedLayerAssignmentIsExact, part 1: the next statements of the test
template <class T0, class T1> void testThreadedLayerAssignmentIsExactPart1(T0 &gr, T1 &rnd) {
  for (int i = 0; i < 400; ++i) {
    int np = 2 + rnd(3), cx = rnd(48), cy = rnd(48);
    gr += "n" + std::to_string(i) + " " + std::to_string(i) + " " + std::to_string(np) + " 1\n";
    for (int k = 0; k < np; ++k) {
      int x = std::min(47, std::max(0, cx + rnd(13) - 6)), y = std::min(47, std::max(0, cy + rnd(13) - 6));
      gr += std::to_string(x * 10 + 5) + " " + std::to_string(y * 10 + 5) + " 1\n";
    }
  }
  gr += "0\n";
}

// testThreadedLayerAssignmentIsExact, part 2: the next statements of the test
template <class T0> void testThreadedLayerAssignmentIsExactPart2(T0 &cs) {
  cs.model = CostModel::kPresentDemand;
}

// testThreadedLayerAssignmentIsExact, part 3: the next statements of the test
template <class T0> void testThreadedLayerAssignmentIsExactPart3(T0 &ps) {
  ps.rounds = 3;
}

// testThreadedLayerAssignmentIsExactLambdaRun: the body of the helper run of testThreadedLayerAssignmentIsExact.
template <class T0, class T1> auto testThreadedLayerAssignmentIsExactLambdaRun(T0 &base, T1 &g, int threads, bool ignoreOverlap) {
  std::vector<RoutedNet> nets = base.nets;
  int savedT = gThreads;
  gThreads = threads;
  gCommuteTestIgnoreOverlap = ignoreOverlap;
  negotiateViaAssignment(g, nets, {0, 20, 1.0, HistKnobs(), HistKnobs(), LaMode::kNthu, true});
  gThreads = savedT;
  gCommuteTestIgnoreOverlap = false;
  std::vector<std::vector<Seg>> out;
  for (const RoutedNet &rn : nets) {
    out.push_back(rn.segs);
  }
  return out;
}

// testThreadedLayerAssignmentIsExact, part 4: the next statements of the test
inline void testThreadedLayerAssignmentIsExactPart4() {
  gPattern3D.passes = 2; // the 3D passes run after round 0, threaded too
  gPattern3D.mode2008 = true;
}

// testThreadedLayerAssignmentIsExact, part 5: the next statements of the test
template <class T0, class T1, class T2> void testThreadedLayerAssignmentIsExactPart5(T0 &same, T1 &seq, T2 &par) {
  check(same(seq, par), "threaded layer assignment + 3D passes (2008 cost): 4 threads = 1 thread, byte for byte");
  gLaCrit = 1; // Part 132: critical path first changes the order only
}

// testThreadedLayerAssignmentIsExact, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3> void testThreadedLayerAssignmentIsExactPart6(T0 &same, T1 &seq, T2 &rev, T3 &crit) {
  gLaCrit = 0;
  check(same(seq, crit), "threaded layer assignment, critical path first (2008 cost): 4 threads = 1 thread");
  check(!same(seq, rev), "control: reversed order, overlap ignored, routes differently (the order matters)");
}

// testThreadedLayerAssignmentIsExact, part 7: the next statements of the test
template <class T0> void testThreadedLayerAssignmentIsExactPart7(T0 &g) {
  gViaDemand.on = true;
  gViaDemand.dir = {-1, 1, 0, 1};
  gScore.on = true;
  gScore.w = {5, 5, 5, 5};
  gScore.unitVia = 4;
  gScore.capH.assign(g.hCount(), 0.0);
  gScore.capV.assign(g.vCount(), 0.0);
  gScore.capIdxH.clear();
  gScore.capIdxV.clear();
  gScore.lossTable.clear();
  gScore.unitLength = 0.5;
  gScore.xPitch.assign(g.nx - 1, 1);
  gScore.yPitch.assign(g.ny - 1, 1);
  gPattern3D.mode2008 = false;
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      gScore.capH[g.hIndex(x, y, 2)] = 1;
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      gScore.capV[g.vIndex(x, y, 1)] = 1;
      gScore.capV[g.vIndex(x, y, 3)] = 1;
    }
  }
}
