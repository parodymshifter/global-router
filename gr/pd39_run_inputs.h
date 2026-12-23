// pd39_run_inputs.h -- RouterRun::readInputs(): the design, the design-size checks and the files settings name
// Part of pd39route.cpp (R3, Part 216; split again in Part 286): included once, by pd39_run.h, at the place its code used to stand;
// not a standalone header -- it uses the code above that point. The routes are unchanged.
#pragma once

// Reads the files the ISPD 2025 timing settings name, in the order the settings are documented.
inline void RouterRun::readTimingFiles() {
  readTimingSlackFile();
  classifyTiming();
  readTimingBenefit();
  readTimingMult();
  readTimingRows();
  readTimingTree();
  readLaFirst();
  readPowerMult();
}

// PD39ROUTE_TIMING_SLACK (Part 134): the routed slack replaces or lowers the input slack.
inline void RouterRun::readTimingSlackFile() {
  if (const char *sf = settings::get("PD39ROUTE_TIMING_SLACK"); sf) { // Part 134: routed slack
    // PD39ROUTE_TIMING_SLACK_MODE: replace (default) -- the file's slack only, unlisted nets
    // unclassed; min -- each net keeps its input slack, lowered to the file's where that is worse
    const char *mv = settings::get("PD39ROUTE_TIMING_SLACK_MODE");
    const std::string mode = mv ? mv : "replace";
    if (mode != "replace" && mode != "min") {
      fail("PD39ROUTE_TIMING_SLACK_MODE must be replace or min (got '" + mode + "')");
    }
    std::string err;
    std::vector<float> routed;
    if (!loadSlackOverride(sf, gTiming.slack.size(), routed, err)) {
      fail("PD39ROUTE_TIMING_SLACK: " + err);
    }
    if (mode == "replace") {
      gTiming.slack.swap(routed);
    } else {
      for (size_t i = 0; i < routed.size(); ++i) {
        if (routed[i] == routed[i] && !(gTiming.slack[i] <= routed[i])) {
          gTiming.slack[i] = routed[i];
        }
      }
    }
    size_t listed = 0;
    for (float v : gTiming.slack) {
      listed += v == v;
    }
    std::cerr << "ISPD 2025 timing layers: routed slack for " << listed << " nets from " << sf << "\n";
  }
}

// Classes the nets by slack and sets the layer weights, strength and floor of the timing term.
inline void RouterRun::classifyTiming() {
  auto relative = [&](const std::vector<double> &vals, const char *name, std::vector<double> &out) {
    if (vals.empty()) {
      return;
    }
    if (static_cast<int>(vals.size()) != g24In.res.nLayers) {
      fail(std::string(name) + " has " + std::to_string(vals.size()) + " values; the design has " +
           std::to_string(g24In.res.nLayers) + " layers");
    }
    const double mx = *std::max_element(vals.begin(), vals.end());
    if (!(mx > 0)) {
      fail(std::string(name) + ": at least one value must be positive");
    }
    for (double x : vals) {
      out.push_back(x / mx);
    }
  };
  relative(layerR, "PD39ROUTE_LAYER_R", gTiming.relR);
  relative(layerC, "PD39ROUTE_LAYER_C", gTiming.relC);
  gTiming.kp = powerK;
  for (int c = 1; c <= 3 && !timingK.empty(); ++c) {
    gTiming.k[c] = timingK[static_cast<size_t>(c - 1)];
  }
  double worst = gTiming.classify();
  // PD39ROUTE_TIMING_SCALE=weights: k times how much this design's score
  // values timing against overflow -- |w_TNS| / w_overflow x |worst
  // slack| (ns) -- relative to ariane's (100 / 3e-7 x 0.4687), where
  // 40, 80, 160 was tuned (Part 133). 1 (default): k as given.
  if (const char *km = settings::get("PD39ROUTE_TIMING_KMIN"); km) { // Part 133 calibration
    std::vector<double> v;
    if (!parseDoubleList(km, v) || v.size() != 1 || v[0] < 0) {
      fail(std::string("PD39ROUTE_TIMING_KMIN must be one number >= 0 (got '") + km + "')");
    }
    gTiming.kMin = v[0];
  }
  scaleTimingStrength(worst);
  std::cerr << "ISPD 2025 timing layers: " << (gTiming.refQ < 0 ? "worst" : "reference") << " slack " << worst
            << " s; classes 1/2/3: " << gTiming.counts[1] << " / " << gTiming.counts[2] << " / " << gTiming.counts[3]
            << " nets, k " << gTiming.k[1] << " / " << gTiming.k[2] << " / " << gTiming.k[3] << ", kp " << gTiming.kp << (gTiming.gate ? ", gated (no bias on a full edge)" : "") << "\n";
}

// PD39ROUTE_TIMING_SCALE: the strength of the timing term, as given or scaled by the design's weights; worst is the worst slack.
inline void RouterRun::scaleTimingStrength(double &worst) {
  const char *sc = settings::get("PD39ROUTE_TIMING_SCALE");
  std::string scale = sc ? sc : "1";
  if (scale != "1" && scale != "weights") {
    fail("PD39ROUTE_TIMING_SCALE must be 1 or weights (got '" + scale + "')");
  }
  if (scale != "weights") {
    gTiming.applyFloor();
    worst = gTiming.classify();
  }
  if (scale == "weights") {
    if (!g24In.res.ppa || !(g24In.res.ppaWeight[3] > 0)) {
      fail("PD39ROUTE_TIMING_SCALE=weights needs a 2025 .cap with a positive overflow weight");
    }
    const double ref = 100.0 / 3e-7 * 0.4687;
    // the worst slack even under PD39ROUTE_TIMING_REF: the reference
    // changes which nets are classed, not how strong the bias is
    const double f =
        std::fabs(g24In.res.ppaWeight[1]) / g24In.res.ppaWeight[3] * std::fabs(gTiming.worstSlack) * 1e9 / ref;
    for (int c = 1; c <= 3; ++c) {
      gTiming.k[c] *= f;
    }
    // the power term: w_power / w_overflow relative to ariane's (300 / 3e-7)
    const double fp = std::fabs(g24In.res.ppaWeight[2]) / g24In.res.ppaWeight[3] / (300.0 / 3e-7);
    gTiming.kp *= fp;
    gTiming.applyFloor();
    worst = gTiming.classify();
    std::cerr << "ISPD 2025 timing layers: strength scaled by the design's weights x " << f << " (timing), x " << fp
              << " (power)\n";
  }
}

// PD39ROUTE_TIMING_BENEFIT (Part 205): the benefit weighting of the timing term.
inline void RouterRun::readTimingBenefit() {
  if (const char *bv = settings::get("PD39ROUTE_TIMING_BENEFIT"); bv && *bv) { // Part 205: g[,M[,P]]
    std::vector<double> v;
    if (!parseDoubleList(bv, v) || v.empty() || v.size() > 4 || v[0] < 0 || v[0] > 4 ||
        (v.size() > 1 && !(v[1] >= 1 && v[1] <= 1e6)) || (v.size() > 2 && !(v[2] >= 0 && v[2] <= 1e6)) ||
        (v.size() > 3 && !(v[3] == -1 || (v[3] >= 0 && v[3] <= 1)))) {
      fail(std::string("PD39ROUTE_TIMING_BENEFIT must be g[,M[,P[,q]]] with g 0-4, M >= 1, P >= 0, q -1 or 0-1 "
                       "(got '") + bv + "')");
    }
    if (v.size() > 3) {
      gTiming.benefitQ = v[3];
    }
    gTiming.benefitG = v[0];
    if (v.size() > 1) {
      gTiming.benefitM = v[1];
    }
    if (v.size() > 2) {
      gTiming.benefitP = v[2];
    }
    if (gTiming.benefitG > 0) {
      if (gTiming.hpwl.size() != gTiming.cls.size()) {
        fail("PD39ROUTE_TIMING_BENEFIT: the nets' geometry was not read with their slack");
      }
      gTiming.setBenefit();
      std::cerr << "ISPD 2025 timing layers: benefit weighting, the timing term x (W / " << gTiming.benefitRef
                << ")^" << gTiming.benefitG << " within [1/" << gTiming.benefitM << ", " << gTiming.benefitM
                << "], W = (HPWL + " << gTiming.benefitP << " x sinks) x sinks, reference "
                << (gTiming.benefitQ < 0 ? std::string("at an unchanged total pull")
                                         : "the " + std::to_string(gTiming.benefitQ) + " quantile")
                << "; " << gTiming.benefitHi
                << " classed nets at the upper bound, " << gTiming.benefitLo << " at the lower\n";
    }
  }
}

// PD39ROUTE_TIMING_MULT (Part 207): a timing multiplier per net.
inline void RouterRun::readTimingMult() {
  if (const char *mf = settings::get("PD39ROUTE_TIMING_MULT"); mf && *mf) { // Part 207: a multiplier per net
    if (!gTiming.mult.empty()) {
      fail("PD39ROUTE_TIMING_MULT cannot be combined with PD39ROUTE_TIMING_BENEFIT (both set the timing term's "
           "per-net multiplier)");
    }
    std::string err;
    std::vector<float> m;
    size_t listed = 0;
    if (!loadTimingMult(mf, gTiming.cls.size(), m, listed, err)) {
      fail("PD39ROUTE_TIMING_MULT: " + err);
    }
    size_t acting = 0;
    double lo = 1, hi = 1;
    for (size_t i = 0; i < m.size(); ++i) {
      if (gTiming.cls[i] > 0 && m[i] != 1.0f) {
        ++acting;
        lo = std::min(lo, static_cast<double>(m[i]));
        hi = std::max(hi, static_cast<double>(m[i]));
      }
    }
    gTiming.mult.swap(m);
    std::cerr << "ISPD 2025 timing layers: per-net multipliers from " << mf << ": " << listed << " nets listed, "
              << acting << " classed nets with a multiplier other than 1 (" << lo << " to " << hi << ")\n";
  }
}

// PD39ROUTE_TIMING_ROWS (Part 215): a whole layer row per net.
inline void RouterRun::readTimingRows() {
  if (const char *rf = settings::get("PD39ROUTE_TIMING_ROWS"); rf && *rf) { // Part 215: a whole row per net
    std::string err;
    const size_t L = static_cast<size_t>(g24In.res.nLayers);
    if (!loadTimingRows(rf, gTiming.cls.size(), L, gTiming.rowOf, gTiming.rowVals, err)) {
      fail("PD39ROUTE_TIMING_ROWS: " + err);
    }
    gTiming.rowL = L;
    const size_t listed = gTiming.rowVals.size() / L;
    double lo = 0, hi = 0;
    if (listed) {
      lo = *std::min_element(gTiming.rowVals.begin(), gTiming.rowVals.end());
      hi = *std::max_element(gTiming.rowVals.begin(), gTiming.rowVals.end());
    }
    std::cerr << "ISPD 2025 timing layers: per-net rows from " << rf << ": " << listed << " nets, values " << lo
              << " to " << hi << " (their class rows and multipliers replaced)\n";
  }
}

// PD39ROUTE_TIMING_TREE (Part 227): path-aware rows from the nets' trees.
inline void RouterRun::readTimingTree() {
  if (const char *tf = settings::get("PD39ROUTE_TIMING_TREE"); tf && *tf) { // Part 227: path-aware rows
    const size_t L = static_cast<size_t>(g24In.res.nLayers);
    if (layerR.size() != L || layerC.size() != L) {
      fail("PD39ROUTE_TIMING_TREE needs PD39ROUTE_LAYER_R and PD39ROUTE_LAYER_C with one value per layer (" +
           std::to_string(L) + "), and PD39ROUTE_TIMING_LAYERS and PD39ROUTE_POWER_LAYERS, which read them");
    }
    std::string err;
    std::vector<size_t> pinCount; // the sinks' pin indices checked now when the nets are read (not streamed)
    if (d.nets.size() == gTiming.cls.size()) {
      for (const Net &dn : d.nets) {
        pinCount.push_back(dn.pins.size());
      }
    }
    if (!loadTimingTree(tf, gTiming.cls.size(), gTimingTree, err, pinCount.empty() ? nullptr : &pinCount)) {
      fail("PD39ROUTE_TIMING_TREE: " + err);
    }
    gTimingTree.setLayers(layerR, layerC);
    size_t sinksN = gTimingTree.sinks.size(), unbiased = 0;
    for (size_t i = 0; i < gTimingTree.of.size(); ++i) {
      if (gTimingTree.of[i] >= 0 && gTiming.cls[i] == 0 && (gTiming.rowOf.empty() || gTiming.rowOf[i] < 0)) {
        ++unbiased;
      }
    }
    std::cerr << "ISPD 2025 timing layers: path-aware rows from " << tf << ": " << gTimingTree.entries.size()
              << " nets, " << sinksN << " sinks, GCell " << gTimingTree.um << " um, kp " << gTimingTree.kp
              << "; " << unbiased << " of them unclassed and without a row (not biased, so not used)\n";
  }
}

// PD39ROUTE_LA_FIRST (Part 279): the nets layer assignment takes first.
inline void RouterRun::readLaFirst() {
  if (const char *ff = settings::get("PD39ROUTE_LA_FIRST"); ff && *ff) { // Part 279: nets first in layer assignment
    std::string err;
    size_t listed = 0;
    if (!loadLaFirst(ff, gTiming.cls.size(), gLaFirstRank, listed, err)) {
      fail(std::string("PD39ROUTE_LA_FIRST: ") + err);
    }
    std::cerr << "ISPD 2025 layer assignment order: " << listed << " nets first, from " << ff << "\n";
  }
}

// PD39ROUTE_POWER_MULT (Part 245): the power term per net.
inline void RouterRun::readPowerMult() {
  if (const char *pf = settings::get("PD39ROUTE_POWER_MULT"); pf && *pf) { // Part 245: the power term per net
    if (!(gTiming.kp > 0) && !(gTimingTree.on() && gTimingTree.kp > 0)) {
      fail("PD39ROUTE_POWER_MULT needs a power term to scale: PD39ROUTE_POWER_LAYERS > 0 (or a "
           "PD39ROUTE_TIMING_TREE file whose kp is > 0)");
    }
    std::string err;
    std::vector<float> m;
    size_t listed = 0;
    if (!loadTimingMult(pf, gTiming.cls.size(), m, listed, err, true)) {
      fail("PD39ROUTE_POWER_MULT: " + err);
    }
    size_t zero = 0, other = 0, ownRow = 0, treeSet = 0;
    double lo = 1, hi = 1;
    for (size_t i = 0; i < m.size(); ++i) {
      if (m[i] == 1.0f) {
        continue;
      }
      m[i] == 0.0f ? ++zero : ++other;
      lo = std::min(lo, static_cast<double>(m[i]));
      hi = std::max(hi, static_cast<double>(m[i]));
      if (!gTiming.rowOf.empty() && gTiming.rowOf[i] >= 0) {
        ++ownRow;
      }
    }
    if (gTimingTree.on()) {
      for (size_t i = 0; i < gTimingTree.of.size() && i < m.size(); ++i) {
        if (gTimingTree.of[i] >= 0) {
          gTimingTree.entries[static_cast<size_t>(gTimingTree.of[i])].pm = m[i];
          treeSet += m[i] != 1.0f;
        }
      }
    }
    gTiming.pmult.swap(m);
    std::cerr << "ISPD 2025 power: per-net multipliers from " << pf << ": " << listed << " nets listed, " << zero
              << " at 0, " << other << " other than 1 (" << lo << " to " << hi << "); kp " << gTiming.kp
              << " in the class rows, " << treeSet << " tree nets scaled; " << ownRow
              << " nets with their own row keep it as given\n";
  }
}

// The ISPD 2024 score model: the capacity tables and the boundary floor the router's own score reads.
inline void RouterRun::buildG24ScoreModel() {
    const g24::Resources &res = g24In.res;
    const RoutingGrid &gg = d.grid;
    gScore.unitLength = res.unitLength;
    gScore.xPitch = res.xPitch;
    gScore.yPitch = res.yPitch;
    gScore.w = res.overflowCost;
    gScore.unitVia = res.unitVia;
    gScore.boundaryFloor = 0; // Part 222: the boundary GCells' idle loss (see ScoreModel)
    for (int z = 1; z < res.nLayers; ++z) {
      if (res.layers[z].dir == 0) {
        for (int y = 0; y < gg.ny; ++y) {
          gScore.boundaryFloor += res.overflowCost[z] * g24Loss(0, res.capacity(z, gg.nx - 1, y));
        }
      } else {
        for (int x = 0; x < gg.nx; ++x) {
          gScore.boundaryFloor += res.overflowCost[z] * g24Loss(0, res.capacity(z, x, gg.ny - 1));
        }
      }
    }
    // pd35route (memory): a table of the distinct capacities (0.0 for
    // layer 0 included) and a 1-byte index per edge when they fit.
    std::map<double, int> distinct{{0.0, 0}};
    for (double c : res.cap) {
      distinct.emplace(c, 0);
    }
    if (distinct.size() <= 256) {
      gScore.capTable.clear();
      for (auto &kv : distinct) {
        kv.second = static_cast<int>(gScore.capTable.size());
        gScore.capTable.push_back(kv.first);
      }
      gScore.capIdxH.assign(gg.hCount(), static_cast<uint8_t>(distinct[0.0]));
      gScore.capIdxV.assign(gg.vCount(), static_cast<uint8_t>(distinct[0.0]));
      for (int z = 1; z < res.nLayers; ++z) {
        for (int y = 0; y < gg.ny; ++y) {
          for (int x = 0; x + 1 < gg.nx; ++x) {
            gScore.capIdxH[gg.hIndex(x, y, z)] = static_cast<uint8_t>(distinct[res.capacity(z, x, y)]);
          }
        }
        for (int y = 0; y + 1 < gg.ny; ++y) {
          for (int x = 0; x < gg.nx; ++x) {
            gScore.capIdxV[gg.vIndex(x, y, z)] = static_cast<uint8_t>(distinct[res.capacity(z, x, y)]);
          }
        }
      }
      buildLossTable(); // pd36route
    } else {
      gScore.capH.assign(gg.hCount(), 0.0);
      gScore.capV.assign(gg.vCount(), 0.0);
      for (int z = 1; z < res.nLayers; ++z) {
        for (int y = 0; y < gg.ny; ++y) {
          for (int x = 0; x + 1 < gg.nx; ++x) {
            gScore.capH[gg.hIndex(x, y, z)] = res.capacity(z, x, y);
          }
        }
        for (int y = 0; y + 1 < gg.ny; ++y) {
          for (int x = 0; x < gg.nx; ++x) {
            gScore.capV[gg.vIndex(x, y, z)] = res.capacity(z, x, y);
          }
        }
      }
    }
}

// The ISPD 2024 / 2025 design, streamed, with the layer-assignment and score models built from it; false if it could not be read.
inline bool RouterRun::readG24Input(bool settingsOk) {
  bool read = false;
  step([&] {
    readG24Streaming(inCap, inNet, align, g24In, d);
    read = true;
  });
  if (!read) {
    return false;
  }
  g24Input = &g24In;
  if (settingsOk) {
    step([&] {
      if (gTiming.on) {
        readTimingFiles();
      }
    });
  } else {
    timingFilesSkipped = gTiming.on;
  }
  gViaDemand.dir.assign(g24In.res.nLayers, -1);
  for (int z = 1; z < g24In.res.nLayers; ++z) {
    gViaDemand.dir[z] = g24In.res.layers[z].dir;
  }
  std::cerr << "ISPD 2024 via demand in layer assignment: " << (gViaDemand.on ? "on" : "off") << "\n";
  if (gScore.on) {
    buildG24ScoreModel();
  }
  std::cerr << "ISPD 2024 layer assignment cost: " << (gScore.on ? "score" : "nthu") << "\n";
  if (gScore2D.on) {
    buildScore2D(g24In.res, d.grid);
  }
  std::cerr << "ISPD 2024 3D pattern reroute passes: " << gPattern3D.passes << "\n";
  std::cerr << "ISPD 2024 2D cost: " << (gScore2D.on ? "score" : "pd")
            << (gScore2D.on && !gScore2D.hist ? " (no history)" : "") << "\n";
  // pd35route (memory): the per-GCell capacity table has been copied
  // into the Design, the score model and the 2D score model; nothing
  // reads it after setup (the solution writer needs only the layer count).
  std::vector<double>().swap(g24In.res.cap);
  std::cerr << "ISPD 2024 input: " << g24In.res.xSize << " x " << g24In.res.ySize << " x " << g24In.res.nLayers
            << ", " << g24In.nNets << " nets\n";
  memTrace("input and Design");
  gStages.mark("read input", nullptr, -1, std::numeric_limits<double>::quiet_NaN(),
               std::to_string(d.nets.size()) + " nets");
  return true;
}

// The ISPD 2008 design, with the exempt giant nets dropped (Part 212); false if it could not be read.
inline bool RouterRun::readGrInput() {
  bool read = false;
  step([&] {
    d = readGr(inGr);
    read = true;
  });
  if (!read) {
    return false;
  }
  if (skipGiant) { // Part 212
      size_t k = dropGiantNets(d, gSkippedIds);
      std::cerr << "skip giant nets: " << k << " nets with more than " << kGiantNetPins
                << " pins left unrouted (the contest exempts them; PD39ROUTE_SKIP_GIANT)\n";
  }
  gStages.mark("read input", nullptr, -1, std::numeric_limits<double>::quiet_NaN(),
               std::to_string(d.nets.size()) + " nets");
  return true;
}

// The checks on the design and the inputs that need it: the price seed, the pin reserve, the 2D routes and the portfolio notice.
inline void RouterRun::readExtraInputs() {
  gLowMem = lowMem == "1" || (lowMem == "auto" && d.nets.size() > kLowMemNets);
  if (gLowMem) {
    std::cerr << "low-memory mode: on (" << d.nets.size() << " nets)\n";
  }
  if (!priceSeedPath.empty()) {
    step([&] {
      const std::string &path = priceSeedPath;
      std::string err;
      size_t listed = 0;
      if (!loadPriceSeed(path, d.grid, gSeedH, gSeedV, listed, err)) {
        fail("PD39ROUTE_PRICE_SEED: " + err);
      }
      double mx = 0;
      size_t pos = 0;
      for (float x : gSeedH) {
        mx = std::max(mx, static_cast<double>(x));
        pos += x > 0;
      }
      for (float x : gSeedV) {
        mx = std::max(mx, static_cast<double>(x));
        pos += x > 0;
      }
      std::cerr << "price seed: " << listed << " edges listed in " << path << ", " << pos << " priced (max " << mx
                << "), scale " << gSeedScale << "\n";
    });
  }
  if (gPinResAlpha > 0) {
    step([&] { // Part 266: after the exempt nets are dropped, so their pins do not count
      int maxRed = 0;
      const size_t edges = buildPinReserve(d.grid, d.nets, gPinResAlpha, gPinResP0, gPinResH, gPinResV, maxRed);
      std::cerr << "pin reserve: " << edges << " 2D edges priced lower, up to " << maxRed
                << " capacity units (alpha " << gPinResAlpha << " tracks per pin above " << gPinResP0 << ")\n";
    });
  }
  if (laFrom) {
    step([&] {
      rep.nets = readRouteAs2D(d, laFrom);
      prepareFor2DRefine(d, rep.nets);
    });
  }
  if (!gPortfolio.empty()) {
    std::cerr << "late-stage portfolio: path A runs as " << gPortfolio.size() + 1
              << " variants on their own threads (variant 0 = the run's own settings)"
              << (gPortfolioSpec ? ", the others started beside it and kept only if path A ends above the "
                                   "fallback threshold (cancelled otherwise)" +
                                   (gPortfolioDelay > 0.0
                                        ? ", once path A has run " +
                                              std::to_string(static_cast<long long>(gPortfolioDelay + 0.5)) +
                                              " s (PD39ROUTE_PORTFOLIO_DELAY)"
                                        : std::string())
                  : gPortfolioAfter ? ", the others only if path A ends above the fallback threshold"
                                    : ", all from the start")
              << (gLowMem ? "; low-memory mode keeps a copy per variant while they run" : "") << "\n";
  }
}

inline void RouterRun::readInputs() {
  gStages.begin(g24Mode ? "score (router's own)" : "real overflow"); // pd36route
  t0 = std::chrono::steady_clock::now();
  const bool settingsOk = problems.empty(); // the set-up below reads settings only when they are all valid
  if (!(g24Mode ? readG24Input(settingsOk) : readGrInput())) {
    return;
  }
  step([&] { checkSegRange(d); }); // pd35route: 16-bit route records
  step([&] { checkLayerCount(d.grid); }); // Part 264: 64-bit covered-layer masks
  if (!twoDOnly) {
    step([&] { checkIndexWidth(d.grid); }); // 32-bit indices (was checked before layer assignment)
  }
  readExtraInputs();
}
