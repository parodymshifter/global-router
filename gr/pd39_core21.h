// pd39_core21.h -- part 21 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 18261-19068 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// negotiateViaAssignmentLambdaFrame3D: the body of the helper frame3D of negotiateViaAssignment.
template <class T0, class T1, class T2> auto negotiateViaAssignmentLambdaFrame3D(T0 &g, T1 &ru, T2 &rvu, const std::string &stage, const std::string &label) {
  if (!gFrames.on) {
    return;
  }
  const size_t planeH = static_cast<size_t>(g.ny) * (g.nx - 1), planeV = static_cast<size_t>(g.ny - 1) * g.nx;
  auto sumL = [&](const auto &arr, size_t i, size_t plane) {
    long long t = 0;
    for (int l = 0; l < g.nLayers; ++l) {
      t += arr[static_cast<size_t>(l) * plane + i];
    }
    return t;
  };
  { // tier 2: vias and the mean wire layer per GCell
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
        if (w > 0) {
          layer[gi] = static_cast<float>(wl / w);
        }
      }
    }
    gFrames.setLayerInfo(g, via, layer);
  }
  gFrames.frame(g, stage, label, [&](size_t i) { return sumL(ru.h, i, planeH); },
                [&](size_t i) { return sumL(g.hcap, i, planeH); }, [&](size_t i) { return sumL(ru.v, i, planeV); },
                [&](size_t i) { return sumL(g.vcap, i, planeV); });
}

// negotiateViaAssignment, part 9: the next statements of the test
template <class T0> void negotiateViaAssignmentPart9(T0 &frame3D) {
  gFrames.prevSum.clear(); // the 3D view counts usage differently: this frame is a new baseline, not a change
  frame3D("layer assignment", "every net on its layers (from here: all layers, via demand included)");
}

// negotiateViaAssignment, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void negotiateViaAssignmentPart10(T0 &nets, T1 &charges, T2 &keepBest, T3 &bestCharges, T4 &bestSegs) {
  if (keepBest) {
    bestCharges = charges;
    bestSegs.resize(nets.size());
    for (size_t i = 0; i < nets.size(); ++i) {
      bestSegs[i] = nets[i].segs;
    }
  }
}

// negotiateViaAssignmentLambdaRunPattern3D: the body of the helper runPattern3D of negotiateViaAssignment.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto negotiateViaAssignmentLambdaRunPattern3D(T0 &g, T1 &nets, T2 &ru, T3 &rvu, T4 &viaCap, T5 &charges, T6 &usesTreeDP, T7 &order, T8 &stageObjective, T9 &frame3D) {
  if (!gScore.on && !gPattern3D.mode2008) {
    return;
  }
  Pattern3DMemo memo; // pd38route: PD38ROUTE_P3D_SKIP
  for (int pass = 0; pass < gPattern3D.passes; ++pass) {
    Pattern3DStats st = pattern3DPass(g, ru, rvu, nets, charges, usesTreeDP, order, &memo);
    if (gP3dSkip && settings::get("PD37ROUTE_BATCH_TRACE")) {
      std::cerr << "pattern 3D pass " << pass << " trace: " << st.skipped << " nets skipped (nothing changed nearby)\n";
    }
    memTrace("a pattern 3D pass", &nets);
    if (gStages.on) {
      gStages.mark("3D pattern pass " + std::to_string(pass), &nets, -1, stageObjective(),
                   std::to_string(st.accepted) + " of " + std::to_string(st.nets) + " nets rerouted");
    }
    std::cerr << "pattern 3D pass " << pass << ": " << st.accepted << " of " << st.nets << " nets rerouted, score -"
              << st.gain << ", real overflow " << totalRealOverflow(g, ru, rvu, viaCap, false) << "\n";
    if (gTimingTree.on()) { // Part 227: cumulative, layer assignment's included
      std::cerr << "pattern 3D pass " << pass << ": path-aware timing rows on " << gTimingTree.used.load()
                << " trees so far, " << gTimingTree.fellBack.load() << " fallbacks\n";
    }
    frame3D("3D pass", "pass " + std::to_string(pass) + ": " + std::to_string(st.accepted) + " nets reshaped");
    if (st.accepted == 0) {
      break;
    }
  }
}

// negotiateViaAssignment, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void negotiateViaAssignmentPart11(T0 &g, T1 &viaKnobs, T2 &wireKnobs, T3 &nthu, T4 &ru, T5 &rvu, T6 &viaCap, T7 &vp, T8 &keepWireHist, T9 &wireHist) {
  if (!nthu) {
    updateViaHistory(g, vp, rvu, viaCap, viaKnobs.step, viaKnobs.mode, viaKnobs.factor,
                     viaKnobs.streakThreshold, viaKnobs.scaleByOverflow, viaKnobs.relaxEnabled,
                     viaKnobs.ratioExponent, viaKnobs.exponentEscalation);
  }
  if (keepWireHist) {
    updateWireHistory(g, wireHist, ru, wireKnobs.step, wireKnobs.mode, wireKnobs.factor,
                      wireKnobs.streakThreshold, wireKnobs.scaleByOverflow, wireKnobs.relaxEnabled,
                      wireKnobs.ratioExponent, wireKnobs.exponentEscalation);
  }
}

// negotiateViaAssignmentPart12Case, part 1: pd3route: under kNthu only real (scored) wire overflow earns a
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void negotiateViaAssignmentPart12CasePart1(T0 &g, T1 &nets, T2 &viaWeight, T3 &nthu, T4 &pinRange, T5 &lp, T6 &ru, T7 &rvu, T8 &viaCap, T9 &vp, T10 &wireHistH, T11 &wireHistV, T12 &charges, T13 &trees, T14 &usesTreeDP, T15 &buildLaTree, T16 &accepted, T17 &rejected) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!usesTreeDP[i]) {
      continue;
    }
    // pd3route: under kNthu only real (scored) wire overflow earns a
    // reroute -- via-site capacity is not scored and not in the cost.
    if (nthu ? !netOverflowedWire(g, ru, charges[i]) : !netOverflowedVia(g, ru, rvu, viaCap, charges[i])) {
      continue;
    }

    NetCharge oldCharge = charges[i];
    std::vector<Seg> oldSegs = nets[i].segs;
    // "Before" is measured over the old charge's own indices, while it
    // is still live -- kroute's own idiom (overflowOverUnion(g, usage,
    // oldCharges, oldCharges)), computed before anything is undone.
    // includeVia=false: judge this net's outcome by real (wire-only)
    // overflow, the metric gr_verify actually scores -- see
    // localOverflow's own comment for why via sites don't belong here.
    long long localBefore = localOverflow(g, ru, rvu, viaCap, oldCharge, oldCharge, false);

    undoCharge(ru, rvu, oldCharge);
    std::vector<int> edgeLayer;
    int rootLayer = 0;
    std::vector<std::pair<int, int>> nodeStackRange;
    NetCharge newCharge;
    NetTree laTree;
    std::vector<std::pair<int, int>> laPr;
    if (nthu) {
      buildLaTree(i, laTree, laPr); // the same tree round 0 built (usesTreeDP[i] says it built)
    }
    NetTree &tree = nthu ? laTree : trees[i];
    const std::vector<std::pair<int, int>> &pr0 = nthu ? laPr : pinRange[i];
    LayerBiasScope layerBias(nets[i].net); // Part 133
    TreeRowsScope treeRows(nets[i].net, tree, g.nLayers); // Part 227
    bool ok = layerAssignDP(g, ru, rvu, viaCap, lp, nets[i].net->minWidth, tree, edgeLayer,
                            rootLayer, nodeStackRange, viaWeight, &vp.hist, wireHistH, wireHistV,
                            nthu, pr0.empty() ? nullptr : &pr0);
    if (ok) {
      commitNetTree(g, ru, rvu, nets[i].net->minWidth, tree, edgeLayer, nodeStackRange,
                    nets[i], &newCharge);
      stitchPinAccessForNetChargingVias(g, rvu, nets[i], &newCharge);
      chargeViaDemand(g, ru, nets[i].segs, &newCharge);
    } else {
      // Defensive only -- this exact tree already succeeded in round 0
      // with the same viaCap, so feasibility cannot have changed;
      // restore the old charge and leave this net untouched.
      applyCharge(ru, rvu, oldCharge);
      continue;
    }

    if (gScore.on) {
      // pd33route: keep the new assignment only if it lowers the score.
      double sNew = localScore(g, ru, oldCharge, newCharge) +
                    gScore.unitVia * static_cast<double>(newCharge.rvuIdx.size());
      undoCharge(ru, rvu, newCharge);
      applyCharge(ru, rvu, oldCharge);
      double sOld = localScore(g, ru, oldCharge, newCharge) +
                    gScore.unitVia * static_cast<double>(oldCharge.rvuIdx.size());
      if (sNew < sOld - 1e-9) {
        gScore.roundGain += sOld - sNew;
        undoCharge(ru, rvu, oldCharge);
        applyCharge(ru, rvu, newCharge);
        charges[i] = std::move(newCharge);
        ++accepted;
      } else {
        nets[i].segs = std::move(oldSegs);
        ++rejected;
      }
      continue;
    }
    long long localAfter = localOverflow(g, ru, rvu, viaCap, oldCharge, newCharge, false);
    if (localAfter > localBefore) {
      undoCharge(ru, rvu, newCharge);
      applyCharge(ru, rvu, oldCharge);
      nets[i].segs = std::move(oldSegs);
      ++rejected;
    } else {
      charges[i] = std::move(newCharge);
      ++accepted;
    }
  }
}

// negotiateViaAssignmentPart12Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void negotiateViaAssignmentPart12CasePart2(T0 &g, T1 &rep, T2 &ru, T3 &rvu, T4 &viaCap, T5 &trace, T6 &finalOverflow, T7 &round, T8 &accepted, T9 &rejected) {
  finalOverflow = totalRealOverflow(g, ru, rvu, viaCap, /*includeVia=*/false);
  rep.roundsRun = round + 1;
  if (trace) {
    std::cerr << "round " << round << ": overflow " << finalOverflow << " (accepted "
              << accepted << ", rejected " << rejected << ")"
              << (gScore.on ? ", score -" + std::to_string(gScore.roundGain) : std::string()) << "\n";
  }
}

// negotiateViaAssignmentPart12Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20> void negotiateViaAssignmentPart12CasePart3(T0 &g, T1 &nets, T2 &viaKnobs, T3 &wireKnobs, T4 &rep, T5 &nthu, T6 &ru, T7 &rvu, T8 &viaCap, T9 &vp, T10 &wireAware, T11 &wireHist, T12 &charges, T13 &usesTreeDP, T14 &keepBest, T15 &bestCharges, T16 &bestSegs, T17 &sinceImprovement, T18 &finalOverflow, T19 &round, T20 &scoreProgress) {
  gScore.roundGain = 0;
  if (scoreProgress) {
    sinceImprovement = -1; // reset below (the overflow branch may add 1)
  }
  if (finalOverflow < rep.bestOverflow) {
    rep.bestOverflow = finalOverflow;
    rep.bestRound = round;
    sinceImprovement = 0;
    if (keepBest) {
      for (size_t i = 0; i < nets.size(); ++i) {
        if (usesTreeDP[i]) {
          bestCharges[i] = charges[i];
          bestSegs[i] = nets[i].segs;
        }
      }
    }
  } else {
    ++sinceImprovement;
  }
  if (!nthu) {
    updateViaHistory(g, vp, rvu, viaCap, viaKnobs.step, viaKnobs.mode, viaKnobs.factor,
                     viaKnobs.streakThreshold, viaKnobs.scaleByOverflow, viaKnobs.relaxEnabled,
                     viaKnobs.ratioExponent, viaKnobs.exponentEscalation);
  }
  if (wireAware) {
    updateWireHistory(g, wireHist, ru, wireKnobs.step, wireKnobs.mode, wireKnobs.factor,
                      wireKnobs.streakThreshold, wireKnobs.scaleByOverflow,
                      wireKnobs.relaxEnabled, wireKnobs.ratioExponent,
                      wireKnobs.exponentEscalation);
  }
}

// negotiateViaAssignmentPart12Case: the body of a loop of negotiateViaAssignmentPart12.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28> bool negotiateViaAssignmentPart12Case(T0 &g, T1 &nets, T2 &patience, T3 &viaWeight, T4 &viaKnobs, T5 &wireKnobs, T6 &rep, T7 &nthu, T8 &pinRange, T9 &lp, T10 &ru, T11 &rvu, T12 &viaCap, T13 &vp, T14 &trace, T15 &wireAware, T16 &wireHist, T17 &wireHistH, T18 &wireHistV, T19 &charges, T20 &trees, T21 &usesTreeDP, T22 &buildLaTree, T23 &keepBest, T24 &bestCharges, T25 &bestSegs, T26 &sinceImprovement, T27 &finalOverflow, T28 &round) {
  int accepted = 0, rejected = 0;
  negotiateViaAssignmentPart12CasePart1(g, nets, viaWeight, nthu, pinRange, lp, ru, rvu, viaCap, vp, wireHistH, wireHistV, charges, trees, usesTreeDP, buildLaTree, accepted, rejected);
  negotiateViaAssignmentPart12CasePart2(g, rep, ru, rvu, viaCap, trace, finalOverflow, round, accepted, rejected);
  const bool scoreProgress = gScore.on && gScore.roundGain > 1e-6;
  negotiateViaAssignmentPart12CasePart3(g, nets, viaKnobs, wireKnobs, rep, nthu, ru, rvu, viaCap, vp, wireAware, wireHist, charges, usesTreeDP, keepBest, bestCharges, bestSegs, sinceImprovement, finalOverflow, round, scoreProgress);
  if (finalOverflow == 0) {
    rep.convergedToZero = true;
    return true;
  }
  if (accepted == 0) {
    rep.stalled = true;
    return true;
  }
  if (sinceImprovement >= patience) {
    rep.stalled = true;
    return true;
  }
  return false;
}

// negotiateViaAssignment, part 12: pd3route: under kNthu only real (scored) wire overflow earns a
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28> void negotiateViaAssignmentPart12(T0 &g, T1 &nets, T2 &maxRounds, T3 &patience, T4 &viaWeight, T5 &viaKnobs, T6 &wireKnobs, T7 &rep, T8 &nthu, T9 &pinRange, T10 &lp, T11 &ru, T12 &rvu, T13 &viaCap, T14 &vp, T15 &trace, T16 &wireAware, T17 &wireHist, T18 &wireHistH, T19 &wireHistV, T20 &charges, T21 &trees, T22 &usesTreeDP, T23 &buildLaTree, T24 &keepBest, T25 &bestCharges, T26 &bestSegs, T27 &sinceImprovement, T28 &finalOverflow) {
  for (int round = 1; round <= maxRounds; ++round) {
    if (negotiateViaAssignmentPart12Case(g, nets, patience, viaWeight, viaKnobs, wireKnobs, rep, nthu, pinRange, lp, ru, rvu, viaCap, vp, trace, wireAware, wireHist, wireHistH, wireHistV, charges, trees, usesTreeDP, buildLaTree, keepBest, bestCharges, bestSegs, sinceImprovement, finalOverflow, round)) {
      break;
    }
  }
}

// negotiateViaAssignment, part 13: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void negotiateViaAssignmentPart13(T0 &nets, T1 &rep, T2 &ru, T3 &rvu, T4 &charges, T5 &usesTreeDP, T6 &stageObjective, T7 &keepBest, T8 &bestCharges, T9 &bestSegs, T10 &runPattern3D, T11 &finalOverflow) {
  if (rep.bestRound >= 0 && rep.bestOverflow < finalOverflow && keepBest) {
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!usesTreeDP[i]) {
        continue;
      }
      undoCharge(ru, rvu, charges[i]);
      applyCharge(ru, rvu, bestCharges[i]);
      nets[i].segs = bestSegs[i];
      charges[i] = bestCharges[i];
    }
  }

  if (gStages.on && rep.roundsRun > 1) {
    gStages.mark("layer assignment, rounds 1-" + std::to_string(rep.roundsRun - 1), &nets, -1, stageObjective(),
                 rep.stalled ? "stopped: no improvement" : "round cap");
  }
  runPattern3D();
}

/// Frees net i's packed or plain 2D route (its own entry, so safe on any thread).
static void negotiateViaAssignmentFreeSegs2D(bool pack16, std::vector<std::vector<NegotiateViaAssignmentSeg16>> &segs2D16,
                                             std::vector<std::vector<Seg>> &segs2D, size_t i) {
  if (pack16) {
    std::vector<NegotiateViaAssignmentSeg16>().swap(segs2D16[i]);
  } else {
    std::vector<Seg>().swap(segs2D[i]);
  }
}

/// Part 213: counts a failed layer assignment (the tree build, or the DP on a built tree) and keeps the first few net names.
static void negotiateViaAssignmentNoteFailure(bool built, const RoutedNet &rn, std::atomic<long long> &laFailDp,
                                              std::atomic<long long> &laFailTree, std::mutex &laFailMu,
                                              std::vector<std::string> &laFailNames) {
  (built ? laFailDp : laFailTree).fetch_add(1, std::memory_order_relaxed);
  std::lock_guard<std::mutex> lk(laFailMu);
  if (laFailNames.size() < 8) {
    laFailNames.push_back(rn.net->name + (built ? " (dp)" : " (tree)"));
  }
}

/// The 2D segments of net i: as stored, or unpacked from the 16-bit form into a per-thread buffer (valid until the thread's next call).
static const std::vector<Seg> &negotiateViaAssignmentSegs2DOf(bool pack16, const std::vector<std::vector<Seg>> &segs2D,
                                                              const std::vector<std::vector<NegotiateViaAssignmentSeg16>> &segs2D16,
                                                              size_t i) {
  if (!pack16) {
    return segs2D[i];
  }
  static thread_local std::vector<Seg> unpacked; // pd37route: one per thread
  unpacked.clear();
  for (const NegotiateViaAssignmentSeg16 &q : segs2D16[i]) {
    unpacked.push_back({q.x1, q.y1, q.l1, q.x2, q.y2, q.l2});
  }
  return unpacked;
}

/// The objective the via negotiation judges a state by: the contest score when it is on, else the real wire overflow.
static double negotiateViaAssignmentObjective(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                                              const std::vector<int> &viaCap, const std::vector<RoutedNet> &nets) {
  return gScore.on ? routerScore(g, ru, nets)
                   : static_cast<double>(totalRealOverflow(g, ru, rvu, viaCap, /*includeVia=*/false));
}

ViaNegotiationReport negotiateViaAssignment(const RoutingGrid &g, std::vector<RoutedNet> &nets,
                                             int maxRounds = 60, int patience = 20,
                                             double viaWeight = 1.0,
                                             HistKnobs viaKnobs = HistKnobs(),
                                             HistKnobs wireKnobs = HistKnobs(),
                                             LaMode laMode = LaMode::kInherited, bool laPins = false) {
  const bool laTrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  auto laT = std::chrono::steady_clock::now();
  auto laLap = [&](const char *what) { return negotiateViaAssignmentLambdaLaLap(laTrace, laT, what); };
  negotiateViaAssignmentPart1(laTrace, laT);
  ViaNegotiationReport rep;
  const bool nthu = laMode == LaMode::kNthu;
  std::vector<std::vector<std::pair<int, int>>> pinRange(laMode == LaMode::kNthu ? 0 : nets.size());
  RealLayerPlan lp(g);
  RealUsage ru(g);
  RealViaUsage rvu(g);
  std::vector<int> viaCap = viaCapacityPerLayerPair(g);
  ViaPrices vp(g, !nthu);
  bool trace = settings::get("NV2ROUTE_TRACE") != nullptr;
  bool viaAware = true;
  negotiateViaAssignmentPart2(viaAware);
  bool wireAware = true;
  negotiateViaAssignmentPart3(wireAware);
  const bool keepWireHist = wireAware && maxRounds > 0;
  WirePrices wireHist(g, keepWireHist);
  const std::vector<double> *wireHistH = keepWireHist ? &wireHist.histH : nullptr;
  const std::vector<double> *wireHistV = keepWireHist ? &wireHist.histV : nullptr;
  std::vector<NetCharge> charges(nets.size());
  std::vector<NetTree> trees(nthu ? 0 : nets.size());
  const bool pack16 = g.nx <= 32767 && g.ny <= 32767 && g.nLayers <= 127;
  std::vector<std::vector<NegotiateViaAssignmentSeg16>> segs2D16(nthu && pack16 ? nets.size() : 0);
  std::vector<std::vector<Seg>> segs2D(nthu && !pack16 ? nets.size() : 0);
  auto keepSegs2D = [&](size_t i) { return negotiateViaAssignmentLambdaKeepSegs2D(nets, pack16, segs2D16, segs2D, i); };
  auto segs2DOf = [&](size_t i) -> const std::vector<Seg> & {
    return negotiateViaAssignmentSegs2DOf(pack16, segs2D, segs2D16, i);
  };
  std::vector<char> usesTreeDP(nets.size(), 0);
  std::atomic<long long> laFailTree{0}, laFailDp{0}; // Part 213
  std::mutex laFailMu;
  std::vector<std::string> laFailNames;
  auto buildLaTree = [&](size_t i, NetTree &t, std::vector<std::pair<int, int>> &pr) -> bool { return negotiateViaAssignmentLambdaBuildLaTree(nets, laPins, segs2DOf, i, t, pr); };
  std::vector<size_t> order(nets.size());
  negotiateViaAssignmentPart4(nets, nthu, viaAware, keepSegs2D, order);
  std::vector<std::array<float, 3>> laPhase(laTrace ? nets.size() : 0);
  auto assignRound0 = [&](size_t i) { return negotiateViaAssignmentLambdaAssignRound0(g, nets, maxRounds, viaWeight, laTrace, nthu, pinRange, lp, ru, rvu, viaCap, vp, viaAware, wireHistH, wireHistV, charges, trees, pack16, segs2D16, segs2D, usesTreeDP, laFailTree, laFailDp, laFailMu, laFailNames, buildLaTree, laPhase, i); };
  laLap("setup (trees, order, tables)");
  const std::string round0Work = runLayerRound0(g, nets, order, assignRound0);
  laLap("round 0 (graph build and run)");
  negotiateViaAssignmentPart6(nets, laTrace, usesTreeDP, laFailTree, laFailDp, laFailNames, laPhase);
  if (!viaAware) {
    rep.roundsRun = 1;
    return rep;
  }
  negotiateViaAssignmentPart7(g, nets, rep, ru, rvu, viaCap, trace);
  auto stageObjective = [&]() { return negotiateViaAssignmentObjective(g, ru, rvu, viaCap, nets); };
  negotiateViaAssignmentPart8(nets, laTrace, laLap, round0Work, stageObjective);
  auto frame3D = [&](const std::string &stage, const std::string &label) { return negotiateViaAssignmentLambdaFrame3D(g, ru, rvu, stage, label); };
  negotiateViaAssignmentPart9(frame3D);
  const bool keepBest = !gScore.on;
  std::vector<NetCharge> bestCharges;
  std::vector<std::vector<Seg>> bestSegs;
  negotiateViaAssignmentPart10(nets, charges, keepBest, bestCharges, bestSegs);
  auto runPattern3D = [&]() { return negotiateViaAssignmentLambdaRunPattern3D(g, nets, ru, rvu, viaCap, charges, usesTreeDP, order, stageObjective, frame3D); };
  if (rep.bestOverflow == 0) {
    rep.convergedToZero = true;
    runPattern3D();
    return rep;
  }
  negotiateViaAssignmentPart11(g, viaKnobs, wireKnobs, nthu, ru, rvu, viaCap, vp, keepWireHist, wireHist);
  int sinceImprovement = 0;
  long long finalOverflow = rep.bestOverflow;
  negotiateViaAssignmentPart12(g, nets, maxRounds, patience, viaWeight, viaKnobs, wireKnobs, rep, nthu, pinRange, lp, ru, rvu, viaCap, vp, trace, wireAware, wireHist, wireHistH, wireHistV, charges, trees, usesTreeDP, buildLaTree, keepBest, bestCharges, bestSegs, sinceImprovement, finalOverflow);
  negotiateViaAssignmentPart13(nets, rep, ru, rvu, charges, usesTreeDP, stageObjective, keepBest, bestCharges, bestSegs, runPattern3D, finalOverflow);
  return rep;
}

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------

// pd33route: the .gr text written to any stream (the 2024 path converts it
// from memory); writeSolution(path, ...) is unchanged.
void writeSolutionTo(std::ostream &out, const RoutingGrid &g, const std::vector<RoutedNet> &nets) {
  auto realX = [&](int x) { return g.llx + static_cast<long long>(x) * g.tileW; };
  auto realY = [&](int y) { return g.lly + static_cast<long long>(y) * g.tileH; };
  for (const RoutedNet &rn : nets) {
    out << rn.net->name << " " << rn.net->id << "\n";
    for (const Seg &s : rn.segs) {
      out << "(" << realX(s.x1) << "," << realY(s.y1) << "," << (s.l1 + 1) << ")-("
          << realX(s.x2) << "," << realY(s.y2) << "," << (s.l2 + 1) << ")\n";
    }
    out << "!\n";
  }
}

void writeSolution(const std::string &path, const RoutingGrid &g,
                    const std::vector<RoutedNet> &nets) {
  std::ofstream out(path);
  if (!out) {
    fail("cannot write " + path);
  }
  writeSolutionTo(out, g, nets);
}

// pd33route: the ISPD 2024 input, kept beside the Design for the mechanisms
// that need what the Design cannot hold. Null on the 2008 path.
struct G24Input {
  g24::Resources res;
  // In memory (self tests), or -- pd35route, Part 111 -- empty, with the
  // netlist streamed from netPath: once into the Design, once more when the
  // solution is written. `align` re-applies the access-point choice then.
  std::vector<g24::Net> nets;
  std::string netPath;
  bool align = false;
  size_t nNets = 0;
};
const G24Input *g24Input = nullptr;

// pd35route (memory, Part 111): reads the resources, then streams the
// netlist into `d` (its grid already built) one net at a time -- no names
// and no spare access points are kept; each net's chosen access points
// (the first, or InstantGR's rule when `align`) become its Design pins.
void readG24Streaming(const std::string &capPath, const std::string &netPath, bool align, G24Input &in,
                      Design &d) {
  // pd37route (Part 117): FastText readers -- the same values as the
  // iostream ones (self-test testFastReadersMatchIostream).
  g24::FastText cf, nf;
  if (!cf.open(capPath)) {
    fail("cannot open " + capPath);
  }
  if (!nf.open(netPath)) {
    fail("cannot open " + netPath);
  }
  std::string err;
  if (!g24::readResourcesFast(cf, in.res, err)) {
    fail("ISPD 2024 input: " + err);
  }
  in.netPath = netPath;
  in.align = align;
  d = g24::designGrid(in.res);
  g24::FastNetStream ns(nf);
  g24::Net n;
  size_t i = 0;
  // Part 216 (2026-11-24): a net whose access points break the rules is noted and reading goes on, so every such net
  // is reported; a grammar error in the file stops reading there (reported after them)
  std::vector<std::string> noted;
  size_t nNoted = 0;
  auto all = [&](const std::string &last) {
    std::string msg;
    for (const std::string &m : noted) {
      msg += (msg.empty() ? "" : "\n") + m;
    }
    if (nNoted > noted.size()) {
      msg += "\n... and " + std::to_string(nNoted - noted.size()) + " more nets with access-point problems (not listed)";
    }
    return msg + (last.empty() ? "" : (msg.empty() ? "" : "\n") + last);
  };
  while (ns.next(n, err)) {
    if (!g24::checkAccessPointsNet(in.res, n, err)) {
      if (noted.size() < gr_io::kMaxNoted) {
        noted.push_back("ISPD 2024 input: " + err);
      }
      ++nNoted;
      err.clear();
      continue;
    }
    if (align) {
      g24::chooseAccessPointsNet(n);
    }
    if (gTiming.on) { // Part 133: the net's lowest pin slack
      float lo = std::numeric_limits<float>::quiet_NaN();
      for (float v : n.timing) {
        if (v == v && !(lo <= v)) {
          lo = v;
        }
      }
      gTiming.slack.push_back(lo);
    }
    g24::appendDesignNet(d, n, i++, /*keepName=*/false);
    if (gTiming.on) { // Part 205: what the benefit weight needs (8 bytes a net)
      const std::vector<Pin> &ps = d.nets.back().pins;
      int bx0 = 0, bx1 = 0, by0 = 0, by1 = 0;
      for (size_t q = 0; q < ps.size(); ++q) {
        bx0 = q ? std::min(bx0, ps[q].x) : ps[q].x;
        bx1 = q ? std::max(bx1, ps[q].x) : ps[q].x;
        by0 = q ? std::min(by0, ps[q].y) : ps[q].y;
        by1 = q ? std::max(by1, ps[q].y) : ps[q].y;
      }
      gTiming.hpwl.push_back(static_cast<float>((bx1 - bx0) + (by1 - by0)));
      gTiming.sinks.push_back(static_cast<float>(ps.empty() ? 0 : ps.size() - 1));
    }
  }
  if (!err.empty()) {
    fail(all("ISPD 2024 input: " + err + (nNoted ? " (reading stopped here: the rest of the file was not checked)" : "")));
  }
  if (nNoted) {
    fail(all(""));
  }
  d.nets.shrink_to_fit();
  in.nNets = i;
}

// pd34route: the score-aware 2D cost's per-edge data from the 2024 input.
void buildScore2D(const g24::Resources &res, const RoutingGrid &g) {
  Score2D &s = gScore2D;
  s.wlH.assign(h2dCount(g), 0.0);
  s.wlV.assign(v2dCount(g), 0.0);
  s.capH.assign(h2dCount(g), 0.0);
  s.capV.assign(v2dCount(g), 0.0);
  s.nH.assign(h2dCount(g), 0);
  s.nV.assign(v2dCount(g), 0);
  double wsum = 0;
  int wn = 0;
  for (int z = 1; z < res.nLayers; ++z) {
    wsum += res.overflowCost[z];
    ++wn;
  }
  s.w = wn > 0 ? wsum / wn : 5.0;
  s.minWl = std::numeric_limits<double>::max();
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      size_t e = g.hIndex(x, y, 0);
      s.wlH[e] = res.unitLength * static_cast<double>(res.xPitch[x]);
      s.minWl = std::min(s.minWl, s.wlH[e]);
      for (int z = 1; z < res.nLayers; ++z) {
        if (res.layers[z].dir == 0 && res.capacity(z, x, y) > 0.001) {
          s.capH[e] += res.capacity(z, x, y);
          ++s.nH[e];
        }
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      size_t e = g.vIndex(x, y, 0);
      s.wlV[e] = res.unitLength * static_cast<double>(res.yPitch[y]);
      s.minWl = std::min(s.minWl, s.wlV[e]);
      for (int z = 1; z < res.nLayers; ++z) {
        if (res.layers[z].dir == 1 && res.capacity(z, x, y) > 0.001) {
          s.capV[e] += res.capacity(z, x, y);
          ++s.nV[e];
        }
      }
    }
  }
  if (!(s.minWl > 0) || s.minWl == std::numeric_limits<double>::max()) {
    s.minWl = 1e-9; // a zero pitch: keep A* admissible (degrades to Dijkstra)
  }
}

// The routed nets as an ISPD 2024 solution file.
// pd35route (Part 111): written directly, net by net, from each routed
// net's segments (tile coordinates) -- no text round trip -- with the
// netlist streamed again from in.netPath when it is not in memory. The same
// segments, in the same order, as the old text path (g24::convertSolution).
// writeG24Solution, part 1: the next statements of the test
template <class T0> void writeG24SolutionPart1(T0 &g) {
  (void)g;
}

// writeG24Solution, part 2: the next statements of the test
template <class T0, class T1, class T2> void writeG24SolutionPart2(T0 &nets, T1 &n, T2 &routedOf) {
  for (size_t k = 0; k < nets.size(); ++k) {
    long long id = nets[k].net->id;
    if (id < 0 || static_cast<size_t>(id) >= n || routedOf[static_cast<size_t>(id)] >= 0) {
      fail("solution writer: a routed net's id is out of range or repeated");
    }
    routedOf[static_cast<size_t>(id)] = static_cast<int>(k);
  }
}

// writeG24Solution, part 3: the next statements of the test
template <class T0, class T1> void writeG24SolutionPart3(T0 &path, T1 &out) {
  if (!out) {
    fail("cannot write " + path);
  }
}

// writeG24Solution, part 4: the next statements of the test
template <class T0, class T1, class T2> void writeG24SolutionPart4(T0 &in, T1 &nf, T2 &ns) {
  if (in.nets.empty()) {
    if (!nf.open(in.netPath)) {
      fail("cannot open " + in.netPath);
    }
    ns = std::make_unique<g24::FastNetStream>(nf);
  }
}

// writeG24SolutionEarly: the early branch of writeG24Solution, which ends its run.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> g24::SolutionReport writeG24SolutionEarly(T0 &in, T1 &nets, T2 &n, T3 &routedOf, T4 &out, T5 &rep, T6 &ns, T7 &err) {
  // pd37route: chunks of nets read in order; access-point choice and the
  // text of each contiguous slice on the pool; slices written in order --
  // the same text. Report counters are sums.
  const size_t kChunkNets = 65536;
  std::vector<g24::Net> chunk;
  for (size_t base = 0; base < n; base += kChunkNets) {
    const size_t m = std::min(kChunkNets, n - base);
    if (ns) {
      chunk.resize(m);
      for (size_t j = 0; j < m; ++j) {
        if (!ns->next(chunk[j], err)) {
          fail("solution writer: the netlist ended early" + (err.empty() ? std::string() : ": " + err));
        }
      }
    }
    const size_t slices = std::min<size_t>(static_cast<size_t>(gThreads) * 4, m);
    std::vector<std::string> text(slices);
    std::vector<g24::SolutionReport> reps(slices);
    workerPool().run(slices, [&](size_t c) {
      size_t b0 = c * m / slices, b1 = (c + 1) * m / slices;
      std::string &o = text[c];
      std::vector<g24::Seg> sg;
      for (size_t j = b0; j < b1; ++j) {
        size_t i = base + j;
        const g24::Net *net;
        if (ns) {
          if (in.align) {
            g24::chooseAccessPointsNet(chunk[j]);
          }
          net = &chunk[j];
        } else {
          net = &in.nets[i];
        }
        sg.clear();
        if (routedOf[i] >= 0) {
          for (const Seg &q : nets[static_cast<size_t>(routedOf[i])].segs) {
            sg.push_back({std::min(q.x1, q.x2), std::min(q.y1, q.y2), std::min(q.l1, q.l2), std::max(q.x1, q.x2),
                          std::max(q.y1, q.y2), std::max(q.l1, q.l2)});
          }
        }
        g24::emitNetSolutionFast(in.res, *net, sg, o, reps[c]);
      }
    });
    for (size_t c = 0; c < slices; ++c) {
      out << text[c];
      rep.nets += reps[c].nets;
      rep.wires += reps[c].wires;
      rep.vias += reps[c].vias;
      rep.droppedZero += reps[c].droppedZero;
      rep.pinFixes += reps[c].pinFixes;
      rep.unroutedNets += reps[c].unroutedNets;
    }
  }
  out.flush();
  if (!out) {
    fail("solution writer: write failed (disk full?)");
  }
  return rep;
}

// writeG24Solution, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void writeG24SolutionPart5(T0 &in, T1 &nets, T2 &n, T3 &routedOf, T4 &out, T5 &rep, T6 &ns, T7 &streamed, T8 &err, T9 &segs) {
  for (size_t i = 0; i < n; ++i) {
    const g24::Net *net;
    if (ns) {
      if (!ns->next(streamed, err)) {
        fail("solution writer: the netlist ended early" + (err.empty() ? std::string() : ": " + err));
      }
      if (in.align) {
        g24::chooseAccessPointsNet(streamed);
      }
      net = &streamed;
    } else {
      net = &in.nets[i];
    }
    segs.clear();
    if (routedOf[i] >= 0) {
      for (const Seg &s : nets[static_cast<size_t>(routedOf[i])].segs) {
        segs.push_back({std::min(s.x1, s.x2), std::min(s.y1, s.y2), std::min(s.l1, s.l2), std::max(s.x1, s.x2),
                        std::max(s.y1, s.y2), std::max(s.l1, s.l2)});
      }
    }
    g24::emitNetSolution(in.res, *net, segs, out, rep);
  }
  out.flush();
  if (!out) {
    fail("solution writer: write failed (disk full?)");
  }
}

g24::SolutionReport writeG24Solution(const std::string &path, const G24Input &in, const RoutingGrid &g,
                                     const std::vector<RoutedNet> &nets) {
  writeG24SolutionPart1(g);
  const size_t n = in.nets.empty() ? in.nNets : in.nets.size();
  std::vector<int> routedOf(n, -1);
  writeG24SolutionPart2(nets, n, routedOf);
  std::ofstream out(path);
  writeG24SolutionPart3(path, out);
  g24::SolutionReport rep;
  g24::FastText nf; // pd37route: the fast reader (Part 117)
  std::unique_ptr<g24::FastNetStream> ns;
  writeG24SolutionPart4(in, nf, ns);
  g24::Net streamed;
  std::string err;
  std::vector<g24::Seg> segs;
  if (gThreads > 1) {
    return writeG24SolutionEarly(in, nets, n, routedOf, out, rep, ns, err);
  }
  writeG24SolutionPart5(in, nets, n, routedOf, out, rep, ns, streamed, err, segs);
  return rep;
}

// Part 213: split a net's 2D wire segments where an H and a V segment cross inside both (an "X"). buildNetTree joins
// legs only at their endpoints (and at nodes lying on a leg), so such a crossing reads as two pieces, the tree build
// fails, and the net takes layer assignment's greedy per-segment path, never revisited. Our router never writes an X;
// NTHU-Route 2.0 does (newblue3: 1679 nets, and 1324 units of real overflow on edges with room on another layer).
// A net without one is returned unchanged. Returns the number of crossings split.
size_t splitInteriorCrossings(std::vector<Seg> &segs) {
  std::vector<size_t> hs, vs;
  for (size_t i = 0; i < segs.size(); ++i) {
    const Seg &sg = segs[i];
    if (sg.l1 != sg.l2 || (sg.x1 == sg.x2 && sg.y1 == sg.y2)) {
      continue;
    }
    (sg.y1 == sg.y2 ? hs : vs).push_back(i);
  }
  if (hs.empty() || vs.empty()) {
    return 0;
  }
  std::vector<std::vector<int>> cut(segs.size()); // per segment, the interior coordinates to split at
  size_t crossings = 0;
  for (size_t a : hs) {
    const Seg &h = segs[a];
    const int hx0 = std::min(h.x1, h.x2), hx1 = std::max(h.x1, h.x2);
    for (size_t b : vs) {
      const Seg &v = segs[b];
      const int vy0 = std::min(v.y1, v.y2), vy1 = std::max(v.y1, v.y2);
      if (v.x1 > hx0 && v.x1 < hx1 && h.y1 > vy0 && h.y1 < vy1) {
        cut[a].push_back(v.x1);
        cut[b].push_back(h.y1);
        ++crossings;
      }
    }
  }
  if (!crossings) {
    return 0;
  }
  std::vector<Seg> out;
  out.reserve(segs.size() + 2 * crossings);
  for (size_t i = 0; i < segs.size(); ++i) {
    const Seg &sg = segs[i];
    if (cut[i].empty()) {
      out.push_back(sg);
      continue;
    }
    std::vector<int> &c = cut[i];
    std::sort(c.begin(), c.end());
    c.erase(std::unique(c.begin(), c.end()), c.end());
    const bool hz = sg.y1 == sg.y2;
    int lo = hz ? std::min(sg.x1, sg.x2) : std::min(sg.y1, sg.y2);
    const int hi = hz ? std::max(sg.x1, sg.x2) : std::max(sg.y1, sg.y2);
    for (int k : c) {
      out.push_back(hz ? Seg(lo, sg.y1, sg.l1, k, sg.y1, sg.l1) : Seg(sg.x1, lo, sg.l1, sg.x1, k, sg.l1));
      lo = k;
    }
    out.push_back(hz ? Seg(lo, sg.y1, sg.l1, hi, sg.y1, sg.l1) : Seg(sg.x1, lo, sg.l1, sg.x1, hi, sg.l1));
  }
  segs.swap(out);
  return crossings;
}

// pd3route: PD3ROUTE_LA_FROM=<route file> reruns layer assignment alone on
// an existing solution. Each net's segments are projected back to the 2D
// stage's form -- wire segments onto the one synthetic layer 0, vias
// dropped, real coordinates converted to tiles with the same
// floor((coord - ll) / tile) rule as the .gr reader -- which is exactly what
// the 2D stage handed layer assignment: layer assignment only ever adds a
// layer to each wire and via stacks between them. Nets are matched by id;
// an unknown id, a malformed line, or a diagonal wire fails loudly.
// readRouteAs2D, part 1: the next statements of the test
template <class T0, class T1> void readRouteAs2DPart1(T0 &path, T1 &in) {
  if (!in) {
    fail("cannot read " + path);
  }
}
