// pd39_core14.h -- part 14 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 12447-13292 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// Calls f(isHorizontal, edgeIndex, amount) for each edge a via through
// layer z at (x, y) charges.
template <class F>
void forViaDemandEdges(const RoutingGrid &g, int x, int y, int z, F f) {
  if (z < 1 || z >= static_cast<int>(gViaDemand.dir.size())) {
    return;
  }
  if (gViaDemand.dir[z] == 0) {
    if (x > 0 && x < g.nx - 1) {
      f(true, g.hIndex(x - 1, y, z), 1);
      f(true, g.hIndex(x, y, z), 1);
    } else if (x > 0) {
      f(true, g.hIndex(x - 1, y, z), 2);
    } else if (x < g.nx - 1) {
      f(true, g.hIndex(x, y, z), 2);
    }
  } else if (gViaDemand.dir[z] == 1) {
    if (y > 0 && y < g.ny - 1) {
      f(false, g.vIndex(x, y - 1, z), 1);
      f(false, g.vIndex(x, y, z), 1);
    } else if (y > 0) {
      f(false, g.vIndex(x, y - 1, z), 2);
    } else if (y < g.ny - 1) {
      f(false, g.vIndex(x, y, z), 2);
    }
  }
}

// Charges a net's via demand (its final segments: wires, vias, pin access)
// into ru, logging every entry in `charge` for undo.
inline void chargeViaDemand(const RoutingGrid &g, RealUsage &ru, const std::vector<Seg> &segs, NetCharge *charge) {
  if (!gViaDemand.on) {
    return;
  }
  auto key = [&](int x, int y, int z) {
    return (static_cast<long long>(z) * g.ny + y) * static_cast<long long>(g.nx) + x;
  };
  std::unordered_set<long long> covered, charged;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      continue;
    }
    for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        covered.insert(key(x, y, s.l1));
      }
    }
  }
  for (const Seg &s : segs) {
    if (s.l1 == s.l2 || s.x1 != s.x2 || s.y1 != s.y2) {
      continue;
    }
    for (int z = std::min(s.l1, s.l2); z < std::max(s.l1, s.l2); ++z) {
      long long k = key(s.x1, s.y1, z);
      if (z < 1 || covered.count(k) || !charged.insert(k).second) {
        continue;
      }
      forViaDemandEdges(g, s.x1, s.y1, z, [&](bool h, size_t idx, int amount) {
        if (h) {
          ru.h[idx] += amount;
          if (charge) {
            charge->ruH.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(amount)});
          }
        } else {
          ru.v[idx] += amount;
          if (charge) {
            charge->ruV.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(amount)});
          }
        }
      });
    }
  }
}

/// pd33route: layer assignment priced in the ISPD 2024 score's own terms
/// (PD33ROUTE_LA_COST=score; needs PD33ROUTE_VIA_DEMAND=1; Part 103). The
/// evaluator charges each routing-layer GCell w_z * loss(demand, capacity),
/// loss = exp(0.5 * (d - c)) in tracks when c > 0.001, exp(0.75 * 2d) when c
/// is 0 and d > 0 -- soft: one track over a full GCell costs 5 (e^0.5 - 1)
/// = 3.2 at weight 5, less than one via (4). NTHU's cost (overflow as a hard
/// constraint, then vias) buys vias to avoid any overflow; this one pays for
/// each tile and each via-demand charge its exact marginal score,
/// w_z (loss(d + a) - loss(d)), and unitVia per via. Wirelength does not
/// depend on the layer, so it is left out. In negotiation rounds a net's new
/// assignment is kept only if it lowers the score over the edges its old and
/// new charges touch plus its own via cost -- the exact change in the total,
/// since the score is a sum over GCells -- so the total never rises and the
/// best-round restore (by overflow) is skipped.
struct ScoreModel {
  bool on = false; ///< whether the score model is on
  double roundGain = 0; ///< score removed by the current round's accepted nets
  std::vector<double> w;          ///< weight (w) per layer
  double unitVia = 0; ///< the cost of one via (unit via)
  /// Part 222 (2026-11-29): the evaluator's idle loss of the GCells no edge reaches -- the last column of every
  /// horizontal layer and the last row of every vertical one (an edge belongs to its lower-left GCell). Constant: those
  /// cells never carry demand. Zero on the 2024 designs (their boundary cells have no capacity), 7772 on visible ariane.
  double boundaryFloor = 0;
  std::vector<double> capH, capV; ///< tracks, per edge index (the GCell's)
  /// pd35route (memory): when a design has at most 256 distinct capacity
  /// values (mempool_cluster: 88), each edge keeps a 1-byte index into
  /// capTable instead of a double -- the same doubles, an eighth of the
  /// memory. capH / capV are then empty (tests fill them directly).
  std::vector<uint8_t> capIdxH, capIdxV;
  std::vector<double> capTable; ///< cap table: the distinct capacities
  /// pd36route: lossTable[k * (kLossMaxDh + 1) + dh] = g24Loss(dh,
  /// capTable[k]), filled by buildLossTable once capTable is final.
  static constexpr int kLossMaxDh = 511;
  std::vector<double> lossTable; ///< loss table: see above
  /// The capacity (cap) of a horizontal (h) or vertical edge i.
  double capOf(bool h, size_t i) const {
    if (h) {
      return capIdxH.empty() ? capH[i] : capTable[capIdxH[i]];
    }
    return capIdxV.empty() ? capV[i] : capTable[capIdxV[i]];
  }
  /// pd35route: the pattern reroute's wirelength term, per unit of length.
  double unitLength = 0;
  std::vector<long long> xPitch, yPitch; ///< the pitches of the columns (x) and rows (y)
};
ScoreModel gScore;

/// pd39route (Part 133): timing-driven layer choice, ISPD 2025 (off unless
/// PD39ROUTE_TIMING_LAYERS is set). A 2025 .net gives every pin a slack
/// (seconds); a net's is its lowest. Nets with negative slack fall in three
/// classes by slack / the design's worst (>= 0.1, >= 0.4, >= 0.7 -- near-zero
/// slack stays unclassed, CLAUDE.md "Net typing"), and a classed net's wire on
/// layer l costs, per GCell step, its wirelength term times k[class] x
/// R_l / max R in addition: delay-weighted wirelength, steering critical nets
/// to the upper metal (NanGate45: metal9-10 have ~1/95 of metal2's resistance).
/// Layer assignment's dynamic program and the 3D pattern passes both add it,
/// for the net they are placing (tLayerBias).
struct TimingLayerModel {
  bool on = false; ///< whether the timing term is on
  std::vector<float> slack;                 ///< slack per Design net (id order); NaN = no value
  std::vector<uint8_t> cls;                 ///< class (cls) per net: 0 (unclassed) .. 3 (most critical)
  double k[4] = {0, 0, 0, 0};               ///< strength k per class
  std::vector<double> relR;                 ///< rel: the relative resistance per layer: R_l / max R
  /// Part 133: PD39ROUTE_POWER_LAYERS -- every net's wire on layer l also
  /// pays kp x C_l / max C (switching power grows with wire capacitance;
  /// NanGate45's metal4-8 have the most, metal9-10 the least).
  double kp = 0;
  std::vector<double> relC;                 ///< per layer: C_l / max C (empty: no power term)
  /// Part 133: PD39ROUTE_TIMING_REF -- the slack the classes are measured
  /// against: < 0, the worst; else the refQ-quantile of the negative slacks
  /// (one outlier net no longer leaves every other net unclassed).
  double refQ = -1;
  double worstSlack = 0; ///< the lowest net slack (classify sets it; the weight scaling's slack)
  /// Part 133 calibration: PD39ROUTE_TIMING_KMIN -- after any scaling, the top
  /// class's k is at least this (all three scaled together). On 8 designs a
  /// weak bias made timing worse (it lifts parts of a critical net, adding
  /// vias, without enough low-resistance wire); every timing win had k3 >= ~17.
  double kMin = 0;
  /// Applies the floor kMin: scales the three classes' strengths up together.
  void applyFloor() {
    if (kMin > 0 && k[3] > 0 && k[3] < kMin) {
      const double f = kMin / k[3];
      for (int c = 1; c <= 3; ++c) {
        k[c] *= f;
      }
    }
  }
  std::vector<std::vector<double>> bias;    ///< bias by class, then layer: the class strength k times relR, plus kp times relC
  bool rowOn[4] = {false, false, false, false}; ///< per class: whether its row is on
  double rowMax[4] = {0, 0, 0, 0}; ///< per class: the row's largest value (max)
  size_t counts[4] = {0, 0, 0, 0}; ///< nets per class (counts)
  /// PD39ROUTE_TIMING_GATE=1: a layer's lower resistance counts only on a
  /// GCell edge with room for the net; on a full one the wire pays k[class]
  /// (the highest resistance's term), so the bias never buys overflow.
  bool gate = false;
  // Part 205: PD39ROUTE_TIMING_BENEFIT=g[,M[,P]] -- the timing term of a classed net's bias times
  // (W / W_ref)^g within [1/M, M], W = (HPWL + P x sinks) x sinks in GCell steps (P: a sink pin's capacitance in
  // steps of wire), W_ref the median W of the classed nets. Part 204: the bias pulls every step of a classed net
  // alike, while a step's benefit from a low-R layer -- (C downstream) x (critical sinks downstream) -- varies by
  // orders of magnitude between nets; the same layers handed out by benefit inside 8 x 8-GCell blocks cut the
  // modelled critical delay by two thirds, re-ordering inside a net by 2-6%. So the weight is per net: a long net
  // with many sinks bids more for metal9-10 than a short two-pin one. The power term is not scaled. Off (g 0):
  // byte-identical.
  std::vector<float> hpwl, sinks; ///< HPWL and sinks per net, from the reader (pins' bounding box half-perimeter; pins - 1)
  std::vector<float> mult;        ///< per net: the timing term's multiplier (empty: off)
  // Part 245: PD39ROUTE_POWER_MULT=<file> -- a multiplier per net for the power term (kp x C_l / max C) of its class
  // row and of its path-aware tree rows (TimingTree::Entry::pm), first use the driver's switching activity relative to
  // the wire-weighted mean, so the term's total pull is unchanged and lands on wire that switches (Part 245 A0: on
  // visible mempool_group 47% of signal wire is on nets that never switch). A net with its own row
  // (PD39ROUTE_TIMING_ROWS) keeps the row as given: its power part is the rows file's. Empty: off, byte-identical.
  std::vector<float> pmult;       ///< pmult: the power multiplier per net (empty: off)
  // Part 215: PD39ROUTE_TIMING_ROWS=<file> -- a listed net's whole bias row (one value per layer, timing and power
  // together) given outright, in place of its class's row and any multiplier: a delay model computed outside the
  // router (first use: Elmore with the driver's resistance) is scored without a rebuild. Empty: off.
  std::vector<int32_t> rowOf;     ///< per net: index of its row in rowVals / rowL, or -1
  std::vector<double> rowVals;    ///< rows, rowL values each
  size_t rowL = 0; ///< values per row (row L): the layers
  /// benefitQ (the fourth field): the reference W. In [0, 1]: that quantile of the classed nets' W (0.5: the first
  /// form, which only raised the pull -- the low tail of W is tight, no net fell below 0.78 -- and bought overflow:
  /// ariane -4.054 -> -4.073, mempool_tile_wrap -0.926 -> -0.625, Part 205). -1 (default): the W_ref at which the
  /// wire-weighted mean multiplier is 1, so the total pull is unchanged and only its distribution moves -- what
  /// Part 204's ceiling measured.
  double benefitG = 0, benefitM = 8, benefitP = 7, benefitRef = 0, benefitQ = -1;
  size_t benefitHi = 0, benefitLo = 0; ///< trace: nets whose benefit is at the upper / lower bound

  /// Part 205: the benefit weights: each classed net's W = (wire + P x sinks) x sinks (0 for the others); the classed ones also in `classed`.
  std::vector<double> benefitWeights(std::vector<double> &classed) const {
    std::vector<double> w(cls.size(), 0.0);
    for (size_t i = 0; i < cls.size(); ++i) {
      if (cls[i] > 0) {
        const double sk = std::max(1.0f, sinks[i]);
        w[i] = (static_cast<double>(hpwl[i]) + benefitP * sk) * sk;
        classed.push_back(w[i]);
      }
    }
    return w;
  }

  /// The reference W at quantile benefitQ of the classed nets.
  double benefitRefAtQuantile(std::vector<double> classed) const {
    const size_t at = std::min(classed.size() - 1, static_cast<size_t>(benefitQ * static_cast<double>(classed.size())));
    std::nth_element(classed.begin(), classed.begin() + static_cast<std::ptrdiff_t>(at), classed.end());
    return classed[at] > 0 ? classed[at] : 1.0;
  }

  /// The benefit's pull: the classed nets' wire (HPWL + 1), each times its multiplier at reference W `ref`.
  double benefitPull(const std::vector<double> &w, double ref) const {
    double sum = 0;
    for (size_t i = 0; i < cls.size(); ++i) {
      if (cls[i] > 0) {
        sum += std::min(benefitM, std::max(1.0 / benefitM, std::pow(w[i] / ref, benefitG))) * (hpwl[i] + 1.0);
      }
    }
    return sum;
  }

  /// The reference W at which the mean multiplier, weighted by wire, is 1: bisection on its log (the mean falls as it rises).
  double benefitRefAtMeanOne(const std::vector<double> &w, const std::vector<double> &classed) const {
    double lo = std::log(*std::min_element(classed.begin(), classed.end()) / (benefitM * benefitM + 1.0) + 1e-300);
    double hi = std::log(*std::max_element(classed.begin(), classed.end()) * (benefitM * benefitM + 1.0) + 1e-300);
    double len = 0;
    for (size_t i = 0; i < cls.size(); ++i) {
      len += cls[i] > 0 ? hpwl[i] + 1.0 : 0.0;
    }
    for (int it = 0; it < 80; ++it) {
      const double mid = 0.5 * (lo + hi);
      (benefitPull(w, std::exp(mid)) > len ? lo : hi) = mid;
    }
    return std::exp(0.5 * (lo + hi));
  }

  /// Sets each classed net's multiplier from its W, held to [1 / M, M], and counts those at the bounds.
  void setMultipliers(const std::vector<double> &w) {
    mult.assign(cls.size(), 1.0f);
    for (size_t i = 0; i < cls.size(); ++i) {
      if (cls[i] <= 0) {
        continue;
      }
      double m = std::pow(w[i] / benefitRef, benefitG);
      if (m >= benefitM) {
        m = benefitM;
        ++benefitHi;
      } else if (m <= 1.0 / benefitM) {
        m = 1.0 / benefitM;
        ++benefitLo;
      }
      mult[i] = static_cast<float>(m);
    }
  }

  /// Part 205: the timing term's multiplier per net (empty when the setting is off or no net is classed).
  void setBenefit() {
    mult.clear();
    benefitHi = benefitLo = 0;
    if (!(benefitG > 0) || hpwl.size() != cls.size() || sinks.size() != cls.size()) {
      return;
    }
    std::vector<double> classed;
    const std::vector<double> w = benefitWeights(classed);
    if (classed.empty()) {
      return;
    }
    benefitRef = benefitQ >= 0 ? benefitRefAtQuantile(classed) : benefitRefAtMeanOne(w, classed);
    setMultipliers(w);
  }
  /// The bias row for a net, or null when it has none.
  const double *biasFor(const Net *n) const {
    if (!on || !n || n->id < 0 || static_cast<size_t>(n->id) >= cls.size()) {
      return nullptr;
    }
    const uint8_t c = cls[static_cast<size_t>(n->id)];
    return rowOn[c] ? bias[c].data() : nullptr;
  }
  /// The largest value (max) of a net's bias row, 0 when it has none.
  double biasMaxFor(const Net *n) const {
    if (!biasFor(n)) {
      return 0.0;
    }
    return rowMax[cls[static_cast<size_t>(n->id)]];
  }
  /// classes from slack (the thresholds above); returns the reference slack
  /// (the worst, or the refQ-quantile of the negative slacks)
  double classify() {
    double worst = 0;
    std::vector<float> neg;
    for (float v : slack) {
      if (v == v && v < 0) {
        worst = std::min(worst, static_cast<double>(v));
        neg.push_back(v);
      }
    }
    worstSlack = worst;
    if (refQ >= 0 && !neg.empty()) {
      const size_t at = std::min(neg.size() - 1, static_cast<size_t>(refQ * static_cast<double>(neg.size())));
      std::nth_element(neg.begin(), neg.begin() + static_cast<std::ptrdiff_t>(at), neg.end());
      worst = neg[at];
    }
    cls.assign(slack.size(), 0);
    for (size_t c = 0; c < 4; ++c) {
      counts[c] = 0;
    }
    for (size_t i = 0; i < slack.size(); ++i) {
      const float v = slack[i];
      uint8_t c = 0;
      if (worst < 0 && v == v && v < 0) {
        const double r = std::min(1.0, v / worst);
        c = r >= 0.7 ? 3 : r >= 0.4 ? 2 : r >= 0.1 ? 1 : 0;
      }
      cls[i] = c;
      ++counts[c];
    }
    const size_t L = std::max(relR.size(), relC.size());
    bias.assign(4, std::vector<double>(L, 0.0));
    for (int c = 0; c < 4; ++c) {
      rowOn[c] = false;
      rowMax[c] = 0;
      for (size_t l = 0; l < L; ++l) {
        if (c > 0 && l < relR.size()) {
          bias[c][l] += k[c] * relR[l];
        }
        if (l < relC.size()) {
          bias[c][l] += kp * relC[l];
        }
        rowOn[c] = rowOn[c] || bias[c][l] != 0.0;
        rowMax[c] = std::max(rowMax[c], bias[c][l]);
      }
    }
    return worst;
  }
};
TimingLayerModel gTiming;

/// Reads a file of "<net index> <value>" lines ('#' lines are comments) and calls store(index, value) for each. False,
/// with a message that names the line, on a malformed line, an index out of range, or a value that is not finite or
/// that valid(value) refuses; `what` names the value in the message.
template <class Valid, class Store>
bool readNetValues(const std::string &path, size_t nNets, const std::string &what, Valid valid, Store store, std::string &err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  std::string line;
  size_t lineNo = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    long long idx = -1;
    double v = 0;
    std::string extra;
    if (!(ls >> idx >> v) || (ls >> extra) || idx < 0 || static_cast<size_t>(idx) >= nNets || !std::isfinite(v) || !valid(v)) {
      err = path + ":" + std::to_string(lineNo) + ": expected '<net index 0.." + std::to_string(nNets - 1) + "> <" + what +
            ">', got '" + line + "'";
      return false;
    }
    store(static_cast<size_t>(idx), v);
  }
  return true;
}

// pd39route (Part 134): PD39ROUTE_TIMING_SLACK=<file> -- the nets' slack as OpenROAD measured it on a
// routed solution (gr/timing_loop.py writes it), in place of the input's pin slack. One line per net:
// "<net index in the .net's order> <slack, seconds>"; '#' lines are comments. Every net not listed
// gets no slack (unclassed). Fails on a malformed line, an index out of range or a non-finite slack.
inline bool loadSlackOverride(const std::string &path, size_t nNets, std::vector<float> &slack, std::string &err) {
  slack.assign(nNets, std::numeric_limits<float>::quiet_NaN());
  return readNetValues(path, nNets, "slack", [](double) { return true; },
                       [&](size_t i, double v) { slack[i] = static_cast<float>(v); }, err);
}
// pd39route (Part 215): PD39ROUTE_TIMING_ROWS=<file> -- one line per listed net: "<net index> <v_1> ... <v_L>",
// one value per layer, each finite and in [0, 1e6]; '#' lines are comments. Fails on a malformed line, a wrong
// number of values, an index out of range or listed twice.
inline bool loadTimingRows(const std::string &path, size_t nNets, size_t L, std::vector<int32_t> &rowOf,
                    std::vector<double> &vals, std::string &err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  rowOf.assign(nNets, -1);
  vals.clear();
  std::string line;
  size_t lineNo = 0;
  int32_t rows = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    long long idx = -1;
    std::vector<double> v;
    std::string tok;
    bool ok = static_cast<bool>(ls >> idx) && idx >= 0 && static_cast<size_t>(idx) < nNets;
    while (ok && ls >> tok) {
      char *end = nullptr;
      const double x = std::strtod(tok.c_str(), &end);
      if (!end || *end || !std::isfinite(x) || x < 0 || x > 1e6) {
        ok = false;
      } else {
        v.push_back(x);
      }
    }
    if (!ok || v.size() != L || rowOf[static_cast<size_t>(idx)] >= 0) {
      err = path + ":" + std::to_string(lineNo) + ": expected '<net index 0.." + std::to_string(nNets - 1) + "> " +
            "followed by " + std::to_string(L) + " values in [0, 1e6]', each net once, got '" + line + "'";
      return false;
    }
    rowOf[static_cast<size_t>(idx)] = rows++;
    vals.insert(vals.end(), v.begin(), v.end());
  }
  return true;
}

// pd39route (Part 207): PD39ROUTE_TIMING_MULT=<file> -- a multiplier per net for the timing term of its bias
// (the power term is not scaled), in place of PD39ROUTE_TIMING_BENEFIT's own formula: any per-net weighting can
// then be scored without a rebuild (first use: the driver's resistance, from the DEF and the Liberty library).
// One line per net: "<net index in the .net's order> <multiplier>"; '#' lines are comments; a net not listed
// keeps 1. Fails on a malformed line, an index out of range, or a multiplier that is not in (0, 1e6].
// Part 245: PD39ROUTE_POWER_MULT reads the same format through allowZero (a net that never switches pays no power term).
inline bool loadTimingMult(const std::string &path, size_t nNets, std::vector<float> &mult, size_t &listed, std::string &err,
                    bool allowZero = false) {
  mult.assign(nNets, 1.0f);
  listed = 0;
  const auto valid = [&](double v) { return (allowZero ? v >= 0 : v > 0) && v <= 1e6; };
  const auto store = [&](size_t i, double v) {
    mult[i] = static_cast<float>(v);
    ++listed;
  };
  return readNetValues(path, nNets, std::string("multiplier in ") + (allowZero ? "[0" : "(0") + ", 1e6]", valid, store, err);
}
// the net being placed: its per-layer multipliers, or nullptr (no bias)
thread_local const double *tLayerBias = nullptr;
thread_local double tLayerBiasMax = 0; // that net's k[class] (the gate's full-edge term)
/// Puts a net's layer bias in force for this scope's lifetime.
struct LayerBiasScope {
  const double *prev; ///< prev, the bias row in force before
  double prevMax; ///< the previous row's largest value (prev max)
  double row[16]; ///< Part 205: this net's own row when the benefit weighting scales its timing term
  /// Puts net n's layer bias in force.
  explicit LayerBiasScope(const Net *n) : prev(tLayerBias), prevMax(tLayerBiasMax) {
    tLayerBias = gTiming.biasFor(n);
    tLayerBiasMax = gTiming.biasMaxFor(n);
    if (tLayerBias && !gTiming.mult.empty()) {
      const size_t i = static_cast<size_t>(n->id);
      const uint8_t c = gTiming.cls[i];
      const size_t L = gTiming.bias[c].size();
      const double m = gTiming.mult[i];
      if (c > 0 && m != 1.0 && L <= 16) {
        double mx = 0;
        for (size_t l = 0; l < L; ++l) {
          row[l] = gTiming.bias[c][l] + (m - 1.0) * (l < gTiming.relR.size() ? gTiming.k[c] * gTiming.relR[l] : 0.0);
          mx = std::max(mx, row[l]);
        }
        tLayerBias = row;
        tLayerBiasMax = mx;
      }
    }
    if (tLayerBias && !gTiming.pmult.empty() && gTiming.kp > 0) { // Part 245: the power term per net
      const size_t i = static_cast<size_t>(n->id);
      const size_t L = gTiming.bias[gTiming.cls[i]].size();
      const double m = gTiming.pmult[i];
      if (m != 1.0 && L <= 16) {
        const double *src = tLayerBias; // the class row, or this scope's own row (row[], updated in place)
        double mx = 0;
        for (size_t l = 0; l < L; ++l) {
          row[l] = src[l] + (m - 1.0) * (l < gTiming.relC.size() ? gTiming.kp * gTiming.relC[l] : 0.0);
          mx = std::max(mx, row[l]);
        }
        tLayerBias = row;
        tLayerBiasMax = mx;
      }
    }
    if (n && !gTiming.rowOf.empty() && n->id >= 0 && static_cast<size_t>(n->id) < gTiming.rowOf.size() &&
        gTiming.rowOf[static_cast<size_t>(n->id)] >= 0) { // Part 215: the net's own row, outright
      const double *r = gTiming.rowVals.data() + static_cast<size_t>(gTiming.rowOf[static_cast<size_t>(n->id)]) * gTiming.rowL;
      tLayerBias = r;
      tLayerBiasMax = *std::max_element(r, r + gTiming.rowL);
    }
  }
  /// Restores the previous layer bias.
  ~LayerBiasScope() {
    tLayerBias = prev;
    tLayerBiasMax = prevMax;
  }
};
// The bias multiplier on one GCell edge of layer l, `demand` the edge's
// usage with the net on it (half tracks) and `cap` its capacity (tracks).
inline double layerBiasAt(int l, long long demand, double cap) {
  if (gTiming.gate && static_cast<double>(demand) > 2.0 * cap) {
    return tLayerBiasMax;
  }
  return tLayerBias[l];
}

/// Part 227 (#1 of recaps/unexplored-2026-11-26.md): PD39ROUTE_TIMING_TREE=<file> -- path-aware Elmore weights. A
/// listed net's wire is weighed per GCell step by where the step sits in its tree, rooted at the driver, instead of
/// one row for the whole net (PD39ROUTE_TIMING_ROWS, Part 215). Putting a step of length 1 um on layer l changes the
/// net's criticality-weighted Elmore delay sum_s crit_s x delay_s by
///     w(l) = C_l x A + R_l x B,
///     A = R_drv x crit_total + sum over the steps f above this one of r x crit_below(f) + r / 2 x crit_below(v)
///         (the resistance each critical sink shares with the step: the step's capacitance loads them through it),
///     B = crit_below(v) x C_down,  C_down = (steps below v + 1/2) x um x c + the sink pins' capacitance below v
/// (v the step's far end; r, c: the mean R and C of metal2-L per GCell step and per um, standing in for the wire's
/// unknown layers above and below). Its row on the step is knet x w(l) + kp x C_l / max C, the same form and units as
/// elmore_rows.py's per-net row, which is the special case A = R_drv, B = one C_down for the whole net. With the
/// sinks' crit summing to 1 the two agree in size at the driver; what changes is the order of the layers along the
/// tree (Part 224's offline check: 9.6-22.9% of layer pairs ordered differently). A listed net whose driver or some
/// sink is not on its tree keeps its row (counted). Off: nothing here runs, so the routes are byte-identical.
///
/// The file: '#' lines are comments; first a line "tree <um> <kp>" (GCell width in microns, the power term's
/// weight), then one line per net: "<net index> <knet> <R_drv kOhm> <m> m x (<pin> <cap fF> <crit>)", <pin> the
/// sink's index in the net's pin list (1 .. pins - 1; pin 0 is the driver), so its tile is the router's own (the
/// access point it chose); knet > 0, every value finite, cap and crit >= 0, crit summing to 1 (+-1e-3).
struct TimingTree {
  /// One sink of a timing tree.
  struct Sink {
    int pin;          ///< index in the net's pins (>= 1)
    double cap, crit; ///< its pin capacitance (cap) in fF, and its criticality (crit)
  };
  /// One listed net's entry.
  struct Entry {
    double knet = 0, rdrv = 0; ///< the net's strength (knet), and its driver's resistance (rdrv) in kOhm
    double pm = 1; ///< Part 245: pm, the net's power multiplier (PD39ROUTE_POWER_MULT; 1 when off)
    uint32_t s0 = 0, s1 = 0; ///< its sinks: [s0, s1) in sinks
  };
  double um = 0, kp = 0; ///< the GCell width in microns (um), and the power term's weight (kp)
  std::vector<int32_t> of;        ///< of[net], per net: its entry, or -1
  std::vector<Entry> entries; ///< the entries of the listed nets
  std::vector<Sink> sinks; ///< their sinks
  std::vector<double> R, C;       ///< per layer, kOhm/um and fF/um (PD39ROUTE_LAYER_R / _C)
  double rstep = 0, cstepUm = 0;  ///< the mean R of metal2-L per GCell step; the mean C per um
  double cmax = 0; ///< the largest C over the layers (cmax)
  /// Whether any net is listed: the rows are on.
  bool on() const { return !entries.empty(); }
  /// The entry for a net, or null.
  const Entry *entryFor(const Net *n) const {
    if (!n || n->id < 0 || static_cast<size_t>(n->id) >= of.size() || of[static_cast<size_t>(n->id)] < 0) {
      return nullptr;
    }
    return &entries[static_cast<size_t>(of[static_cast<size_t>(n->id)])];
  }
  /// counters (trace): trees used (given path-aware rows), and those fallen back to the net's row (driver or a sink off its tree)
  std::atomic<size_t> used{0}, fellBack{0};
  /// Sets the layers' resistance r and capacitance c, and the means taken from them.
  void setLayers(const std::vector<double> &r, const std::vector<double> &c) {
    R = r;
    C = c;
    double rs = 0, cs = 0;
    for (size_t l = 1; l < R.size(); ++l) {
      rs += R[l];
      cs += C[l];
    }
    const double n = static_cast<double>(R.size() > 1 ? R.size() - 1 : 1);
    rstep = um * rs / n;
    cstepUm = cs / n;
    cmax = C.empty() ? 0 : *std::max_element(C.begin(), C.end());
  }
  /// A rooted tree with its sinks: nodes 0..N-1.
  struct Rooted {
    const std::vector<int> &order;    ///< the nodes, root first, every node after its parent (the order)
    const std::vector<int> &parent;   ///< per node: its parent (root: -1)
    const std::vector<int> &len;      ///< per node: the length in steps of the edge from its parent (len)
    const std::vector<double> &cap;   ///< per node: its sink pins' capacitance (cap)
    const std::vector<double> &crit;  ///< per node: its sink pins' criticality (crit)
  };
  /// A and B (see above) of every edge of a rooted tree, averaged over the edge's steps. Nodes 0..N-1; `order` lists
  /// them root first, every node after its parent; parent[v] (root: -1), len[v] the steps of the edge parent -> v,
  /// cap[v] / crit[v] the sink pins at v. A[v], B[v] belong to the edge parent -> v (the root's are 0).
  void nodeAB(const Entry &e, const Rooted &t, std::vector<double> &A, std::vector<double> &B) const {
    const std::vector<int> &order = t.order, &parent = t.parent, &len = t.len;
    const size_t N = parent.size();
    static thread_local std::vector<double> bSteps, bCap, bCrit, shared;
    bSteps.assign(N, 0.0);
    bCap.assign(t.cap.begin(), t.cap.end());
    bCrit.assign(t.crit.begin(), t.crit.end());
    for (size_t k = order.size(); k-- > 1;) {
      const size_t v = static_cast<size_t>(order[k]), u = static_cast<size_t>(parent[v]);
      bSteps[u] += bSteps[v] + len[v];
      bCap[u] += bCap[v];
      bCrit[u] += bCrit[v];
    }
    A.assign(N, 0.0);
    B.assign(N, 0.0);
    shared.assign(N, 0.0);
    shared[static_cast<size_t>(order[0])] = e.rdrv * bCrit[static_cast<size_t>(order[0])];
    for (size_t k = 1; k < order.size(); ++k) {
      const size_t v = static_cast<size_t>(order[k]), u = static_cast<size_t>(parent[v]);
      const double n = len[v], cb = bCrit[v];
      A[v] = shared[u] + rstep * cb * n / 2.0;
      B[v] = cb * ((bSteps[v] + n / 2.0) * um * cstepUm + bCap[v]);
      shared[v] = shared[u] + rstep * cb * n;
    }
  }
  /// The row of one step from its A and B: knet x (C_l x A + R_l x B) + pm x kp x C_l / max C.
  double rowAt(const Entry &e, double A, double B, size_t l) const {
    return e.knet * (C[l] * A + R[l] * B) + (cmax > 0 ? e.pm * kp * C[l] / cmax : 0.0);
  }
  /// rows[v * L + l] and rmax[v] for every edge parent -> v (nodeAB's inputs; the root's row is unused)
  void edgeRows(const Entry &e, const Rooted &t, std::vector<double> &rows, std::vector<double> &rmax) const {
    static thread_local std::vector<double> A, B;
    nodeAB(e, t, A, B);
    const size_t N = t.parent.size(), L = R.size();
    rows.assign(N * L, 0.0);
    rmax.assign(N, 0.0);
    for (size_t k = 1; k < t.order.size(); ++k) {
      const size_t v = static_cast<size_t>(t.order[k]);
      for (size_t l = 0; l < L; ++l) {
        rows[v * L + l] = rowAt(e, A[v], B[v], l);
        rmax[v] = std::max(rmax[v], rows[v * L + l]);
      }
    }
  }
};
TimingTree gTimingTree;

// pinCount (optional): each net's pin count, to refuse a sink index past its pins at load time
// loadTimingTree, part 1: the next statements of the test
template <class T0, class T1> void loadTimingTreePart1(T0 &nNets, T1 &tt) {
  tt.of.assign(nNets, -1);
  tt.entries.clear();
  tt.sinks.clear();
}

/// Reads one finite number from a timing-tree line into x; false if the token is missing or not a number.
static inline bool timingTreeNumber(std::istringstream &ls, double &x) {
  std::string tok;
  if (!(ls >> tok)) {
    return false;
  }
  char *end = nullptr;
  x = std::strtod(tok.c_str(), &end);
  return end && !*end && std::isfinite(x);
}

/// Reads one plain non-negative decimal (at most 9 digits) from a timing-tree line into v; false if it is not one.
static inline bool timingTreeIndex(std::istringstream &ls, int &v) {
  std::string tok;
  if (!(ls >> tok) || tok.empty() || tok.size() > 9 || tok.find_first_not_of("0123456789") != std::string::npos) {
    return false;
  }
  v = std::stoi(tok);
  return true;
}

// loadTimingTree, part 1: the next statements of the test
template <class T0, class T1> void loadTimingTreeXPart1(T0 &nNets, T1 &tt) {
  loadTimingTreePart1(nNets, tt);
}

inline bool loadTimingTree(const std::string &path, size_t nNets, TimingTree &tt, std::string &err,
                    const std::vector<size_t> *pinCount = nullptr) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  loadTimingTreeXPart1(nNets, tt);
  std::string line;
  size_t lineNo = 0;
  bool header = false;
  auto bad = [&](const std::string &what) {
    err = path + ":" + std::to_string(lineNo) + ": " + what + ", got '" + line + "'";
    return false;
  };
  auto num = [](std::istringstream &ls, double &x) { return timingTreeNumber(ls, x); };
  auto index = [](std::istringstream &ls, int &v) { return timingTreeIndex(ls, v); };
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    std::string extra;
    if (!header) {
      std::string w;
      if (!(ls >> w) || w != "tree" || !num(ls, tt.um) || !num(ls, tt.kp) || (ls >> extra) || !(tt.um > 0) ||
          tt.kp < 0) {
        return bad("expected the header 'tree <GCell width in um, > 0> <kp >= 0>'");
      }
      header = true;
      continue;
    }
    long long idx = -1;
    TimingTree::Entry e;
    double m = -1;
    if (!(ls >> idx) || idx < 0 || static_cast<size_t>(idx) >= nNets || !num(ls, e.knet) || !(e.knet > 0) ||
        !num(ls, e.rdrv) || e.rdrv < 0 || !num(ls, m) || m < 1 || m != std::floor(m) || m > 1e6) {
      return bad("expected '<net index 0.." + std::to_string(nNets - 1) +
                 "> <knet > 0> <R_drv >= 0> <sinks >= 1>' and the sinks");
    }
    if (tt.of[static_cast<size_t>(idx)] >= 0) {
      return bad("net " + std::to_string(idx) + " listed twice");
    }
    e.s0 = static_cast<uint32_t>(tt.sinks.size());
    double critSum = 0;
    for (long long k = 0; k < static_cast<long long>(m); ++k) {
      TimingTree::Sink sk{};
      if (!index(ls, sk.pin) || sk.pin < 1 || !num(ls, sk.cap) || !num(ls, sk.crit) || sk.cap < 0 || sk.crit < 0) {
        return bad("sink " + std::to_string(k + 1) + " of " + std::to_string(static_cast<long long>(m)) +
                   ": expected '<pin >= 1> <cap >= 0> <crit >= 0>'");
      }
      if (pinCount && static_cast<size_t>(sk.pin) >= (*pinCount)[static_cast<size_t>(idx)]) {
        return bad("sink pin " + std::to_string(sk.pin) + " of net " + std::to_string(idx) + ", which has " +
                   std::to_string((*pinCount)[static_cast<size_t>(idx)]) + " pins");
      }
      critSum += sk.crit;
      tt.sinks.push_back(sk);
    }
    if (ls >> extra) {
      return bad("text after the last sink");
    }
    if (std::fabs(critSum - 1.0) > 1e-3) {
      return bad("the sinks' crit sums to " + std::to_string(critSum) + ", not 1");
    }
    e.s1 = static_cast<uint32_t>(tt.sinks.size());
    tt.of[static_cast<size_t>(idx)] = static_cast<int32_t>(tt.entries.size());
    tt.entries.push_back(e);
  }
  if (!header) {
    lineNo = 0;
    line = "";
    return bad("no 'tree <um> <kp>' header");
  }
  return true;
}

// Part 227: the rows of a layer-assignment tree's edges for the net being placed (set by TreeRowsScope around
// layerAssignDP; nullptr: the net's row, tLayerBias, as before). Indexed by the edge: rows[e * L + l], rmax[e].
thread_local const double *tEdgeRows = nullptr;
thread_local const double *tEdgeRowMax = nullptr;
inline double rowBiasAt(const double *row, double rowMax, int l, long long demand, double cap) {
  if (gTiming.gate && static_cast<double>(demand) > 2.0 * cap) {
    return rowMax;
  }
  return row[l];
}

// loss in half-track units (dh = demand in half tracks, c in tracks).
inline double g24Loss(long long dh, double c) {
  if (c > 0.001) {
    return detmath::exp(0.5 * ((static_cast<double>(dh) - 2.0 * c) / 2.0));
  }
  if (c >= 0 && dh > 0) {
    return detmath::exp(0.75 * static_cast<double>(dh));
  }
  return 0.0;
}

inline int edgeLayerOf(const RoutingGrid &g, bool h, size_t idx) {
  size_t plane = h ? static_cast<size_t>(g.ny) * static_cast<size_t>(g.nx - 1)
                   : static_cast<size_t>(g.ny - 1) * static_cast<size_t>(g.nx);
  return static_cast<int>(idx / plane);
}

// pd36route: fills gScore.lossTable from gScore.capTable (empty when there
// is no capacity table).
inline void buildLossTable() {
  gScore.lossTable.clear();
  if (gScore.capTable.empty()) {
    return;
  }
  const size_t row = ScoreModel::kLossMaxDh + 1;
  gScore.lossTable.resize(gScore.capTable.size() * row);
  for (size_t k = 0; k < gScore.capTable.size(); ++k) {
    for (int dh = 0; dh <= ScoreModel::kLossMaxDh; ++dh) {
      gScore.lossTable[k * row + static_cast<size_t>(dh)] = g24Loss(dh, gScore.capTable[k]);
    }
  }
}

// The score change of adding `amount` half tracks to an edge now at `cur`.
inline double scoreMarginal(const RoutingGrid &g, bool h, size_t idx, long long cur, int amount) {
  // pd36route: the same two losses from the table when both demands fit.
  const std::vector<uint8_t> &ci = h ? gScore.capIdxH : gScore.capIdxV;
  if (!gScore.lossTable.empty() && !ci.empty() && cur >= 0 && amount >= 0 &&
      cur + amount <= ScoreModel::kLossMaxDh) {
    const double *row = &gScore.lossTable[static_cast<size_t>(ci[idx]) * (ScoreModel::kLossMaxDh + 1)];
    return gScore.w[edgeLayerOf(g, h, idx)] * (row[cur + amount] - row[cur]);
  }
  double c = gScore.capOf(h, idx);
  return gScore.w[edgeLayerOf(g, h, idx)] * (g24Loss(cur + amount, c) - g24Loss(cur, c));
}

// pd36route: g24Loss(dh, capOf(h, idx)) from the loss table when it fits.
inline double edgeLoss(bool h, size_t idx, long long dh) {
  const std::vector<uint8_t> &ci = h ? gScore.capIdxH : gScore.capIdxV;
  if (!gScore.lossTable.empty() && !ci.empty() && dh >= 0 && dh <= ScoreModel::kLossMaxDh) {
    return gScore.lossTable[static_cast<size_t>(ci[idx]) * (ScoreModel::kLossMaxDh + 1) + static_cast<size_t>(dh)];
  }
  return g24Loss(dh, gScore.capOf(h, idx));
}

// The score over every edge either charge touches, at the current usage.
inline double localScore(const RoutingGrid &g, const RealUsage &ru, const NetCharge &a, const NetCharge &b) {
  // pd39route: the distinct edges in index order (sorted vectors, not hash
  // sets): a hash set's order differs between standard libraries, and
  // floating-point addition is not associative.
  std::vector<size_t> hs, vs;
  for (const NetCharge *c : {&a, &b}) {
    for (const ChargeEntry &e : c->ruH) {
      hs.push_back(e.idx);
    }
    for (const ChargeEntry &e : c->ruV) {
      vs.push_back(e.idx);
    }
  }
  for (std::vector<size_t> *v : {&hs, &vs}) {
    std::sort(v->begin(), v->end());
    v->erase(std::unique(v->begin(), v->end()), v->end());
  }
  double total = 0;
  for (size_t idx : hs) {
    total += gScore.w[edgeLayerOf(g, true, idx)] * edgeLoss(true, idx, ru.h[idx]);
  }
  for (size_t idx : vs) {
    total += gScore.w[edgeLayerOf(g, false, idx)] * edgeLoss(false, idx, ru.v[idx]);
  }
  return total;
}

// The exact inverse of undoCharge, replaying the same logged entries
// forward -- used both to redo a rejected reprocessing attempt's old
// charge and to restore a net to a best-known-round snapshot at the end
// of the negotiation loop.
inline void applyCharge(RealUsage &ru, RealViaUsage &rvu, const NetCharge &c) {
  for (const ChargeEntry &e : c.ruH) {
    ru.h[e.idx] += e.amount;
  }
  for (const ChargeEntry &e : c.ruV) {
    ru.v[e.idx] += e.amount;
  }
  for (size_t idx : c.rvuIdx) {
    rvu.usage[idx] += 1;
  }
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: LIFO-relaxable history cost on via sites,
// a direct port of kroute.cpp's own Prices::histH/streakH/histOpsH and
// updateHistory (kroute.cpp's own header has the full derivation) -- keyed
// by via-site index (viaIndex, one flat array) instead of separate H/V
// wire-edge arrays, since a via site is a single resource, not a
// direction-split pair. Reuses HistOp and kHistoryCap, already defined
// above for the 2D stage's own Prices/updateHistory, unchanged.
// ---------------------------------------------------------------------------
/// The via sites' history prices.
struct ViaPrices {
  std::vector<double> hist; ///< hist: the history term per via site
  std::vector<int> streak; ///< streak: over-capacity rounds in a row, per via site
  OpStacks histOps; ///< hist ops: the growth steps, to undo them
  /// pd35route: `alloc` false (layer assignment's NTHU mode, whose cost never
  /// reads via-site history) keeps it empty.
  explicit ViaPrices(const RoutingGrid &g, bool alloc = true)
      : hist(alloc ? viaCount(g) : 0, 1.0), streak(alloc ? viaCount(g) : 0, 0) {}
};
