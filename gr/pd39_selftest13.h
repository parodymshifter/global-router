// pd39_selftest13.h -- part 13 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


/// The 3D settings a test changes, as they were (saved).
struct Saved3DSettings {
  Pattern3DSettings pattern = gPattern3D;  ///< the 3D pattern stage's settings
  ViaDemandModel demand = gViaDemand;      ///< the via demand's model
  ScoreModel score = gScore;               ///< the score's model
  /// Restores them.
  void restore() const {
    gPattern3D = pattern;
    gViaDemand = demand;
    gScore = score;
  }
};

// testThreadedLayerAssignmentIsExact, part 8: pd38route: PD38ROUTE_P3D_SKIP -- three passes, with and without skipping
template <class T0, class T1, class T2> void testThreadedLayerAssignmentIsExactPart8(T0 &run, T1 &same, const Saved3DSettings &saved, T2 &seqS, T2 &parS, T2 &revS) {
  check(same(seqS, parS), "threaded layer assignment + 3D passes (2024 score, via demand): 4 threads = 1 thread");
  {
    // pd38route: PD38ROUTE_P3D_SKIP -- three passes, with and without skipping
    // unchanged nets, at 1 and 4 threads: the same routes, and nets skipped.
    const int savedPasses = gPattern3D.passes;
    gPattern3D.passes = 3;
    auto ref = run(1, false);
    gP3dSkip = true;
    gP3dSkippedTotal = 0;
    auto sk1 = run(1, false);
    long long skipped1 = gP3dSkippedTotal;
    auto sk4 = run(4, false);
    gP3dReuse = true;
    auto skr4 = run(4, false);
    gP3dSkip = false;
    auto r4 = run(4, false);
    gP3dReuse = false;
    gP3dSkip = true;
    gP3dSkipTestAll = true;
    auto wrong = run(1, false);
    gP3dSkipTestAll = false;
    gP3dSkip = false;
    gPattern3D.passes = savedPasses;
    check(skipped1 > 0, "3D passes, skipping unchanged nets: some nets skipped (" + std::to_string(skipped1) + ")");
    check(same(ref, sk1) && same(ref, sk4), "3D passes, skipping unchanged nets: the same routes at 1 and 4 threads");
    check(!same(ref, wrong), "control: skipping every net after the first pass routes differently (later passes matter)");
    check(same(ref, r4) && same(ref, skr4), "3D passes on the first pass's graph, with and without skipping: the same routes");
  }
  check(!same(seqS, revS), "control (2024 score): reversed order routes differently");
  saved.restore();
}

inline void testThreadedLayerAssignmentIsExact() {
  std::string gr = "grid 48 48 4\nvertical capacity 0 2 0 2\nhorizontal capacity 2 0 2 0\n"
                   "minimum width 1 1 1 1\nminimum spacing 1 1 1 1\nvia spacing 0 0 0 0\n0 0 10 10\nnum net 400\n";
  unsigned st = 4242;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  testThreadedLayerAssignmentIsExactPart1(gr, rnd);
  Design d = parse("pd37route_selftest_la.gr", gr.c_str());
  CostSettings cs;
  testThreadedLayerAssignmentIsExactPart2(cs);
  PatternStageSettings ps;
  testThreadedLayerAssignmentIsExactPart3(ps);
  RunReport base = route(d, {60, 0, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0}, true, true, true,
                         8, BoxGrowth{}, cs, AcceptMode::kKeep, false, -1, &ps});
  const RoutingGrid &g = d.grid;
  auto run = [&](int threads, bool ignoreOverlap) { return testThreadedLayerAssignmentIsExactLambdaRun(base, g, threads, ignoreOverlap); };
  const auto &same = sameSegLists;
  const Saved3DSettings saved;
  testThreadedLayerAssignmentIsExactPart4();
  auto seq = run(1, false), par = run(4, false), rev = run(4, true);
  testThreadedLayerAssignmentIsExactPart5(same, seq, par);
  auto crit = run(4, false);
  testThreadedLayerAssignmentIsExactPart6(same, seq, rev, crit);
  testThreadedLayerAssignmentIsExactPart7(g);
  auto seqS = run(1, false), parS = run(4, false), revS = run(4, true);
  testThreadedLayerAssignmentIsExactPart8(run, same, saved, seqS, parS, revS);
}

// pd36route: the stage report counts wire and vias from segments (a 3-unit
// run, a 2-unit run, a 2-layer via), keeps rows in order, and prints each
// objective's change from the previous one (100 -> 90: -10, -10%).
inline void testStageReport() {
  StageLog saved = gStages;
  gStages = StageLog{};
  gStages.begin("score");
  std::vector<RoutedNet> nets(1);
  nets[0].segs = {{0, 0, 1, 3, 0, 1}, {3, 0, 0, 3, 0, 2}, {3, 0, 2, 3, 2, 2}};
  gStages.mark("a", &nets, 7, 100.0, "w1");
  gStages.mark("b", nullptr, -1, 90.0);
  std::ostringstream out;
  gStages.print(out);
  const std::string t = out.str();
  check(gStages.rows.size() == 2 && gStages.rows[0].wire == 5 && gStages.rows[0].vias == 2 &&
            gStages.rows[0].overflow2D == 7 && gStages.rows[1].wire == -1,
        "stage report: wire 5 and vias 2 from the segments, rows in order");
  check(t.find("| 100 | - | w1") != std::string::npos && t.find("| 90 | -10 (-10.000%) |") != std::string::npos,
        "stage report: the change column is the objective's difference from the previous row");
  gStages = saved;
}

/// Whether the loss table equals g24Loss bit for bit on one edge, for demands inside the table and past it.
inline bool lossExactOn(const RoutingGrid &g, bool h, size_t idx) {
  const double c = gScore.capOf(h, idx);
  bool exact = true;
  for (long long cur : {0LL, 1LL, 7LL, 40LL, 509LL, 510LL, 511LL, 700LL}) {
    for (int amount : {1, 2, 3, 6}) {
      const double want = gScore.w[edgeLayerOf(g, h, idx)] * (g24Loss(cur + amount, c) - g24Loss(cur, c));
      exact = exact && scoreMarginal(g, h, idx, cur, amount) == want && edgeLoss(h, idx, cur) == g24Loss(cur, c);
    }
  }
  return exact;
}

/// Sets a score model with mixed capacity indices on every edge and builds its loss table.
inline void setLossTableScore(const RoutingGrid &g) {
  gScore.w = {5, 4, 3, 2, 1};
  gScore.capH.clear();
  gScore.capV.clear();
  gScore.capTable = {0.0, 2.0, 6.15, 9.78571, 20.0};
  gScore.capIdxH.assign(g.hCount(), 0);
  gScore.capIdxV.assign(g.vCount(), 0);
  for (size_t i = 0; i < g.hCount(); ++i) {
    gScore.capIdxH[i] = static_cast<uint8_t>(i % 5);
  }
  for (size_t i = 0; i < g.vCount(); ++i) {
    gScore.capIdxV[i] = static_cast<uint8_t>((i * 3) % 5);
  }
  buildLossTable();
}

// pd36route: the loss table returns bit for bit what g24Loss computes,
// through scoreMarginal, on every edge of a 7 x 3 x 5 grid with mixed
// capacity indices, for demands inside the table and past it.
inline void testScoreLossTableIsExact() {
  const char *gr = "grid 7 3 5\nvertical capacity 0 0 40 0 40\nhorizontal capacity 0 4 0 40 0\n"
                   "minimum width 1 1 1 1 1\nminimum spacing 1 1 1 1 1\nvia spacing 0 0 0 0 0\n"
                   "0 0 10 10\nnum net 0\n0\n";
  Design d = parse("pd36route_selftest_loss.gr", gr);
  const RoutingGrid &g = d.grid;
  ScoreModel saved = gScore;
  setLossTableScore(g);
  bool built = gScore.lossTable.size() == 5 * (ScoreModel::kLossMaxDh + 1);
  bool exact = true;
  for (int hv = 0; hv < 2; ++hv) {
    bool h = hv == 0;
    size_t n = h ? g.hCount() : g.vCount();
    for (size_t idx = 0; idx < n; ++idx) {
      exact = exact && lossExactOn(g, h, idx);
    }
  }
  check(built, "loss table: one row of kLossMaxDh + 1 values per capacity");
  check(exact, "loss table: scoreMarginal bit for bit equal to the direct exp, in and past the table");
  gScore = saved;
}

// pd35route (memory): the 1-byte capacity table returns exactly the doubles
// a dense copy holds, edge for edge, horizontal and vertical.
inline void testScoreCapTableIsExact() {
  ScoreModel saved = gScore;
  std::vector<double> dense = {0.0, 9.78571, 6.15, 10.0, 6.15, 0.0};
  gScore.capH = dense;
  gScore.capV = dense;
  gScore.capIdxH.clear();
  gScore.capIdxV.clear();
  std::vector<double> viaDense;
  for (size_t i = 0; i < dense.size(); ++i) {
    viaDense.push_back(gScore.capOf(true, i));
  }
  gScore.capH.clear();
  gScore.capV.clear();
  gScore.capTable = {0.0, 6.15, 9.78571, 10.0};
  gScore.capIdxH = {0, 2, 1, 3, 1, 0};
  gScore.capIdxV = {0, 2, 1, 3, 1, 0};
  bool same = true;
  for (size_t i = 0; i < dense.size(); ++i) {
    same = same && gScore.capOf(true, i) == viaDense[i] && gScore.capOf(false, i) == dense[i];
  }
  check(same, "score capacities: the 1-byte table returns exactly the dense doubles");
  gScore = saved;
}

/// Whether the streamed design's nets have the ids and pins of the in-memory one's, and no names.
inline bool sameNetsUnnamed(const Design &streamed, const Design &inMemory) {
  return std::equal(streamed.nets.begin(), streamed.nets.end(), inMemory.nets.begin(), inMemory.nets.end(), [](const Net &a, const Net &b) {
    return a.name.empty() && a.id == b.id &&
           std::equal(a.pins.begin(), a.pins.end(), b.pins.begin(), b.pins.end(),
                      [](const auto &p, const auto &q) { return p.x == q.x && p.y == q.y && p.layer == q.layer; });
  });
}

/// The threaded writer against the text `ta` and report `ra` of the plain one, streamed and in memory.
inline void checkThreadedWriter(G24Input &mem, G24Input &st, const std::vector<RoutedNet> &rm, const std::vector<RoutedNet> &rs,
                                const std::string &ta, const g24::SolutionReport &ra) {
  // pd37route: the threaded writer (slices formatted on the pool) writes
  // the same text and report, streamed and in memory.
  std::string c = "pd37route_selftest_stream_c.sol", e = "pd37route_selftest_stream_e.sol";
  int savedT = gThreads;
  gThreads = 4;
  g24::SolutionReport rc = writeG24Solution(c, st, rs), re = writeG24Solution(e, mem, rm);
  gThreads = savedT;
  const std::string tc = fileText(c), te = fileText(e);
  check(tc == ta && te == ta && rc.nets == ra.nets && rc.pinFixes == ra.pinFixes &&
            rc.wires == ra.wires && rc.vias == ra.vias && re.unroutedNets == ra.unroutedNets,
        "threaded writer: the same solution text and report at 4 threads");
  std::remove(c.c_str());
  std::remove(e.c_str());
}

/// The same routes written from the streamed and the in-memory netlist: the same solution text.
inline void checkStreamedSolution(G24Input &mem, G24Input &st, const Design &dm, const Design &ds) {
  // the same routes written both ways
  std::vector<RoutedNet> rm(2), rs(2);
  rm[0].net = &dm.nets[0];
  rs[0].net = &ds.nets[0];
  rm[0].segs = rs[0].segs = {{2, 1, 0, 2, 1, 1}, {2, 1, 1, 3, 1, 1}, {3, 1, 1, 3, 1, 2}, {3, 1, 2, 3, 2, 2}};
  rm[1].net = &dm.nets[2];
  rs[1].net = &ds.nets[2];
  rm[1].segs = rs[1].segs = {{0, 1, 0, 0, 1, 2}, {0, 1, 2, 0, 3, 2}};
  std::string a = "pd35route_selftest_stream_a.sol", b = "pd35route_selftest_stream_b.sol";
  g24::SolutionReport ra = writeG24Solution(a, mem, rm), rb = writeG24Solution(b, st, rs);
  const std::string ta = fileText(a), tb = fileText(b);
  check(ta == tb && !ta.empty() && ra.nets == 3 && rb.nets == 3 && ra.pinFixes == rb.pinFixes,
        "g24 streaming: the same solution text, the netlist re-read while writing");
  checkThreadedWriter(mem, st, rm, rs, ta, ra);
  std::remove(a.c_str());
  std::remove(b.c_str());
}

// pd35route (Part 111): the streamed 2024 path equals the in-memory one --
// the same Design pins (with access-point choice on) and the same solution
// text, with the netlist read back from its file while writing.
inline void testG24StreamingMatchesInMemory() {
  const char *cap = "3 4 3\n0.5 2 1 1 1\n100 100 100\n100 100\n"
                    "M1 0 0\n9 9 9 9\n9 9 9 9\n9 9 9 9\n"
                    "M2 0 0\n2 2 2 2\n2 1.5 2 2\n2 2 2 2\n"
                    "M3 1 0\n3 3 0 3\n3 3 3 3\n3 3 3 3\n";
  const char *net = "netA\n(\n[(0, 0, 0), (0, 2, 1)]\n[(0, 3, 2)]\n)\nnetB\n(\n[(0, 2, 2)]\n[(1, 2, 2)]\n)\n"
                    "netC\n(\n[(0, 1, 0)]\n[(0, 1, 2), (0, 3, 0)]\n)\n";
  std::string capPath = "pd35route_selftest_stream.cap", netPath = "pd35route_selftest_stream.net";
  {
    std::ofstream(capPath) << cap;
    std::ofstream(netPath) << net;
  }
  // in memory
  G24Input mem;
  std::string err;
  std::istringstream ci(cap), ni(net);
  g24::readResources(ci, mem.res, err);
  g24::readNets(ni, mem.nets, err);
  mem.nets = g24::chooseAccessPoints(mem.nets);
  Design dm = g24::toDesign(mem.res, mem.nets);
  // streamed
  G24Input st;
  Design ds;
  readG24Streaming(capPath, netPath, /*align=*/true, st, ds);
  const bool same = st.nNets == 3 && ds.grid.hcap == dm.grid.hcap && ds.grid.vcap == dm.grid.vcap && sameNetsUnnamed(ds, dm);
  check(same, "g24 streaming: the same Design (access points chosen, no names kept)");
  checkStreamedSolution(mem, st, dm, ds);
  std::remove(capPath.c_str());
  std::remove(netPath.c_str());
}

// Part 215 (2026-11-24): the settings table and the checks on it (pd39_settings.h).
// testSettingsRegistry, part 1: the next statements of the test
template <class T0> void testSettingsRegistryPart1(T0 &sorted) {
  for (size_t i = 1; i < settings::kCount; ++i) {
    sorted &= std::strcmp(settings::kTable[i - 1].name, settings::kTable[i].name) < 0;
  }
  check(sorted, "settings: the table is sorted by name with no repeats (find() depends on it)");
}

// testSettingsRegistry, part 2: the next statements of the test
template <class T0, class T1> void testSettingsRegistryPart2(T0 &sameNames, T1 &filled) {
  for (size_t i = 0; i < settings::kCount; ++i) {
    sameNames &= std::strcmp(settings::kDefaults[i].name, settings::kTable[i].name) == 0;
    filled &= settings::kDefaults[i].value && *settings::kDefaults[i].value;
  }
  check(sameNames && filled, "settings: kDefaults names every setting of kTable, in order, each with a default");
}

// testSettingsRegistry, part 3: the next statements of the test
template <class T0> void testSettingsRegistryPart3(T0 &found) {
  for (const settings::Info &i : settings::kTable) {
    found &= settings::find(i.name) == &i;
  }
  check(found && !settings::find("PD39ROUTE_SKIP_GAINT") && !settings::find("PD39ROUTE_SKIP") &&
            !settings::find("PD39ROUTE_SKIP_GIANTS") && settings::find("PD39ROUTE_SKIP_GIANT=1", 20) &&
            !settings::find(""),
        "settings: find() finds every name and no prefix, extension or misspelling of one");
}

// testSettingsRegistry, part 4: the next statements of the test
template <class T0, class T1> void testSettingsRegistryPart4(T0 &x, T1 &r) {
  check(settings::parseInt("12", x) && x == 12 && settings::parseInt(" -3\t", x) && x == -3 &&
            !settings::parseInt("", x) && !settings::parseInt(" ", x) && !settings::parseInt("12x", x) &&
            !settings::parseInt("1.5", x) && !settings::parseInt("abc", x) && !settings::parseInt("0,1", x) &&
            !settings::parseInt("99999999999999999999", x) && !settings::parseInt(nullptr, x),
        "settings: parseInt takes a whole number and nothing else");
  check(settings::parseReal("0.05", r) && r == 0.05 && settings::parseReal("1e-3", r) && r == 1e-3 &&
            settings::parseReal("7", r) && r == 7 && !settings::parseReal("abc", r) && !settings::parseReal("0,1", r) &&
            !settings::parseReal("nan", r) && !settings::parseReal("inf", r) && !settings::parseReal("1e999", r) &&
            !settings::parseReal("", r),
        "settings: parseReal takes a finite number and nothing else");
}

// testSettingsRegistry, part 5: the next statements of the test
template <class T0, class T1, class T2> void testSettingsRegistryPart5(T0 &x, T1 &r, T2 &same) {
  for (const char *v : {"0", "1", "-1", "6", "30", "0.05", "1.5", "1e-3", "2.5e2", "0.1"}) {
    same &= settings::parseReal(v, r) && r == std::strtod(v, nullptr);
    if (settings::parseInt(v, x)) {
      same &= x == std::strtol(v, nullptr, 10);
    }
  }
  check(same, "settings: valid values parse to exactly what atof / atoi gave");
}

// testSettingsRegistry, part 6: the next statements of the test
template <class T0, class T1> void testSettingsRegistryPart6(T0 &p, T1 &want) {
  check(p == want, "settings: an environment's problems are its misspelled names and its unparsable numbers, "
                   "and nothing else (other prefixes, PATH, valid values and lists pass)");
  if (p != want) {
    for (const std::string &s : p) {
      std::cout << "    got: " << s << "\n";
    }
  }
}

// testSettingsRegistry, part 7: the next statements of the test
template <class T0> void testSettingsRegistryPart7(T0 &needsKnown) {
  for (const settings::Need &n : settings::kNeeds) {
    needsKnown &= settings::find(n.child) != nullptr;
    if (n.parents) {
      std::string ps = n.parents;
      for (size_t a = 0, b; a <= ps.size(); a = b + 1) {
        b = ps.find('|', a);
        b = b == std::string::npos ? ps.size() : b;
        needsKnown &= settings::find(ps.substr(a, b - a).c_str()) != nullptr;
      }
    }
  }
  check(needsKnown, "settings: every setting in the ignored-settings table is a known setting");
}

// testSettingsRegistry, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3> void testSettingsRegistryPart8(T0 &i24, T1 &i08, T2 &iNo, T3 &has) {
  check(i24.size() == 1 && has(i24, "PD39ROUTE_REGION_BATCH_MAX=1000: acts only when PD39ROUTE_REGION_BATCH"),
        "settings: on a 2024 design only the batch child without its (empty) parent is ignored -- the portfolio's "
        "WHEN has its parent, the rows have the power term, LAYER_C has POWER_LAYERS");
  check(i08.size() == 4 && has(i08, "PD39ROUTE_TIMING_ROWS=/x/r: read only for an ISPD 2024") &&
            has(i08, "PD39ROUTE_POWER_LAYERS=1: read only") && has(i08, "PD39ROUTE_LAYER_C=1,2: read only"),
        "settings: on a 2008 design the 2024 / 2025 settings are ignored too");
  check(iNo == i24, "settings: with the format unknown (--settings), only the parent rule applies");
}

// testSettingsRegistry, part 9: the next statements of the test
template <class T0, class T1> void testSettingsRegistryPart9(T0 &has, T1 &iS) {
  check(iS.size() == 2 && has(iS, "PD38ROUTE_SLOW_SPREAD=64: has no effect with VROUTE_SLOW_ROUNDS=0") &&
            has(iS, "PD7ROUTE_WL_PASSES=3: has no effect with PD7ROUTE_WL=0"),
        "settings: a stage switched off -- its own settings are ignored; one it shares with another stage (SLOW_LPT: the "
        "batched region stage; WL_BEND: the tree rebuild, still on) is not");
}

// testSettingsRegistry, part 10: the next statements of the test
template <class T0> void testSettingsRegistryPart10(T0 &envS2) {
  check(settings::ignored(envS2, 0).size() == 1, "settings: WL_BEND is ignored once both of its stages are off");
}

// testSettingsRegistry, part 11: the next statements of the test
template <class T0, class T1, class T2> void testSettingsRegistryPart11(T0 &envOk, T1 &envNone, T2 &envUnsealed) {
  check(settings::problems(envOk).empty() && settings::problems(envNone).empty() &&
            settings::problems(envUnsealed).empty(),
        "settings: a matching seal, an empty seal with no settings, and no seal at all are not problems");
}

// testSettingsRegistry, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3> void testSettingsRegistryPart12(T0 &pl, T1 &po, T2 &pm, T3 &pn) {
  check(pl.size() == 1 && pl[0].rfind("PD39ROUTE_SLOW_PLATEAU is set but not in GR_SETTINGS_SEAL", 0) == 0 &&
            pn.size() == 1 && pn[0].rfind("PD39ROUTE_SLOW_PLATEAU is set but not", 0) == 0,
        "settings: a setting the launcher did not seal (a leaked variable) is a problem, even under an empty seal");
  check(po.size() == 1 && po[0] == "GR_SETTINGS_SEAL lists NOPE_X, which is not a setting" && pm.size() == 1 &&
            pm[0] == "GR_SETTINGS_SEAL lists VROUTE_TRACE, which is not set",
        "settings: a sealed name that is no setting, or is not set, is a problem");
}

// testSettingsRegistry, part 13: the next statements of the test
template <class T0, class T1> void testSettingsRegistryPart13(T0 &want2, T1 &p2) {
  check(p2 == want2, "settings: flags take 0 or 1, switches 1, worded settings their words (the rest pass)");
  if (p2 != want2) {
    for (const std::string &s2 : p2) {
      std::cout << "    got: " << s2 << "\n";
    }
  }
}

// testSettingsRegistry, part 14: the next statements of the test
template <class T0> void testSettingsRegistryPart14(T0 &clean) {
  check(settings::problems(clean).empty(), "settings: a clean environment has no problems");
  check(settings::nearest("VROUTE_FAST_ROUND") == "VROUTE_FAST_ROUNDS" && settings::nearest("PD99ROUTE_NOTHING_LIKE_IT").empty(),
        "settings: the nearest known name is offered only when it is close");
  check(settings::prefixOf("PD39ROUTE_X", 11) == "PD39ROUTE_" && settings::prefixOf("GR_GPU", 6) == "GR_" &&
            settings::prefixOf("HOME", 4).empty() && settings::knownPrefix("NV2ROUTE_") && !settings::knownPrefix("PD40ROUTE_"),
        "settings: prefixes are grouped and recognised");
}

/// Whether any of the texts starts with a prefix.
inline bool anyStartsWith(const std::vector<std::string> &v, const std::string &pre) {
  for (const std::string &x : v) {
    if (x.rfind(pre, 0) == 0) {
      return true;
    }
  }
  return false;
}

/// The settings that cannot act are named, per contest format.
inline void checkIgnoredSettings() {
  char g1[] = "PD39ROUTE_REGION_BATCH_MAX=1000", g2[] = "PD39ROUTE_PORTFOLIO_WHEN=speculative",
       g3[] = "PD39ROUTE_TIMING_ROWS=/x/r", g4[] = "PD39ROUTE_POWER_LAYERS=1", g5[] = "PD39ROUTE_LAYER_C=1,2",
       g6[] = "PD39ROUTE_PORTFOLIO=over=0", g7[] = "VROUTE_EPS=0.1", g8[] = "PD39ROUTE_REGION_BATCH=";
  char *envI[] = {g1, g2, g3, g4, g5, g6, g7, g8, nullptr};
  const std::vector<std::string> i24 = settings::ignored(envI, 1), i08 = settings::ignored(envI, 0),
                                 iNo = settings::ignored(envI, -1);
  testSettingsRegistryPart8(i24, i08, iNo, anyStartsWith);
}

/// The slow tier's and the wirelength pass's settings that cannot act are named.
inline void checkIgnoredSlowSettings() {
  char h1[] = "VROUTE_SLOW_ROUNDS=0", h2[] = "PD38ROUTE_SLOW_SPREAD=64", h3[] = "PD38ROUTE_SLOW_LPT=1",
       h4[] = "PD7ROUTE_WL=0", h5[] = "PD7ROUTE_WL_BEND=2", h6[] = "PD7ROUTE_WL_PASSES=3";
  char *envS[] = {h1, h2, h3, h4, h5, h6, nullptr};
  const std::vector<std::string> iS = settings::ignored(envS, 0);
  testSettingsRegistryPart9(anyStartsWith, iS);
  char h7[] = "PD8ROUTE_REBUILD=0";
  char *envS2[] = {h4, h5, h7, nullptr};
  testSettingsRegistryPart10(envS2);
}

/// The seal: a leaked, unknown or missing setting is a problem, a sealed environment passes.
inline void checkSettingsSeal() {
  char s1[] = "VROUTE_EPS=0.1", s2[] = "PD37ROUTE_THREADS=8", s3[] = "GR_SETTINGS_SEAL=PD37ROUTE_THREADS,VROUTE_EPS",
       s4[] = "PATH=/bin", s5[] = "PD39ROUTE_SLOW_PLATEAU=3,1,0", s6[] = "GR_SETTINGS_SEAL=PD37ROUTE_THREADS,VROUTE_EPS,NOPE_X",
       s7[] = "GR_SETTINGS_SEAL=PD37ROUTE_THREADS,VROUTE_EPS,VROUTE_TRACE", s8[] = "GR_SETTINGS_SEAL=";
  char *envOk[] = {s1, s2, s3, s4, nullptr}, *envLeak[] = {s1, s2, s3, s5, nullptr}, *envOdd[] = {s1, s2, s6, nullptr},
       *envMiss[] = {s1, s2, s7, nullptr}, *envNone[] = {s4, s8, nullptr}, *envNoneLeak[] = {s5, s8, nullptr},
       *envUnsealed[] = {s1, s5, nullptr};
  testSettingsRegistryPart11(envOk, envNone, envUnsealed);
  const std::vector<std::string> pl = settings::problems(envLeak), po = settings::problems(envOdd),
                                 pm = settings::problems(envMiss), pn = settings::problems(envNoneLeak);
  testSettingsRegistryPart12(pl, po, pm, pn);
}

/// Values out of a setting's range are problems; a clean environment has none.
inline void checkSettingValues() {
  char e1[] = "PD39ROUTE_SKIP_GIANT=1", e3[] = "PATH=/bin", e7[] = "VROUTE_FAST_ROUNDS=12", e8[] = "VROUTE_EPS=0.1",
       e10[] = "PD39ROUTE_PORTFOLIO=over=0;over=0.075";
  char f1[] = "PD38ROUTE_SLOW_DAG=2", f2[] = "VROUTE_TRACE=0", f3[] = "VROUTE_HIST_MODE=mul", f4[] = "VROUTE_HIST_MODE=ratio",
       f5[] = "VROUTE_MSMV=0", f6[] = "VROUTE_TRACE=1", f7[] = "PD34ROUTE_2D_COST=score";
  char *env2[] = {f1, f2, f3, f4, f5, f6, f7, nullptr};
  const std::vector<std::string> want2 = {"PD38ROUTE_SLOW_DAG must be 0 or 1 (got '2')",
                                          "VROUTE_TRACE is on when set: set it to 1, or leave it unset for off (got '0')",
                                          "VROUTE_HIST_MODE must be one of add/mult/ratio (got 'mul')"};
  const std::vector<std::string> p2 = settings::problems(env2);
  testSettingsRegistryPart13(want2, p2);
  char *clean[] = {e1, e3, e7, e8, e10, f4, f5, f6, f7, nullptr};
  testSettingsRegistryPart14(clean);
}

inline void testSettingsRegistry() {
  bool sorted = true;
  testSettingsRegistryPart1(sorted);
  bool sameNames = true, filled = true; // 2026-11-26: every setting's default, in kTable's order
  testSettingsRegistryPart2(sameNames, filled);
  bool found = true;
  testSettingsRegistryPart3(found);
  long long x = 0;
  double r = 0;
  testSettingsRegistryPart4(x, r);
  bool same = true;
  testSettingsRegistryPart5(x, r, same);
  char e1[] = "PD39ROUTE_SKIP_GIANT=1", e2[] = "PD39ROUTE_SKIP_GAINT=1", e3[] = "PATH=/bin", e4[] = "PD40ROUTE_X=1",
       e5[] = "GR_SIGNPOST=1", e6[] = "VROUTE_EPS=abc", e7[] = "VROUTE_FAST_ROUNDS=12", e8[] = "VROUTE_EPS=0.1",
       e9[] = "NV2ROUTE_VIA_ROUNDS=1.5", e10[] = "PD39ROUTE_PORTFOLIO=over=0;over=0.075", e11[] = "VROUTE_POWER=";
  char *env[] = {e1, e2, e3, e4, e5, e6, e7, e8, e9, e10, e11, nullptr};
  const std::vector<std::string> p = settings::problems(env);
  const std::vector<std::string> want = {
      "unknown setting PD39ROUTE_SKIP_GAINT (did you mean PD39ROUTE_SKIP_GIANT?)",
      "unknown setting GR_SIGNPOST (did you mean GR_SIGNPOSTS?)", "VROUTE_EPS must be a number (got 'abc')",
      "NV2ROUTE_VIA_ROUNDS must be a whole number (got '1.5')", "VROUTE_POWER must be a number (got '')"};
  testSettingsRegistryPart6(p, want);
  bool needsKnown = true;
  testSettingsRegistryPart7(needsKnown);
  checkIgnoredSettings();
  checkIgnoredSlowSettings();
  checkSettingsSeal();
  checkSettingValues();
}

/// Reads a command line: whether it is accepted, and the problems found.
inline std::pair<bool, std::vector<std::string>> readCommandLine(std::vector<std::string> args) {
  args.insert(args.begin(), "pd39route");
  std::vector<char *> av;
  for (std::string &a : args) {
    av.push_back(a.data());
  }
  av.push_back(nullptr);
  RouterRun r;
  r.commandLine(static_cast<int>(args.size()), av.data());
  return std::make_pair(r.commandLineOk, r.problems);
}

/// Whether any of the texts holds the needle.
inline bool anyHolds(const std::vector<std::string> &ps, const std::string &needle) {
  return std::any_of(ps.begin(), ps.end(), [&](const std::string &p) { return p.find(needle) != std::string::npos; });
}

/// Outputs and inputs that are folders or would overwrite an input are refused, and the path checks say why.
inline void checkPathProblems(const std::string &dir, const std::string &gr, const std::string &cap, const std::string &net) {
  auto a = readCommandLine({gr, dir});
  check(anyHolds(a.second, "cannot write the solution " + dir + ": it is a folder"), "command line: an output that is a folder");
  a = readCommandLine({cap, net, net});
  check(!a.first && anyHolds(a.second, "is the .net file (it would be overwritten)"), "command line: an output that is an input");
  a = readCommandLine({dir, dir + "/o"});
  check(!a.first && anyHolds(a.second, "it is a folder"), "command line: an input that is a folder");
  check(outputProblem("").size() && folderProblem(gr) == "it is not a folder" && folderProblem(dir).empty() &&
            inputProblem(gr).empty(),
        "command line: the path checks name what is wrong");
}

// Part 216 (2026-11-24): the command-line checks -- every problem found and worded, and a good command line passes.
inline void testRunCommandLine() {
  const std::string dir = "pd39route_selftest_cmdline";
  mkdir(dir.c_str(), S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH);
  const std::string gr = dir + "/d.gr", cap = dir + "/d.cap", net = dir + "/d.net";
  for (const std::string &f : {gr, cap, net}) {
    std::ofstream(f) << "x\n";
  }
  auto a = readCommandLine({gr, dir + "/out.route"});
  check(a.first && a.second.empty(), "command line: a 2008 run with a readable design and a writable output passes");
  a = readCommandLine({cap, net, dir + "/out.sol"});
  check(a.first && a.second.empty(), "command line: a 2024 run passes");
  a = readCommandLine({"--bogus", gr, dir + "/o"});
  check(!a.first && a.second.size() == 1 && anyHolds(a.second, "unknown option --bogus"), "command line: an unknown option");
  a = readCommandLine({gr});
  check(!a.first && anyHolds(a.second, "1 argument given"), "command line: too few arguments");
  a = readCommandLine({dir + "/missing.gr", dir + "/nofolder/out.route"});
  check(!a.first && a.second.size() == 2 && anyHolds(a.second, "cannot read the .gr file " + dir + "/missing.gr") &&
            anyHolds(a.second, "folder " + dir + "/nofolder does not exist"),
        "command line: a missing input and an unwritable output are both reported");
  checkPathProblems(dir, gr, cap, net);
  for (const std::string &f : {gr, cap, net}) {
    std::remove(f.c_str());
  }
  rmdir(dir.c_str());
}

// The self-test calls 1 to 29 of 197, in order.
inline void runTests1() {
  testSettingsRegistry();
  testRunCommandLine();
  testBasicShapesStayOnFastTier();
  testMultiSourceDijkstraUsesCheapestSourceNotFirstInList();
  testMultiSourceDijkstraStopsAtCheapestSink();
  testPriceClampPreventsInfinity();
  testHistoryIgnoresZeroCapacityEdges();
  testDisablingRelaxReproducesPermanentBehavior();
  testRelaxationUndoesExactlyOneStepPerCleanRound();
  testRelaxationFullyRestoresBaselineAfterEqualCleanRounds();
  testHistoryStreakRequiresConsecutiveOvercapacityRounds();
  testHistoryScalesWithOverflowMagnitude();
  testHistoryRatioModeMultipliesByUsageOverCapacityExactly();
  testHistoryRatioExponentSquaresTheRatio();
  testExponentEscalationTracksStackSizeAndRelaxesWithIt();
  testGrid2dCapacityIsExactPostAdjustmentSumAcrossLayers();
  testTwoDRoutingClearsAnOverflowNoSingleLayerChoiceCanClear();
  testFixedTopologySlowTierStillWorksAfterTheCollapse();
  testTwodOnlyFlagIsInertInThisGeneration();
  testMedianSteinerPointIsExact();
  testSteinerizationStrictlyReducesTotalSpan();
  testSteinerizationIsANoOpWhenTheHubIsAlreadyOptimal();
  testSteinerizedOutputIsAlwaysAValidTree();
  testDisablingSteinerizeReproducesPlainMstTopology();
  testEndToEndSteinerizationReducesRealChargedWirelength();
  testExactSteinerBeatsBothPlainMstAndCheapPassOnADegreeThreeHub();
  testExactSteinerMatchesHandVerifiedOptimaOnSmallFixtures();
  testExactSteinerOutputIsAlwaysAValidTree();
  testDegreeCapGatingExercisesFr3sFallbackExactly();
}

// The self-test calls 30 to 58 of 197, in order.
inline void runTests2() {
  testDisablingExactSteinerAloneFallsBackToCheapPassNotPlainMst();
  testEndToEndExactSteinerizationReducesRealChargedWirelength();
  testTwoPinAndAlreadyOptimalNetsAreUntouchedByTheExactSolve();
  testCapacityAwareLayerChoiceReactsToRealUsageNotJustPreference();
  testDirectionPreferenceIsNeverViolated();
  testViaStitchingConnectsAThreeWayLayerMismatch();
  testViaStitchingCatchesMidSpanMsmvAttachmentNotJustEndpoints();
  testMultiTileSegmentChargesEveryUnitEdgeNotJustOnce();
  testDegenerateZeroLengthSegmentsAreDropped();
  testTwodOnlyReproducesFr4routesExactSingleLayerOutput();
  testPinAccessLayerIsAlwaysReached();
  testEndToEndRoutingAndLayerAssignmentProducesAConnectedThreeDResult();
  testJointDPAvoidsAnAvoidableViaGreedyWouldCreate();
  testViaWeightKnobHasRealEffect();
  testViaCapacityIsChargedAndInfluencesLaterDecisions();
  testSharedViaStackReplacesOvercountedPairwiseChains();
  testTreeReconstructionSplitsAMidSpanAttachment();
  testTreeReconstructionIsAlwaysAValidTree();
  testPinAccessViaIsChargedIntoRealViaUsage();
  testViaAwareOffReproducesFr5routesExactBehavior();
  testChargeLogRoundTripIsExact();
  testNegotiationReducesViaOverflowASinglePassCannotFix();
  testViaHistoryRelaxDisabledReproducesPermanentBehavior();
  testViaHistoryRelaxationUndoesExactlyOneStepPerCleanRound();
  testSupervisedRevertPrimitivesDetectAndUndoAWorseningMove();
  testWireHistoryFixesRealOverflowASinglePassCannotFix();
  testWireHistoryRelaxDisabledReproducesPermanentBehavior();
  testWireHistoryRelaxationUndoesExactlyOneStepPerCleanRound();
  testWireAwareOffReproducesNv1routesLimitAndIsNotADeadFlag();
}

// The self-test calls 59 to 87 of 197, in order.
inline void runTests3() {
  testGiantNetJoinsFastTierAndEscapesAPermanentlyCongestedCorner();
  testRetunedCoefficientsProduceAMateriallyDifferentPricingCurve();
  testWiderBoxFindsDetourFixedMarginCannot();
  testBoxGrowthArithmetic();
  testBoxMarginModesInPhaseBHelpers();
  testParseBoxGrowthRejectsBadInput();
  testPdFactorScheduleMatchesNthu();
  testPresentDemandCostHandComputed();
  testPdCostZeroCapacityIsForbiddenAndFinite();
  testPdHistoryInvariantKeepsShrinkAboveFloor();
  testPdCostFallsTheMomentDemandLeaves();
  testLambdaModeIsTheInheritedCostExactly();
  testAStarStaysExactUnderPdPricing();
  testPdRouteReachesZeroOnADetourOnlyFixture();
  testParseCostSettings();
  testPdCongPowerByMultiplicationMatchesPow();
  testRevertRerouteDecision();
  testKeepModeReachesZeroOnTheDetourOnlyFixture();
  testParseAcceptMode();
  testSplitToUnitEdgesKeepsTheTreeAndItsTiles();
  testNthuLayerAssignmentSwitchesMidLegToAvoidOverflow();
  testLaNetOrderMatchesNthu();
  testReadRouteAs2DProjectsWiresAndDropsVias();
  testNthuLayerAssignmentEndToEndAndRoundTrip();
  testParseLaMode();
  testDropCyclesKeepsARingNetAndItsPin();
  testRefineCostCountsOnlyFullEdges();
  testRefineDetoursAroundFullEdgesRegardlessOfLength();
  testRefineOrderMatchesNthu();
}

// The self-test calls 88 to 116 of 197, in order.
inline void runTests4() {
  testPrepareFor2DRefineChargesExactlyTheWires();
  testRefine2DClearsTheThreeOnOneRowFixture();
  testParseRefineSettings();
  testRefineShuffleIsASeededPermutation();
  testRegionNegotiationClearsTheThreeOnOneRowFixture();
  testPieceRerouteMovesOnlyTheOverflowedPiece();
  testBoxHeuristicFindsTheSameCost();
  testBoxLimitSignalAndEvidenceRule();
  testPieceModeStagesClearTheThreeOnOneRowFixture();
  testBendAwareSearchCountsCorners();
  testWlRecoveryShortensADetour();
  testWlRecoveryNeverUsesAFullEdge();
  testWlRecoveryRemovesCornersAtEqualLength();
  testParseWlSettings();
  testPinAwareLayerAssignmentAvoidsPinStacks();
  testShapeCostCountsCornerTiles();
  testRebuildReplacesAWastefulTree();
  testRebuildKeepsAnOptimalTree();
  testSlowPiecesAndStopAt();
  testPatternFirstPieceReroute();
  testPatternStageSeparatesTwoNetsOntoTheTwoLs();
  testPlateauStop();
  testStageMarginCap();
  testRefineLowStop();
  testWorkGatedPlateau();
  testDetMathAccuracy();
  testBuiltWithoutContraction();
  testSlowTierBestStateIsKept();
  testDetourStats();
}

// The self-test calls 117 to 145 of 197, in order.
inline void runTests5() {
  testDetourReclaim();
  testReclaimAvoidsOverflow();
  testSlowTierReclaim();
  testReclaimFallback();
  testFallbackBFirst();
  testFallbackAFirstThreshold();
  testVirtualCapArithmetic();
  testOverCapacityCost();
  testVirtualCapCostSeam();
  testVirtualCapZone();
  testVirtualCapSteersSearch();
  testRegionVirtualCapReported();
  testFallbackParallelMatchesSequential();
  testParseVirtualCap();
  testVirtualCapPathAOnly();
  testG24DesignMatchesBridge();
  testViaDemandFollowsTheEvaluatorRule();
  testLayerAssignmentPricesViaDemand();
  testG24LossMatchesTheEvaluator();
  testScoreCostAcceptsCheapOverflow();
  testG24MostlyBlockedLayerStaysRoutable();
  testG24AccessPointChoice();
  testScore2DCostByHand();
  testScore2DPrefersCheapOverflowToDetour();
  testScore2DSeam();
  testPattern3DFlipsOutOfACongestedRow();
  testPattern3DKeepsAnEquallyGoodRoute();
  testPattern3DRemovesADetour();
  testPattern3D2008FlipsToRemoveOverflow();
}

// The self-test calls 146 to 174 of 197, in order.
inline void runTests6() {
  testPattern3D2008RemovesADetour();
  testOpStacksIsASparseLifo();
  testNetDeltaMatchesAFullCopy();
  testChargeRecordHasNoUninitialisedBytes();
  testNetSpillRoundTrip();
  testLowMemFallbackMatches();
  testReclaimPathBoxCap();
  testRegionDamping();
  testRegionAbort();
  testAnnealedRefinement();
  testSlowPlateauStop();
  testSlowCut();
  testSlowOver();
  testWallAwareHeuristic();
  testGuardedFlushSurvivesAThrowingFlush();
  testBidirSearch();
  testSearchHeapMatchesPriorityQueue();
  testLateralShifts();
  testEvictChains();
  testScoreCapTableIsExact();
  testScoreLossTableIsExact();
  testStageReport();
  testLocalPatternBackendMatchesReference();
  testCommutingBatches();
  testSlowDagSameAtAnyThreadCount();
  testFastReadersMatchIostream();
  testIspd25Format();
  testWorkerPoolReuse();
  testNetClock();
}

// The self-test calls 175 to 197 of 197, in order.
inline void runTests7() {
  testEmitNetSolutionFastMatches();
  testPatternColorBatchesMatchesFirstFit();
  testCommutingDagOrder();
  testCriticalPathFirstDag();
  testBuildNetTreeMatchesReference();
  testSlackOverrideFile();
  testTimingMultFile();
  testTimingRowsFile();
  testLaFirst();
  testTimingTree();
  testPriceSeed();
  testSkipGiant();
  testLayerCountLimit();
  testPinReserve();
  testSplitInteriorCrossings();
  testRefineKeepAbove();
  testRouterScoreOnePlane();
  testLagrangeAndPortfolio();
  testExpMultiplier();
  testSlowProbe();
  testTimingLayerBiasPicksUpperMetal();
  testThreadedLayerAssignmentIsExact();
  testPatternIncrementalRefreshIsExact();
  testG24StreamingMatchesInMemory();
}

inline int run() {
  std::cout << "self test\n";
  runTests1();
  runTests2();
  runTests3();
  runTests4();
  runTests5();
  runTests6();
  runTests7();
  std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
  return failures == 0 ? 0 : 1;
}
