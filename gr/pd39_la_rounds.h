// pd39_la_rounds.h -- layer assignment after round 0: the rip-up rounds and the 3D pattern passes; split out of pd39_core21.h in Part 298
// (2026-12-23), where it became one structure instead of functions passing its variables along. Included once, by pd39_core21.h, at the
// place the code used to stand; not a standalone header.

#pragma once

/// Congestion frames of the layered routes: all layers added up.
struct LayerFrames {
  const RoutingGrid &g;    ///< the grid
  const RealUsage &ru;     ///< the wire usage per layer (ru)
  const RealViaUsage &rvu; ///< the via usage (rvu)

  /// Writes one frame, when frames are on.
  void frame(const std::string &stage, const std::string &label) const {
    if (!gFrames.on) {
      return;
    }
    setLayerInfo();
    const size_t planeH = static_cast<size_t>(g.ny) * (g.nx - 1), planeV = static_cast<size_t>(g.ny - 1) * g.nx;
    gFrames.frame(g, stage, label, [&](size_t i) { return sumLayers(ru.h, i, planeH); },
                  [&](size_t i) { return sumLayers(g.hcap, i, planeH); }, [&](size_t i) { return sumLayers(ru.v, i, planeV); },
                  [&](size_t i) { return sumLayers(g.vcap, i, planeV); });
  }

  /// The sum of an array over the layers at index i of a plane.
  template <class Array> long long sumLayers(const Array &arr, size_t i, size_t plane) const {
    long long t = 0;
    for (int l = 0; l < g.nLayers; ++l) {
      t += arr[static_cast<size_t>(l) * plane + i];
    }
    return t;
  }

  /// Tier 2: sets the vias and the mean wire layer per GCell.
  void setLayerInfo() const {
    const size_t n = static_cast<size_t>(g.nx) * g.ny;
    std::vector<float> via(n, 0.0f), layer(n, -1.0f);
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        const size_t gi = static_cast<size_t>(y) * g.nx + x;
        long long vsum = 0;
        for (int l = 0; l + 1 < g.nLayers; ++l) {
          vsum += rvu.usage[viaIndex(g, x, y, l)];
        }
        via[gi] = static_cast<float>(vsum);
        layer[gi] = meanLayer(x, y);
      }
    }
    gFrames.setLayerInfo(g, via, layer);
  }

  /// The mean layer of the wire leaving GCell (x, y), from 1; -1 without wire.
  float meanLayer(int x, int y) const {
    double w = 0, wl = 0;
    for (int l = 0; l < g.nLayers; ++l) {
      double u = 0;
      if (x + 1 < g.nx) {
        u += ru.h[g.hIndex(x, y, l)];
      }
      if (y + 1 < g.ny) {
        u += ru.v[g.vIndex(x, y, l)];
      }
      w += u;
      wl += u * (l + 1);
    }
    return w > 0 ? static_cast<float>(wl / w) : -1.0f;
  }
};

/// The rounds after round 0: the 3D pattern passes at once when nothing overflows, else rip-up rounds first.
struct LayerRounds {
  LayerNegotiation &n;                       ///< the state round 0 left
  const LayerNegotiationSettings &set;       ///< the settings
  const bool trace;                          ///< whether to write the trace
  ViaNegotiationReport &rep;                 ///< the report (rep)
  const LayerFrames frames{n.g, n.ru, n.rvu}; ///< the congestion frames
  const bool keepBest = !gScore.on;          ///< whether to keep the round with the least overflow (the best)
  std::vector<NetCharge> bestCharges = {};   ///< the best round's charges
  std::vector<std::vector<Seg>> bestSegs = {}; ///< the best round's routes (segs)
  int sinceImprovement = 0;                  ///< rounds since the last improvement
  long long finalOverflow = rep.bestOverflow; ///< the last round's overflow
  int accepted = 0, rejected = 0;            ///< the round's reroutes accepted and rejected

  /// One net's reroute, with what it takes to undo it.
  struct Reroute {
    NetCharge oldCharge, newCharge; ///< its charge before (old) and after (new)
    std::vector<Seg> oldSegs;       ///< its old route
    long long before = 0;           ///< the overflow along its old route before
  };

  /// Runs the rounds and the 3D pattern passes.
  void run() {
    gFrames.prevSum.clear(); // the 3D view counts usage differently: this frame is a new baseline, not a change
    frames.frame("layer assignment", "every net on its layers (from here: all layers, via demand included)");
    if (rep.bestOverflow == 0) {
      rep.convergedToZero = true;
      runPattern3D();
      return;
    }
    if (keepBest) {
      bestCharges = n.charges;
      for (const RoutedNet &rn : n.nets) {
        bestSegs.push_back(rn.segs);
      }
    }
    growHistories(n.keepWireHist);
    for (int round = 1; round <= n.maxRounds; ++round) {
      if (runRound(round)) {
        break;
      }
    }
    finish();
  }

  /// The objective a state is judged by: the contest score when it is on, else the real wire overflow.
  double objective() const {
    return gScore.on ? routerScore(n.g, n.ru, n.nets)
                     : static_cast<double>(totalRealOverflow(n.g, n.ru, n.rvu, n.viaCap, /*includeVia=*/false));
  }

  /// Grows the history of overflowed via sites and, if asked, of overflowed wire edges.
  void growHistories(bool wire) {
    if (!n.nthu) {
      updateViaHistory(n.g, n.vp, n.rvu, n.viaCap, set.viaKnobs);
    }
    if (wire) {
      updateWireHistory(n.g, n.wireHist, n.ru, set.wireKnobs);
    }
  }

  /// Runs one round; true when the rounds end with it.
  bool runRound(int round) {
    accepted = rejected = 0;
    for (size_t i = 0; i < n.nets.size(); ++i) {
      if (n.usesTreeDP[i] && isOverflowed(i)) {
        rerouteNet(i);
      }
    }
    finalOverflow = totalRealOverflow(n.g, n.ru, n.rvu, n.viaCap, /*includeVia=*/false);
    rep.roundsRun = round + 1;
    if (trace) {
      std::cerr << "round " << round << ": overflow " << finalOverflow << " (accepted " << accepted << ", rejected " << rejected
                << ")" << (gScore.on ? ", score -" + std::to_string(gScore.roundGain) : std::string()) << "\n";
    }
    noteBest(round);
    growHistories(n.wireAware);
    if (finalOverflow == 0) {
      rep.convergedToZero = true;
      return true;
    }
    rep.stalled = accepted == 0 || sinceImprovement >= set.patience;
    return rep.stalled;
  }

  /// Whether net i needs a reroute. pd3route: under kNthu only real (scored) wire overflow earns one -- via-site capacity is not
  /// scored and not in the cost.
  bool isOverflowed(size_t i) const {
    return n.nthu ? netOverflowedWire(n.g, n.ru, n.charges[i]) : netOverflowedVia(n.g, n.ru, n.rvu, n.viaCap, n.charges[i]);
  }

  /// Places net i again at the current prices, and keeps that if it is no worse.
  void rerouteNet(size_t i) {
    Reroute t{n.charges[i], {}, n.nets[i].segs};
    // "Before" is measured over the old charge's own indices, while it
    // is still live -- kroute's own idiom (overflowOverUnion(g, usage,
    // oldCharges, oldCharges)), computed before anything is undone.
    // includeVia=false: judge this net's outcome by real (wire-only)
    // overflow, the metric gr_verify actually scores -- see
    // localOverflow's own comment for why via sites don't belong here.
    t.before = localOverflow(n.g, n.ru, n.rvu, n.viaCap, t.oldCharge, t.oldCharge, false);
    undoCharge(n.ru, n.rvu, t.oldCharge);
    if (!place(i, t.newCharge)) {
      // Defensive only -- this exact tree already succeeded in round 0
      // with the same viaCap, so feasibility cannot have changed;
      // restore the old charge and leave this net untouched.
      applyCharge(n.ru, n.rvu, t.oldCharge);
      return;
    }
    if (gScore.on ? improvesScore(t) : improvesOverflow(t)) {
      n.charges[i] = std::move(t.newCharge);
      ++accepted;
    } else {
      n.nets[i].segs = std::move(t.oldSegs);
      ++rejected;
    }
  }

  /// Places net i by the tree DP and charges it; false when the DP finds no assignment.
  bool place(size_t i, NetCharge &charge) {
    RoutedNet &rn = n.nets[i];
    std::vector<int> edgeLayer;
    int rootLayer = 0;
    LayerNegotiation::PinRange nodeStackRange, laPr;
    NetTree laTree;
    if (n.nthu) {
      n.buildTree(i, laTree, laPr); // the same tree round 0 built (usesTreeDP[i] says it built)
    }
    NetTree &tree = n.nthu ? laTree : n.trees[i];
    const LayerNegotiation::PinRange &pr = n.nthu ? laPr : n.pinRange[i];
    LayerBiasScope layerBias(rn.net);                   // Part 133
    TreeRowsScope treeRows(rn.net, tree, n.g.nLayers);  // Part 227
    if (!layerAssignDP({n.g, n.ru, n.rvu, n.viaCap, n.lp, rn.net->minWidth, tree, n.viaWeight,
                       &n.vp.hist, n.wireHistH, n.wireHistV, n.nthu, pr.empty() ? nullptr : &pr}, {edgeLayer, rootLayer, nodeStackRange})) {
      return false;
    }
    commitNetTree({n.g, n.ru, n.rvu}, rn.net->minWidth, tree, {edgeLayer, nodeStackRange}, rn, &charge);
    stitchPinAccessForNetChargingVias(n.g, n.rvu, rn, &charge);
    chargeViaDemand(n.g, n.ru, rn.segs, &charge);
    return true;
  }

  /// pd33route: whether the new placement lowers the score; the charge in force is then the new one, else the old one.
  bool improvesScore(const Reroute &t) {
    auto score = [&](const NetCharge &c) {
      return localScore(n.g, n.ru, t.oldCharge, t.newCharge) + gScore.unitVia * static_cast<double>(c.rvuIdx.size());
    };
    const double sNew = score(t.newCharge);
    undoCharge(n.ru, n.rvu, t.newCharge);
    applyCharge(n.ru, n.rvu, t.oldCharge);
    const double sOld = score(t.oldCharge);
    if (!(sNew < sOld - 1e-9)) {
      return false;
    }
    gScore.roundGain += sOld - sNew;
    undoCharge(n.ru, n.rvu, t.oldCharge);
    applyCharge(n.ru, n.rvu, t.newCharge);
    return true;
  }

  /// Whether the new placement leaves no more overflow; the charge in force is then the new one, else the old one.
  bool improvesOverflow(const Reroute &t) {
    if (localOverflow(n.g, n.ru, n.rvu, n.viaCap, t.oldCharge, t.newCharge, false) <= t.before) {
      return true;
    }
    undoCharge(n.ru, n.rvu, t.newCharge);
    applyCharge(n.ru, n.rvu, t.oldCharge);
    return false;
  }

  /// Notes whether the round improved, and keeps its routes if it is the best so far.
  void noteBest(int round) {
    if (gScore.on && gScore.roundGain > 1e-6) {
      sinceImprovement = -1; // reset below (the overflow branch may add 1)
    }
    gScore.roundGain = 0;
    if (finalOverflow >= rep.bestOverflow) {
      ++sinceImprovement;
      return;
    }
    rep.bestOverflow = finalOverflow;
    rep.bestRound = round;
    sinceImprovement = 0;
    for (size_t i = 0; keepBest && i < n.nets.size(); ++i) {
      if (n.usesTreeDP[i]) {
        bestCharges[i] = n.charges[i];
        bestSegs[i] = n.nets[i].segs;
      }
    }
  }

  /// Finishes: puts the best round back if the last was worse, then runs the 3D pattern passes.
  void finish() {
    const bool restore = rep.bestRound >= 0 && rep.bestOverflow < finalOverflow && keepBest;
    for (size_t i = 0; restore && i < n.nets.size(); ++i) {
      if (n.usesTreeDP[i]) {
        undoCharge(n.ru, n.rvu, n.charges[i]);
        applyCharge(n.ru, n.rvu, bestCharges[i]);
        n.nets[i].segs = bestSegs[i];
        n.charges[i] = bestCharges[i];
      }
    }
    if (gStages.on && rep.roundsRun > 1) {
      gStages.mark("layer assignment, rounds 1-" + std::to_string(rep.roundsRun - 1), &n.nets, -1, objective(),
                   rep.stalled ? "stopped: no improvement" : "round cap");
    }
    runPattern3D();
  }

  /// The 3D pattern passes, until one changes nothing.
  void runPattern3D() {
    if (!gScore.on && !gPattern3D.mode2008) {
      return;
    }
    Pattern3DMemo memo; // pd38route: PD38ROUTE_P3D_SKIP
    for (int pass = 0; pass < gPattern3D.passes; ++pass) {
      const Pattern3DStats st = pattern3DPass(n.g, n.ru, n.rvu, {n.nets, n.charges, n.usesTreeDP, n.order}, &memo);
      reportPass(pass, st);
      if (st.accepted == 0) {
        break;
      }
    }
  }

  /// Reports one 3D pattern pass.
  void reportPass(int pass, const Pattern3DStats &st) const {
    const std::string p = std::to_string(pass), took = std::to_string(st.accepted);
    if (gP3dSkip && settings::get("PD37ROUTE_BATCH_TRACE")) {
      std::cerr << "pattern 3D pass " << p << " trace: " << st.skipped << " nets skipped (nothing changed nearby)\n";
    }
    memTrace("a pattern 3D pass", &n.nets);
    if (gStages.on) {
      gStages.mark("3D pattern pass " + p, &n.nets, -1, objective(), took + " of " + std::to_string(st.nets) + " nets rerouted");
    }
    std::cerr << "pattern 3D pass " << p << ": " << took << " of " << st.nets << " nets rerouted, score -" << st.gain
              << ", real overflow " << totalRealOverflow(n.g, n.ru, n.rvu, n.viaCap, false) << "\n";
    if (gTimingTree.on()) { // Part 227: cumulative, layer assignment's included
      std::cerr << "pattern 3D pass " << p << ": path-aware timing rows on " << gTimingTree.used.load() << " trees so far, "
                << gTimingTree.fellBack.load() << " fallbacks\n";
    }
    frames.frame("3D pass", "pass " + p + ": " + took + " nets reshaped");
  }
};
