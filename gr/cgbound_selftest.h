// cgbound_selftest.h -- cgbound's self test: instances with known answers, and broken ones that must be caught
// Part of cgbound.cpp (Part 286: split so no file or function exceeds Teamscale's size limits); included once, inside
// cgbound.cpp, after the other cgbound headers.

#pragma once

namespace {

// ---------------------------------------------------------------------------
// Self test
// ---------------------------------------------------------------------------

int failures = 0;
void check(bool c, const std::string &what) {
  std::cout << (c ? "  ok   " : "  FAIL ") << what << "\n";
  if (!c) {
    ++failures;
  }
}

Design parseText(const std::string &path, const std::string &text) {
  std::ofstream(path) << text;
  Design d = readGr(path);
  std::remove(path.c_str());
  return d;
}

// A 3 x 3 grid graph with pseudo-random edge lengths (len), nodes numbered row by row.
Graph grid3x3(std::vector<double> &len) {
  Graph G;
  G.w = 3;
  G.nNodes = 9;
  G.adj.assign(9, {});
  unsigned seed = 7;
  auto rnd = [&]() {
    seed = seed * 1103515245u + 12345u;
    return 0.1 + (seed >> 16) % 100 / 25.0;
  };
  for (int y = 0; y < 3; ++y) {
    for (int x = 0; x < 3; ++x) {
      int v = y * 3 + x;
      if (x + 1 < 3) {
        G.adj[v].push_back({v + 1, static_cast<int>(G.edges.size())});
        G.adj[v + 1].push_back({v, static_cast<int>(G.edges.size())});
        G.edges.push_back({v, v + 1, 1});
        len.push_back(rnd());
      }
      if (y + 1 < 3) {
        G.adj[v].push_back({v + 3, static_cast<int>(G.edges.size())});
        G.adj[v + 3].push_back({v, static_cast<int>(G.edges.size())});
        G.edges.push_back({v, v + 3, 1});
        len.push_back(rnd());
      }
    }
  }
  return G;
}

// The MST cost of the subgraph induced by the nodes flagged in `in` (Prim from node 0), or kInf when it is not connected.
double inducedMst(const Graph &G, const std::vector<double> &len, const std::vector<char> &in) {
  std::vector<char> done(9, 0);
  std::vector<double> key(9, kInf);
  key[0] = 0;
  double tot = 0;
  int cnt = 0, need = 0;
  for (int v = 0; v < 9; ++v) {
    need += in[v];
  }
  for (;;) {
    int u = -1;
    for (int v = 0; v < 9; ++v) {
      if (in[v] && !done[v] && key[v] < kInf && (u < 0 || key[v] < key[u])) {
        u = v;
      }
    }
    if (u < 0) {
      break;
    }
    done[u] = 1;
    tot += key[u];
    ++cnt;
    for (auto [w, e] : G.adj[u]) {
      if (in[w] && !done[w] && len[e] < key[w]) {
        key[w] = len[e];
      }
    }
  }
  return cnt == need ? tot : kInf;
}

// The exact Steiner tree cost by brute force: the best MST over every choice of Steiner nodes among the other five.
double bruteSteiner(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms) {
  double best = kInf;
  std::vector<int> others{1, 3, 4, 5, 7};
  for (int m = 0; m < 32; ++m) {
    std::vector<char> in(9, 0);
    for (int t : terms) {
      in[t] = 1;
    }
    for (int i = 0; i < 5; ++i) {
      if (m >> i & 1) {
        in[others[i]] = 1;
      }
    }
    best = std::min(best, inducedMst(G, len, in));
  }
  return best;
}

// Dreyfus-Wagner against brute force (every set of Steiner nodes: the MST of the induced subgraph, if connected)
// on a 3 x 3 grid with assorted lengths.
void testSteinerExact() {
  std::vector<double> len;
  Graph G = grid3x3(len);
  std::vector<int> terms{0, 2, 6, 8};
  Scratch s;
  std::vector<int> tree;
  double dw = dreyfusWagner(G, len, terms, s, &tree);
  double bf = bruteSteiner(G, len, terms);
  double tc = treeCost(tree, len);
  check(std::fabs(dw - bf) < 1e-9, "Dreyfus-Wagner equals brute force on a 3 x 3 grid, 4 corners (" +
                                       std::to_string(dw) + " vs " + std::to_string(bf) + ")");
  check(std::fabs(tc - dw) < 1e-9, "its reconstructed tree costs what it reports");
  std::vector<int> spt;
  shortestPathTree(G, len, terms, s, spt);
  double sc = treeCost(spt, len);
  check(sc >= dw - 1e-9, "the shortest-path heuristic is never below the exact Steiner tree");
}

// Three nets must cross a 1-tile-wide corridor whose edges hold one net: forced overflow 8 (lpbound's test).
void testForcedCorridor() {
  Design d = parseText("cgbound_selftest_corridor.gr",
                       "grid 3 1 2\nvertical capacity 0 0\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 3\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\nc 2 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{0, 0, 2, 0};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  Settings st;
  st.trace = false;
  st.threads = 2;
  Result res = solve(G, nets, st);
  check(res.converged && std::fabs(res.lower - 8.0) < 1e-6 && std::fabs(res.master - 8.0) < 1e-6,
        "forced corridor: certified 8 = fractional optimum 8 (got " + std::to_string(res.lower) + " / " +
            std::to_string(res.master) + ")");
}

// A detour exists: two nets between the left and right ends of a 3 x 2 grid whose bottom row holds one net and
// whose top row holds one: zero overflow is reachable, so the bound must stay at 0 while the master finds 0.
void testDetourZero() {
  Design d = parseText("cgbound_selftest_detour.gr",
                       "grid 3 2 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 2\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{0, 0, 2, 1};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  Settings st;
  st.trace = false;
  st.threads = 2;
  Result res = solve(G, nets, st);
  check(res.converged && res.lower <= 1e-6 && res.master <= 1e-6,
        "detour available: bound 0 and fractional routing 0 (got " + std::to_string(res.lower) + " / " +
            std::to_string(res.master) + ")");
}

// --seed: a route for the detour instance with both nets on the bottom row -- read back, it gives each net the two
// bottom-row edges, and seeded the solve still converges to 0.
void testSeed() {
  Design d = parseText("cgbound_selftest_seed.gr",
                       "grid 3 2 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 2\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{0, 0, 2, 1};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  const std::string path = "cgbound_selftest_seed.route";
  std::ofstream(path) << "a 0 1\n(5,5,1)-(25,5,1)\n!\nb 1 3\n(5,5,1)-(25,5,1)\n(5,5,1)-(5,5,2)\n!\nzz 9 1\n(5,5,1)-(15,5,1)\n!\n";
  size_t found = 0;
  std::vector<std::vector<int>> seed = readSeed(path, d.grid, G, nets, found);
  std::remove(path.c_str());
  int h00 = G.gridEdge.at(Graph::key(0, 0, 0)), h10 = G.gridEdge.at(Graph::key(1, 0, 0));
  std::vector<int> want{std::min(h00, h10), std::max(h00, h10)};
  check(found == 2 && seed.size() == 2 && seed[0] == want && seed[1] == want,
        "seed route read back: both nets on the bottom-row edges, the via and the unknown net skipped");
  Settings st;
  st.trace = false;
  st.threads = 2;
  Result res = solve(G, nets, st, &seed);
  check(res.converged && res.lower <= 1e-6 && res.master <= 1e-6, "seeded with an overflowing route, still 0 / 0");
}

// The same corridor with the region cut to the middle tile: the end pins fall outside and merge into O, so every
// net costs 0 and the bound must fall to 0 (never above what the whole-chip problem forces).
void testOutsideMergeOnlyLowers() {
  Design d = parseText("cgbound_selftest_merge.gr",
                       "grid 3 1 2\nvertical capacity 0 0\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 3\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\nc 2 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{1, 0, 1, 0};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  check(nets.empty(), "middle-tile region: both ends merge into O, no net has two nodes");
}

/// The small random-number rule the random instances are drawn with: the same draws on every machine.
struct SmallRandom {
  unsigned seed; ///< the seed, and the state after each draw
  /// A number from 0 to m - 1.
  int operator()(int m) {
    seed = seed * 1103515245u + 12345u;
    return static_cast<int>((seed >> 16) % static_cast<unsigned>(m));
  }
};

/// One random instance: a 5 x 5 chip, its whole area as the region, and its nets on the region graph.
struct RandomCase {
  Design d; ///< the design (d)
  Region r{0, 0, 4, 4}; ///< the region (r)
  Graph G; ///< the graph (G)
  std::vector<NetTerms> nets; ///< the nets
};

/// Draws a random case: an instance of nNets nets with 2 to 4 pins each; path is the temporary file its text passes through.
RandomCase randomCase(const char *path, int nNets, SmallRandom &rnd) {
  std::string gr = "grid 5 5 2\nvertical capacity 0 4\nhorizontal capacity 4 0\nminimum width 1 1\n"
                   "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net " + std::to_string(nNets) + "\n";
  for (int k = 0; k < nNets; ++k) {
    int np = 2 + rnd(3);
    gr += "n" + std::to_string(k) + " " + std::to_string(k) + " " + std::to_string(np) + " 1\n";
    for (int p = 0; p < np; ++p) {
      gr += std::to_string(5 + 10 * rnd(5)) + " " + std::to_string(5 + 10 * rnd(5)) + " 1\n";
    }
  }
  gr += "0\n";
  RandomCase c;
  c.d = parseText(path, gr);
  c.G = buildGraph(c.d.grid, c.r);
  c.nets = buildNets(c.d, c.r, c.G.nNodes - 1);
  return c;
}

/// The solver settings of the random instances: no trace, two threads, a tight gap.
Settings randomCaseSettings() {
  Settings st;
  st.trace = false;
  st.threads = 2;
  st.gapTol = 1e-6;
  return st;
}

/// Random edge lengths for graph G, about a third of them zero, each raised by kEps as in pricing.
std::vector<double> randomLengths(const Graph &G, SmallRandom &rnd) {
  std::vector<double> len;
  for (size_t e = 0; e < G.edges.size(); ++e) {
    len.push_back((rnd(3) == 0 ? 0.0 : rnd(100) / 100.0) + kEps);
  }
  return len;
}

/// True when the edges of `tree` join all of terms.
bool joinsAll(const Graph &G, const std::vector<int> &tree, const std::vector<int> &terms) {
  std::vector<double> len(G.edges.size(), 1.0);
  for (int e : tree) {
    len[e] = 0.0;
  }
  return freeGroups(G, len, terms).size() == 1;
}

// Part 304: on random nets of 5 to 8 pins, the large-net bound is never above the exact tree, its tree joins every pin
// and is never below it, and one pin per free group (exact 8) gives the exact cost.
void testLargeNetBound() {
  SmallRandom rnd{29};
  bool below = true, joined = true, tight = true;
  double sumBound = 0, sumExact = 0;
  Scratch s;
  for (int trial = 0; trial < 300; ++trial) {
    const Graph G = randomCase("cgbound_selftest_large.gr", 1, rnd).G;
    const std::vector<double> len = randomLengths(G, rnd);
    std::vector<int> terms;
    for (int want = 5 + rnd(4); static_cast<int>(terms.size()) < want;) {
      const int t = rnd(G.nNodes - 1); // not O: the window is the whole chip, so O has no edges
      if (std::find(terms.begin(), terms.end(), t) == terms.end()) {
        terms.push_back(t);
      }
    }
    std::vector<int> tree;
    const double exact = dreyfusWagner(G, len, terms, s, nullptr);
    const double bound = boundLargeNet(G, len, terms, 2, s, tree);
    below = below && bound <= exact + 1e-9;
    joined = joined && joinsAll(G, tree, terms) && treeCost(tree, len) >= exact - 1e-9;
    tight = tight && std::fabs(boundLargeNet(G, len, terms, 8, s, tree) - exact) < 1e-8;
    sumBound += bound;
    sumExact += exact;
  }
  check(below, "the large-net bound is never above the exact tree (300 random nets; in sum " +
                   std::to_string(sumBound / sumExact) + " of it)");
  check(joined, "its tree joins every pin and costs no less than the exact tree");
  check(tight, "with one pin per free group it equals the exact tree");
}

// Random small instances: the certified bound never exceeds the fractional routing's overflow (weak duality), and
// with every net exact it reaches it at convergence.
void testRandomTight() {
  SmallRandom rnd{11};
  bool ok = true, tight = true;
  for (int trial = 0; trial < 6; ++trial) {
    RandomCase rc = randomCase("cgbound_selftest_random.gr", 14, rnd);
    const Graph &G = rc.G;
    const std::vector<NetTerms> &nets = rc.nets;
    Settings st = randomCaseSettings();
    Result res = solve(G, nets, st);
    ok = ok && res.lower <= res.master + 1e-6;
    if (!(res.converged && res.allExact && std::fabs(res.lower - res.master) < 1e-4)) {
      std::cout << "    trial " << trial << ": converged " << res.converged << ", exact " << res.allExact << ", bound "
                << res.lower << ", master " << res.master << "\n";
    }
    tight = tight && res.converged && res.allExact && std::fabs(res.lower - res.master) < 1e-4;
  }
  check(ok, "random 5 x 5 instances: bound <= fractional routing overflow");
  check(tight, "and with every net exact the bound reaches the fractional optimum at convergence");
}

// Part 224: the same instances with smoothed (stabilized) pricing and column aging -- still a valid bound, still tight at
// convergence, and the same optimum as plain column generation.
void testStabilized() {
  SmallRandom rnd{11};
  bool ok = true, tight = true, same = true, aged = false, misp = false;
  for (int trial = 0; trial < 6; ++trial) {
    RandomCase rc = randomCase("cgbound_selftest_stab.gr", 14, rnd);
    const Graph &G = rc.G;
    const std::vector<NetTerms> &nets = rc.nets;
    Settings st = randomCaseSettings();
    Result plain = solve(G, nets, st);
    st.smooth = 0.7;
    st.age = 5;
    Result res = solve(G, nets, st);
    ok = ok && res.lower <= res.master + 1e-6;
    tight = tight && res.converged && res.allExact && std::fabs(res.lower - res.master) < 1e-4;
    same = same && std::fabs(res.master - plain.master) < 1e-4;
    aged = aged || res.aged > 0;
    misp = misp || res.mispriced > 0;
    if (!(res.converged && std::fabs(res.lower - res.master) < 1e-4 && std::fabs(res.master - plain.master) < 1e-4)) {
      std::cout << "    trial " << trial << ": converged " << res.converged << ", bound " << res.lower << ", master "
                << res.master << " (plain " << plain.master << "), aged " << res.aged << ", mispriced "
                << res.mispriced << "\n";
    }
  }
  check(ok, "smoothed and aged: bound <= fractional routing overflow");
  check(tight, "smoothed and aged: the bound reaches the fractional optimum at convergence");
  check(same, "smoothed and aged: the same fractional optimum as plain column generation");
  check(aged, "the instances exercise column aging (some tree aged out)");
  check(misp, "the instances exercise a mispriced smoothed round");
}

/// Two nets on one track of a small grid: repair moves one of them over the top (a detour).
void testRepairDetour() {
  // corridor: grid 3 x 2, horizontal capacity 2 (one track at demand 2), both nets join (0,0) and (2,0)
  Design d = parseText("cgbound_selftest_round2.gr",
                       "grid 3 2 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 2\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{0, 0, 2, 1};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  int h00 = G.gridEdge.at(Graph::key(0, 0, 0)), h10 = G.gridEdge.at(Graph::key(1, 0, 0));
  Pick p;
  p.tree = {{h00, h10}, {h00, h10}};
  std::vector<std::vector<std::vector<int>>> none(2);
  RepairStats rs = repair(G, nets, none, 7, 100, p);
  check(rs.before == 4 && rs.after == 0 && rs.moves == 1 && p.tree[0].size() + p.tree[1].size() == 6,
        "two nets on one track: repair moves one over the top (4 -> 0, one move, a 4-edge detour)");
}

// Part 233: rounding and repair. On random instances (solved to the fractional optimum) every start's repair never
// raises the objective, never ends below the fractional optimum (an integral routing cannot), and a sample is the
// same when drawn twice. On a 3 x 2 grid with two nets piled onto one bottom edge of capacity 1 track, repair moves
// one of them over the top and reaches 0.
void testRounding() {
  SmallRandom rnd{23};
  bool monotone = true, aboveOpt = true, same = true, sampled = false;
  for (int trial = 0; trial < 6; ++trial) {
    RandomCase rc = randomCase("cgbound_selftest_round.gr", 16, rnd);
    const Graph &G = rc.G;
    const std::vector<NetTerms> &nets = rc.nets;
    Settings st = randomCaseSettings();
    Result res = solve(G, nets, st);
    for (int smp = 0; smp <= 4; ++smp) {
      Pick p = sampleMix(res, nets.size(), smp), again = sampleMix(res, nets.size(), smp);
      same = same && p.tree == again.tree;
      sampled = sampled || (smp > 0 && std::any_of(res.trees.begin(), res.trees.end(), [](const auto &t) { return t.size() > 1; }));
      RepairStats rs = repair(G, nets, res.trees, st.exact, 100, p);
      monotone = monotone && rs.after <= rs.before + 1e-9;
      if (res.converged && res.allExact) {
        aboveOpt = aboveOpt && rs.after >= res.master - 1e-6;
      }
      monotone = monotone && std::fabs(regionOverflow(G, pickLoad(G, nets, p)) - rs.after) < 1e-9;
    }
  }
  check(monotone, "repair never raises the region overflow, and reports what its trees give");
  check(aboveOpt, "no repaired sample ends below the fractional optimum");
  check(same, "a sample drawn twice is the same");
  check(sampled, "the instances exercise nets with more than one tree in the mix");
  testRepairDetour();
}

// The next pseudo-random number below m, from 0 (a linear congruential generator, seed advanced in place).
int lcgBelow(unsigned &seed, int m) {
  seed = seed * 1103515245u + 12345u;
  return static_cast<int>((seed >> 16) % static_cast<unsigned>(m));
}

// A random 4 x 4 instance of five two-pin nets in .gr text, for the exact-choice test.
std::string randomMipInstance(unsigned &seed) {
  std::string gr = "grid 4 4 2\nvertical capacity 0 2\nhorizontal capacity 2 0\nminimum width 1 1\n"
                   "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 5\n";
  for (int k = 0; k < 5; ++k) {
    gr += "n" + std::to_string(k) + " " + std::to_string(k) + " 2 1\n";
    for (int q = 0; q < 2; ++q) {
      gr += std::to_string(5 + 10 * lcgBelow(seed, 4)) + " " + std::to_string(5 + 10 * lcgBelow(seed, 4)) + " 1\n";
    }
  }
  return gr + "0\n";
}

// Up to three distinct pool trees per net (edges sorted), the candidates of the exact choice.
TreeSets firstPoolTrees(const Result &res, size_t K) {
  TreeSets cand(K);
  for (size_t k = 0; k < K; ++k) {
    for (size_t j = 0; j < res.pool[k].size() && j < 3; ++j) {
      std::vector<int> t = res.pool[k][j];
      std::sort(t.begin(), t.end());
      if (std::find(cand[k].begin(), cand[k].end(), t) == cand[k].end()) {
        cand[k].push_back(t);
      }
    }
  }
  return cand;
}

// The exact choice's objective for one tree per net: overflow + kWire x wire.
double choiceValue(const Graph &G, const std::vector<NetTerms> &nets, const std::vector<std::vector<int>> &tr) {
  std::vector<double> load(G.edges.size(), 0.0);
  size_t w = 0;
  for (size_t k = 0; k < nets.size(); ++k) {
    w += tr[k].size();
    for (int e : tr[k]) {
      load[e] += nets[k].demand;
    }
  }
  return regionOverflow(G, load) + kWire * static_cast<double>(w);
}

// The best objective over every combination of one candidate per net, by brute force.
double bruteChoice(const Graph &G, const std::vector<NetTerms> &nets, const TreeSets &cand) {
  const size_t K = nets.size();
  double brute = kInf;
  std::vector<size_t> ix(K, 0);
  for (;;) {
    std::vector<std::vector<int>> tr(K);
    for (size_t k = 0; k < K; ++k) {
      if (!cand[k].empty()) {
        tr[k] = cand[k][ix[k]];
      }
    }
    brute = std::min(brute, choiceValue(G, nets, tr));
    size_t k = 0;
    while (k < K && (cand[k].empty() || ++ix[k] == cand[k].size())) {
      ix[k] = 0;
      ++k;
    }
    if (k == K) {
      break;
    }
  }
  return brute;
}

// Part 233: the exact (MIP) choice equals brute force over the same candidates, and never ends above its start.
void testMip() {
  unsigned seed = 7;
  bool exact = true, noWorse = true, chose = false;
  for (int trial = 0; trial < 8; ++trial) {
    Design d = parseText("cgbound_selftest_mip.gr", randomMipInstance(seed));
    Region r{0, 0, 3, 3};
    Graph G = buildGraph(d.grid, r);
    std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
    Settings st;
    st.trace = false;
    st.threads = 1;
    Result res = solve(G, nets, st);
    const size_t K = nets.size();
    TreeSets cand = firstPoolTrees(res, K);
    double brute = bruteChoice(G, nets, cand);
    Pick p;
    p.tree.resize(K);
    for (size_t k = 0; k < K; ++k) {
      if (!cand[k].empty()) {
        p.tree[k] = cand[k].back(); // start from the last candidate: usually not the best
      }
    }
    double startV = choiceValue(G, nets, p.tree);
    MipStats ms = mipChoose(G, nets, cand, 60, "", p);
    exact = exact && std::fabs(choiceValue(G, nets, p.tree) - brute) < 1e-7;
    noWorse = noWorse && ms.overflow <= ms.start + 1e-9 && choiceValue(G, nets, p.tree) <= startV + 1e-9;
    chose = chose || ms.freeNets > 0;
  }
  check(exact, "the exact choice equals brute force over the same candidate trees (overflow, then wire)");
  check(noWorse, "the exact choice never ends above its start");
  check(chose, "the instances give some net more than one candidate");
}

void testLns() {
  // Part 233: the piecewise choice never raises the overflow, reports what its trees give, and with one piece
  // holding every net ends no higher than the whole-window exact choice over the same candidates
  SmallRandom rnd{11};
  bool monotone = true, whole = true, gained = false;
  for (int trial = 0; trial < 6; ++trial) {
    RandomCase rc = randomCase("cgbound_selftest_lns.gr", 16, rnd);
    const Graph &G = rc.G;
    const std::vector<NetTerms> &nets = rc.nets;
    Settings st;
    st.trace = false;
    st.threads = 1;
    st.rounds = 2; // a short master: a fractional mix, so the heaviest trees leave something to gain
    Result res = solve(G, nets, st);
    const size_t K = nets.size();
    for (size_t pieceNets : {size_t(3), K}) {
      Pick p = sampleMix(res, K, 0), q = p;
      const double start = regionOverflow(G, pickLoad(G, nets, p));
      LnsStats ls = lnsChoose(G, nets, res.pool, st.exact, 60, pieceNets, 30, p, false);
      monotone = monotone && ls.end <= start + 1e-9 && std::fabs(regionOverflow(G, pickLoad(G, nets, p)) - ls.end) < 1e-9 &&
                 std::fabs(ls.start - start) < 1e-9;
      gained = gained || ls.end < start - 1e-9;
      if (pieceNets == K) {
        MipStats ms = mipChoose(G, nets, res.pool, 60, "", q);
        whole = whole && ls.end <= ms.overflow + 1e-9;
      }
    }
  }
  check(monotone, "the piecewise choice never raises the overflow and reports what its trees give");
  check(whole, "one piece holding every net ends no higher than the whole-window exact choice");
  check(gained, "the instances give the piecewise choice something to gain");
}

} // namespace
