// pd39_run_timing_inputs.h -- the files the ISPD 2025 timing settings name, read with the design (split out of pd39_run_inputs.h in
// Part 299). Included once, by pd39_run_inputs.h; not a standalone header -- it uses the code above that point.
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

/// Lowers each net's slack to the routed one where that is worse; an unlisted net (not a number) keeps its own.
inline void lowerSlack(const std::vector<float> &routed) {
  for (size_t i = 0; i < routed.size(); ++i) {
    if (routed[i] == routed[i] && !(gTiming.slack[i] <= routed[i])) {
      gTiming.slack[i] = routed[i];
    }
  }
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
      lowerSlack(routed);
    }
    size_t listed = 0;
    for (float v : gTiming.slack) {
      listed += v == v;
    }
    std::cerr << "ISPD 2025 timing layers: routed slack for " << listed << " nets from " << sf << "\n";
  }
}

/// Adds each layer's value, relative to the largest one, to out; `name` is the setting the values come from.
inline void relativeToLargest(const std::vector<double> &vals, const char *name, int nLayers, std::vector<double> &out) {
  if (vals.empty()) {
    return;
  }
  if (static_cast<int>(vals.size()) != nLayers) {
    fail(std::string(name) + " has " + std::to_string(vals.size()) + " values; the design has " +
         std::to_string(nLayers) + " layers");
  }
  const double mx = *std::max_element(vals.begin(), vals.end());
  if (!(mx > 0)) {
    fail(std::string(name) + ": at least one value must be positive");
  }
  for (double x : vals) {
    out.push_back(x / mx);
  }
}

// Classes the nets by slack and sets the layer weights, strength and floor of the timing term.
inline void RouterRun::classifyTiming() {
  relativeToLargest(layerR, "PD39ROUTE_LAYER_R", g24In.res.nLayers, gTiming.relR);
  relativeToLargest(layerC, "PD39ROUTE_LAYER_C", g24In.res.nLayers, gTiming.relC);
  gTiming.kp = powerK;
  for (int c = 1; c <= 3 && !timingK.empty(); ++c) {
    gTiming.k[c] = timingK[static_cast<size_t>(c - 1)];
  }
  double worst = gTiming.classify();
  // PD39ROUTE_TIMING_SCALE=weights: k times how much this design's score
  // values timing against overflow -- |w_TNS| / w_overflow x |worst
  // slack| (ns) -- relative to ariane's (100 / 3e-7 x 0.4687), where
  // 40, 80, 160 was tuned (Part 133). 1 (default): k as given.
  readTimingKmin(); // Part 133 calibration
  scaleTimingStrength(worst);
  std::cerr << "ISPD 2025 timing layers: " << (gTiming.refQ < 0 ? "worst" : "reference") << " slack " << worst
            << " s; classes 1/2/3: " << gTiming.counts[1] << " / " << gTiming.counts[2] << " / " << gTiming.counts[3]
            << " nets, k " << gTiming.k[1] << " / " << gTiming.k[2] << " / " << gTiming.k[3] << ", kp " << gTiming.kp
             << (gTiming.gate ? ", gated (no bias on a full edge)" : "") << "\n";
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
    const std::vector<double> v = timingBenefit(bv);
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

/// What the per-net power multipliers hold, for the report.
struct PowerMultCounts {
  size_t zero = 0, other = 0; ///< multipliers of zero, and any other than 1
  size_t ownRow = 0;          ///< nets with their own row, which keep it
  double lo = 1, hi = 1;      ///< the lowest (lo) and the highest (hi) multiplier
  /// Counts the multipliers m.
  explicit PowerMultCounts(const std::vector<float> &m) {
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
  }
};

/// Gives the nets with a timing tree their power multiplier; returns how many differ from 1.
inline size_t scaleTreePower(const std::vector<float> &m) {
  size_t scaled = 0;
  for (size_t i = 0; i < gTimingTree.of.size() && i < m.size(); ++i) {
    if (gTimingTree.of[i] >= 0) {
      gTimingTree.entries[static_cast<size_t>(gTimingTree.of[i])].pm = m[i];
      scaled += m[i] != 1.0f;
    }
  }
  return scaled;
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
    const PowerMultCounts n(m);
    const size_t treeSet = gTimingTree.on() ? scaleTreePower(m) : 0;
    gTiming.pmult.swap(m);
    std::cerr << "ISPD 2025 power: per-net multipliers from " << pf << ": " << listed << " nets listed, " << n.zero
              << " at 0, " << n.other << " other than 1 (" << n.lo << " to " << n.hi << "); kp " << gTiming.kp
              << " in the class rows, " << treeSet << " tree nets scaled; " << n.ownRow
              << " nets with their own row keep it as given\n";
  }
}
