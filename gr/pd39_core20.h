// pd39_core20.h -- part 20 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 17506-18260 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// pattern3DNet, phase 1: the net's route as a tree of key nodes with its pieces' alternative corner lists, and the timing rows of its
/// keys; false when the net is left alone (no route, a pin off the tree, more than 2000 pieces). P pieces, K keys, tte the timing entry.
static bool pattern3DNetShape(RoutedNet &rn, Pattern3DNetScratch &sc, int L, std::vector<int> &pieceLen, std::vector<double> &keyRows,
                              std::vector<double> &keyMax, const TimingTree::Entry *&tte, size_t &P, int &K) {
  using namespace p3d;
  pattern3DNetPart1(rn, sc);
  if (sc.unit.empty()) {
    return false;
  }
  pattern3DNetPart2(sc);
  const int N = static_cast<int>(sc.nodeKey.size());
  auto nodeOf = [&](long long k) {
    auto it = std::lower_bound(sc.nodeKey.begin(), sc.nodeKey.end(), k);
    return it != sc.nodeKey.end() && *it == k ? static_cast<int>(it - sc.nodeKey.begin()) : -1;
  };
  pattern3DNetPart3(sc, N, nodeOf);
  for (const Pin &p : rn.net->pins) {
    int v = nodeOf(key2(p.x, p.y));
    if (v < 0) {
      return false;
    }
    if (sc.pinLo[v] < 0) {
      sc.pinLo[v] = p.layer;
      sc.pinHi[v] = p.layer;
    } else {
      sc.pinLo[v] = std::min(sc.pinLo[v], p.layer);
      sc.pinHi[v] = std::max(sc.pinHi[v], p.layer);
    }
  }
  auto isPin = [&](int v) { return sc.pinLo[v] >= 0; };
  const int root = nodeOf(key2(rn.net->pins[0].x, rn.net->pins[0].y));
  pattern3DNetPart4(sc, N, root);
  for (int v = 0; v < N; ++v) {
    if (isPin(v) && sc.parent[v] < 0) {
      return false; // disconnected: leave it
    }
  }
  pattern3DNetPart5(sc, N, isPin, root);
  auto xOf = [](long long k) { return static_cast<int>(static_cast<unsigned>(k & 0xffffffffLL)); };
  auto yOf = [](long long k) { return static_cast<int>(k >> 32); };
  auto isKey = [&](int v) { return v == root || isPin(v) || sc.nkids[v] != 1; };
  pattern3DNetPart6(sc, root);
  std::vector<int> &keyNode = sc.keyNode; // key index -> node
  pattern3DNetPart7(sc, N, root, keyNode);
  pattern3DNetPart8(sc, pieceLen);
  auto pushAlt = [&](const Point *c, size_t n) {
    sc.corners.insert(sc.corners.end(), c, c + n);
    sc.cornerBegin.push_back(static_cast<int>(sc.corners.size()));
  };
  pattern3DNetPart9(sc, xOf, yOf, isKey, keyNode, pieceLen, pushAlt);
  P = sc.pieceParent.size();
  if (P > 2000) {
    return false;
  }
  K = static_cast<int>(sc.keys.size());
  pattern3DNetPart10(sc, P, K);
  pattern3DNetPart11(keyRows);
  tte =
      gTimingTree.on() && tLayerBias && !mode2008() ? gTimingTree.entryFor(rn.net) : nullptr;
  pattern3DNetPart12(rn, L, sc, nodeOf, pieceLen, K, keyRows, keyMax, tte);
  return true;
}

/// pattern3DNet, phase 2: the layer dynamic program over the key nodes (with the optional instance dump of Part 264); false, with the
/// net's charge put back, when no layer assignment exists.
template <class IsPin, class XOf, class YOf>
static bool pattern3DNetSolve(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, const RealLayerPlan &lp, RoutedNet &rn,
                              NetCharge &charge, Pattern3DNetScratch &sc, const int &L, const double &kInf,
                              const DumpClock::time_point &dumpT0, DumpClock::time_point &dumpT1,
                              DumpClock::time_point &dumpT2, std::vector<double> &keyRows, std::vector<double> &keyMax,
                              const size_t &P, const int &K, const IsPin &isPin, const XOf &xOf, const YOf &yOf,
                              Pattern3DNetP3dDumpWriter &p3dDumpWriter) {
  using namespace p3d;
  std::vector<int> &keyNode = sc.keyNode; // key index -> node
  const bool p3dDumpThis =
      gP3dDump.every > 0 && gP3dDump.seen.fetch_add(1, std::memory_order_relaxed) % gP3dDump.every == 0;
  dumpT1 = p3dDumpThis ? DumpClock::now() : DumpClock::time_point();
  static thread_local std::vector<int> dumpOff; // per alt: offset of its R x L rows
  static thread_local std::vector<double> dumpRc, dumpVd;
  pattern3DNetPart13(ru, rvu, charge, L, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd);
  const int width = rn.net->minWidth;
  const int nAlts = static_cast<int>(sc.cornerBegin.size()) - 1;
  pattern3DNetPart14(L, kInf, sc, P, K, nAlts);
  auto candidates = [&](bool h) -> const std::vector<int> & { return h ? lp.hLayers : lp.vLayers; };
  auto viaDemandRow = [&](int x, int y, double *row) {
    row[0] = 0.0;
    for (int z = 1; z < L; ++z) {
      row[z] = viaDemandCost(g, ru, x, y, z);
    }
  };
  pattern3DNetPart15(L, sc, K);
  static thread_local std::vector<double> rBase, runBest;
  static thread_local std::vector<uint64_t> rCov;
  static thread_local std::vector<char> rOk;
  static thread_local std::vector<int> rOrder, rChoice, runLayer;
  bool keyNonneg = true;
  auto prepareNode = [&](int k) { return pattern3DNetLambdaPrepareNode(L, kInf, sc, xOf, yOf, viaDemandRow, rBase, runBest, rCov, rOk, rOrder, rChoice, runLayer, keyNonneg, k); };
  auto resolveNode = [&](int k, int ref) { return pattern3DNetLambdaResolveNode(L, kInf, sc, isPin, keyNode, rBase, rCov, rOrder, rChoice, keyNonneg, k, ref); };
  pattern3DNetPart16(g, ru, L, kInf, sc, K, keyRows, keyMax, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, prepareNode, resolveNode);
  dumpT2 = p3dDumpThis ? DumpClock::now() : DumpClock::time_point();
  pattern3DNetPart17(dumpT0, L, kInf, sc, isPin, xOf, yOf, keyNode, P, K, p3dDumpThis, dumpT1, dumpRc, dumpVd, dumpT2, p3dDumpWriter);
  if (sc.nodeCost[static_cast<size_t>(0) * (L + 1) + L] >= kInf) {
    applyCharge(ru, rvu, charge);
    return false;
  }
  return true;
}

/// pattern3DNet, phase 3: the chosen layers as segments, priced against the net's old route; true when the new route is applied.
template <class XOf, class YOf>
static bool pattern3DNetCommit(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, RoutedNet &rn, NetCharge &charge, double &gainOut,
                               Pattern3DNetScratch &sc, int L, const TimingTree::Entry *tte, const XOf &xOf, const YOf &yOf) {
  using namespace p3d;
  std::vector<Seg> segs;
  auto emitStack = [&](int x, int y, int lo, int hi) {
    for (int l = lo; l < hi; ++l) {
      segs.push_back({x, y, l, x, y, l + 1});
    }
  };
  pattern3DNetPart18(L, sc, xOf, yOf, segs, emitStack);
  auto chargeSegs = [&](const std::vector<Seg> &ss, NetCharge &c) { return pattern3DNetLambdaChargeSegs(g, ru, rvu, rn, ss, c); };
  static thread_local std::unordered_map<long long, std::pair<double, double>> stepAB;
  auto stepKey = [](int x, int y, bool h) { return (key2(x, y) << 1) | (h ? 1 : 0); };
  auto buildStepAB = [&](const std::vector<Seg> &ss) -> bool { return pattern3DNetLambdaBuildStepAB(rn, tte, stepAB, stepKey, ss); };
  auto stepBias = [&](bool useAB, int x, int y, bool h, int l, long long demand, double capT) -> double { return pattern3DNetLambdaStepBias(tte, stepAB, stepKey, useAB, x, y, h, l, demand, capT); };
  auto wlAndVias = [&](const std::vector<Seg> &ss) { return pattern3DNetLambdaWlAndVias(g, ru, tte, buildStepAB, stepBias, ss); };
  NetCharge fresh;
  pattern3DNetPart19(segs, chargeSegs, fresh);
  auto local = [&]() {
    return mode2008() ? localOverflow2008(g, ru, charge, fresh) : localScore(g, ru, charge, fresh);
  };
  double sNew = local() + wlAndVias(segs);
  pattern3DNetPart20(ru, rvu, charge, fresh);
  double sOld = local() + wlAndVias(rn.segs);
  if (!(sNew < sOld - 1e-9)) {
    return false;
  }
  pattern3DNetPart21(ru, rvu, rn, charge, gainOut, segs, fresh, sNew, sOld);
  return true;
  return true;
}

bool pattern3DNet(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, const RealLayerPlan &lp, RoutedNet &rn,
                  NetCharge &charge, double &gainOut) {
  NetClock netClock(rn.net, kNt3D); // Part 131
  LayerBiasScope layerBias(rn.net); // Part 133
  const DumpClock::time_point dumpT0 = gP3dDump.every > 0 ? DumpClock::now() : DumpClock::time_point();
  const int L = g.nLayers;
  const double kInf = std::numeric_limits<double>::max() / 4;
  static thread_local Pattern3DNetScratch sc;
  static thread_local std::vector<int> pieceLen; // Part 227: each piece's steps (its current shape)
  static thread_local std::vector<double> keyRows, keyMax;
  const TimingTree::Entry *tte = nullptr;
  size_t P = 0;
  int K = 0;
  if (!pattern3DNetShape(rn, sc, L, pieceLen, keyRows, keyMax, tte, P, K)) {
    return false;
  }
  // what the dump writer's closure reads must outlive the phases, so these live here
  auto isPin = [&](int v) { return sc.pinLo[v] >= 0; };
  auto xOf = [](long long k) { return static_cast<int>(static_cast<unsigned>(k & 0xffffffffLL)); };
  auto yOf = [](long long k) { return static_cast<int>(k >> 32); };
  DumpClock::time_point dumpT1, dumpT2;
  Pattern3DNetP3dDumpWriter p3dDumpWriter; // writes the instance when the call returns (Part 264)
  if (!pattern3DNetSolve(g, ru, rvu, lp, rn, charge, sc, L, kInf, dumpT0, dumpT1, dumpT2, keyRows, keyMax, P, K, isPin, xOf, yOf,
                         p3dDumpWriter)) {
    return false;
  }
  return pattern3DNetCommit(g, ru, rvu, rn, charge, gainOut, sc, L, tte, xOf, yOf);
}

// One pass over the nets in `order` (each net's charge applied on entry
// and on exit; pattern3DNet rips it up for its DP and puts back whichever
// version wins).
// pattern3DPass, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DPassPart1(T0 &nets, T1 &cw, T2 &ch, T3 &sk) {
  if (sk && sk->cellStamp.empty()) {
    sk->cellStamp.assign(static_cast<size_t>(cw) * ch, -1);
    sk->lastExam.assign(nets.size(), -1);
  }
}

// pattern3DPassLambdaExamine: the body of the helper examine of pattern3DPass.
template <class T0, class T1, class T2> auto pattern3DPassLambdaExamine(T0 &sk, T1 &base, T2 &forCells, size_t i, size_t k, const NetBox &bx) {
  if (!sk) {
    return true;
  }
  const int64_t seq = base + static_cast<int64_t>(k);
  if (sk->pass > 0 && gP3dSkipTestAll) {
    return false;
  }
  if (sk->pass > 0) {
    int64_t mx = -1;
    forCells(bx, [&](size_t c) { mx = std::max(mx, sk->cellStamp[c]); });
    if (mx <= sk->lastExam[i]) {
      return false;
    }
  }
  sk->lastExam[i] = 2 * seq;
  return true;
}

// pattern3DPassLambdaAccepted: the body of the helper accepted of pattern3DPass.
template <class T0, class T1, class T2, class T3, class T4> auto pattern3DPassLambdaAccepted(T0 &g, T1 &cell, T2 &cw, T3 &sk, T4 &base, size_t k, const std::vector<Seg> &oldSegs, const std::vector<Seg> &newSegs) {
  if (!sk) {
    return;
  }
  const int64_t stamp = 2 * (base + static_cast<int64_t>(k)) + 1;
  auto tile = [&](int x, int y) {
    int cx0 = std::max(0, x - 1) / cell, cx1 = std::min(g.nx - 1, x + 1) / cell;
    int cy0 = std::max(0, y - 1) / cell, cy1 = std::min(g.ny - 1, y + 1) / cell;
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        sk->cellStamp[static_cast<size_t>(cy) * cw + cx] = stamp;
      }
    }
  };
  for (const std::vector<Seg> *ss : {&oldSegs, &newSegs}) {
    for (const Seg &sg : *ss) {
      if (sg.x1 == sg.x2 && sg.y1 == sg.y2) {
        tile(sg.x1, sg.y1);
      } else if (sg.y1 == sg.y2) {
        for (int x = std::min(sg.x1, sg.x2); x <= std::max(sg.x1, sg.x2); ++x) {
          tile(x, sg.y1);
        }
      } else {
        for (int y = std::min(sg.y1, sg.y2); y <= std::max(sg.y1, sg.y2); ++y) {
          tile(sg.x1, y);
        }
      }
    }
  }
}

// pattern3DPassStep: one statement of pattern3DPass that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> std::optional<Pattern3DStats> pattern3DPassStep(T0 &g, T1 &ru, T2 &rvu, T3 &nets, T4 &charges, T5 &eligible, T6 &order, T7 &memo, T8 &st, T9 &lp, T10 &sk, T11 &examine, T12 &accepted) {
if (gThreads <= 1) {
  size_t k = 0;
  for (size_t i : order) {
    if (!eligible[i] || nets[i].net->pins.size() < 2) {
      continue;
    }
    ++st.nets;
    const NetBox bx = sk ? netBoxOf(g, nets[i]) : NetBox{};
    if (!examine(i, k, bx)) {
      ++st.skipped;
    } else {
      std::vector<Seg> oldSegs;
      if (sk) {
        oldSegs = nets[i].segs;
      }
      if (pattern3DNet(g, ru, rvu, lp, nets[i], charges[i], st.gain)) {
        ++st.accepted;
        accepted(k, oldSegs, nets[i].segs);
      }
    }
    ++k;
  }
  if (memo) {
    ++memo->pass;
  }
  gP3dSkippedTotal += st.skipped;
  return std::optional<Pattern3DStats>(st);
}
  return std::nullopt;
}

// pattern3DPass, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DPassPart2(T0 &nets, T1 &eligible, T2 &order, T3 &run) {
  for (size_t i : order) {
    if (eligible[i] && nets[i].net->pins.size() >= 2) {
      run.push_back(i);
    }
  }
}

// pattern3DPass, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DPassPart3(T0 &g, T1 &nets, T2 &run, T3 &boxes) {
  for (size_t k = 0; k < run.size(); ++k) {
    boxes[k] = netBoxOf(g, nets[run[k]]);
  }
}

// pattern3DPassLambdaTask: the body of the helper task of pattern3DPass.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> auto pattern3DPassLambdaTask(T0 &g, T1 &ru, T2 &rvu, T3 &nets, T4 &charges, T5 &lp, T6 &sk, T7 &examine, T8 &accepted, T9 &run, T10 &boxes, T11 &gain, T12 &kept, size_t k) {
  if (!examine(run[k], k, boxes[k])) {
    kept[k] = 2; // skipped
    return;
  }
  double gk = 0;
  std::vector<Seg> oldSegs;
  if (sk) {
    oldSegs = nets[run[k]].segs;
  }
  kept[k] = pattern3DNet(g, ru, rvu, lp, nets[run[k]], charges[run[k]], gk) ? 1 : 0;
  gain[k] = gk;
  if (kept[k]) {
    accepted(k, oldSegs, nets[run[k]].segs);
  }
}

// pattern3DPass, part 4: pd38route: PD38ROUTE_P3D_REUSE -- the first pass's graph for every pass
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void pattern3DPassPart4(T0 &g, T1 &memo, T2 &st, T3 &cw, T4 &ch, T5 &forCells, T6 &run, T7 &boxes, T8 &gain, T9 &kept, T10 &task) {
  if (memo && gP3dReuse) {
    // pd38route: PD38ROUTE_P3D_REUSE -- the first pass's graph for every pass
    if (memo->plan.n != run.size() || memo->pass == 0) {
      memo->plan = buildCommutingDag(run.size(), static_cast<size_t>(cw) * ch, [&](size_t k, std::vector<uint32_t> &out) {
        forCells(boxes[k], [&](size_t c) { out.push_back(static_cast<uint32_t>(c)); });
      });
    }
    runCommutingDagPlan(memo->plan, gThreads, task);
  } else {
    runCommutingDag(boxes, g.nx, g.ny, gCommuteCell, gThreads, task);
  }
  for (size_t k = 0; k < run.size(); ++k) {
    ++st.nets;
    if (kept[k] == 1) {
      ++st.accepted;
      st.gain += gain[k];
    } else if (kept[k] == 2) {
      ++st.skipped;
    }
  }
  if (memo) {
    ++memo->pass;
  }
  gP3dSkippedTotal += st.skipped;
}

Pattern3DStats pattern3DPass(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, std::vector<RoutedNet> &nets,
                             std::vector<NetCharge> &charges, const std::vector<char> &eligible,
                             const std::vector<size_t> &order, Pattern3DMemo *memo = nullptr) {
  Pattern3DStats st;
  RealLayerPlan lp(g);
  const int cell = gCommuteCell;
  const int cw = (g.nx + cell - 1) / cell, ch = (g.ny + cell - 1) / cell;
  Pattern3DMemo *sk = gP3dSkip ? memo : nullptr;
  pattern3DPassPart1(nets, cw, ch, sk);
  const int64_t base = memo ? static_cast<int64_t>(memo->pass) * static_cast<int64_t>(nets.size() + 1) : 0;
  auto forCells = [&](const NetBox &bx, auto fn) {
    int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(g.nx - 1, bx.x1) / cell;
    int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(g.ny - 1, bx.y1) / cell;
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        fn(static_cast<size_t>(cy) * cw + cx);
      }
    }
  };
  auto examine = [&](size_t i, size_t k, const NetBox &bx) { return pattern3DPassLambdaExamine(sk, base, forCells, i, k, bx); };
  auto accepted = [&](size_t k, const std::vector<Seg> &oldSegs, const std::vector<Seg> &newSegs) { return pattern3DPassLambdaAccepted(g, cell, cw, sk, base, k, oldSegs, newSegs); };
  if (auto optPart = pattern3DPassStep(g, ru, rvu, nets, charges, eligible, order, memo, st, lp, sk, examine, accepted)) {
    return std::move(*optPart);
  }
  std::vector<size_t> run;
  pattern3DPassPart2(nets, eligible, order, run);
  std::vector<NetBox> boxes(run.size());
  pattern3DPassPart3(g, nets, run, boxes);
  std::vector<double> gain(run.size(), 0.0);
  std::vector<char> kept(run.size(), 0);
  auto task = [&](size_t k) { return pattern3DPassLambdaTask(g, ru, rvu, nets, charges, lp, sk, examine, accepted, run, boxes, gain, kept, k); };
  pattern3DPassPart4(g, memo, st, cw, ch, forCells, run, boxes, gain, kept, task);
  return st;
}

// pd36route: the router's own ISPD 2024 score for the stage report --
// every edge's w_z loss(usage, capacity) over the live 3D usage (via demand
// included), plus unitLength x pitch per wire GCell and unitVia per via of
// the nets' segments. The evaluator also counts the solution writer's pin
// fixes, so the final row sits slightly below g24_verify's total.
// Part 214: one plane per layer -- the layer's own direction (gViaDemand.dir). The reader gives a layer's capacity to
// both its edge planes, and the plane against the direction never carries demand (wires and via demand go to the
// layer's own direction), so summing it added a second idle-GCell floor exp(-c/2) per GCell: the report read 32.2M on
// ariane133_51 against the evaluator's 22.4M. Routing decisions never read this function (stage report only).
double routerScore(const RoutingGrid &g, const RealUsage &ru, const std::vector<RoutedNet> &nets) {
  double total = 0;
  const size_t planeH = static_cast<size_t>(g.ny) * static_cast<size_t>(g.nx - 1);
  const size_t planeV = static_cast<size_t>(g.ny - 1) * static_cast<size_t>(g.nx);
  for (int l = 0; l < g.nLayers; ++l) {
    double layerSum = 0;
    const int dir = l < static_cast<int>(gViaDemand.dir.size()) ? gViaDemand.dir[l] : -1;
    if (dir != 1) {
      for (size_t i = l * planeH; i < (l + 1) * planeH; ++i) {
        layerSum += edgeLoss(true, i, ru.h[i]);
      }
    }
    if (dir != 0) {
      for (size_t i = l * planeV; i < (l + 1) * planeV; ++i) {
        layerSum += edgeLoss(false, i, ru.v[i]);
      }
    }
    total += gScore.w[l] * layerSum;
  }
  long long vias = 0;
  for (const RoutedNet &rn : nets) {
    for (const Seg &sg : rn.segs) {
      if (sg.l1 != sg.l2) {
        vias += std::abs(sg.l2 - sg.l1);
      } else if (sg.y1 == sg.y2) {
        for (int x = std::min(sg.x1, sg.x2); x < std::max(sg.x1, sg.x2); ++x) {
          total += p3d::wlEdge(true, x, sg.y1);
        }
      } else {
        for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
          total += p3d::wlEdge(false, sg.x1, y);
        }
      }
    }
  }
  return total + gScore.boundaryFloor + gScore.unitVia * static_cast<double>(vias);
}

struct NegotiateViaAssignmentSeg16 {
  int16_t x1, y1, x2, y2;
  int8_t l1, l2;
};

// negotiateViaAssignmentLambdaLaLap: the body of the helper laLap of negotiateViaAssignment.
template <class T0, class T1> auto negotiateViaAssignmentLambdaLaLap(T0 &laTrace, T1 &laT, const char *what) {
  if (!laTrace) {
    return;
  }
  auto now = std::chrono::steady_clock::now();
  std::cerr << "layer assignment timing: " << what << " " << std::chrono::duration<double>(now - laT).count() << " s\n";
  laT = now;
}

// negotiateViaAssignment, part 1: the next statements of the test
template <class T0, class T1> void negotiateViaAssignmentPart1(T0 &laTrace, T1 &laT) {
  if (laTrace && gStages.on) {
    std::cerr << "layer assignment timing: from the last stage mark to entry "
              << std::chrono::duration<double>(laT - gStages.last).count() << " s\n";
  }
}

// negotiateViaAssignment, part 2: the next statements of the test
template <class T0> void negotiateViaAssignmentPart2(T0 &viaAware) {
  if (const char *r = settings::get("NV2ROUTE_VIA_AWARE"); r) {
    viaAware = std::string(r) != "0";
  }
}

// negotiateViaAssignment, part 3: the next statements of the test
template <class T0> void negotiateViaAssignmentPart3(T0 &wireAware) {
  if (const char *r = settings::get("NV2ROUTE_WIRE_AWARE"); r) {
    wireAware = std::string(r) != "0";
  }
}

// negotiateViaAssignmentLambdaKeepSegs2D: the body of the helper keepSegs2D of negotiateViaAssignment.
template <class T0, class T1, class T2, class T3> auto negotiateViaAssignmentLambdaKeepSegs2D(T0 &nets, T1 &pack16, T2 &segs2D16, T3 &segs2D, size_t i) {
  if (!pack16) {
    segs2D[i] = nets[i].segs;
    return;
  }
  std::vector<NegotiateViaAssignmentSeg16> &v = segs2D16[i];
  v.reserve(nets[i].segs.size());
  for (const Seg &sg : nets[i].segs) {
    v.push_back({static_cast<int16_t>(sg.x1), static_cast<int16_t>(sg.y1), static_cast<int16_t>(sg.x2),
                 static_cast<int16_t>(sg.y2), static_cast<int8_t>(sg.l1), static_cast<int8_t>(sg.l2)});
  }
}

// negotiateViaAssignmentLambdaBuildLaTree: the body of the helper buildLaTree of negotiateViaAssignment.
template <class T0, class T1, class T2> auto negotiateViaAssignmentLambdaBuildLaTree(T0 &nets, T1 &laPins, T2 &segs2DOf, size_t i, NetTree &t, std::vector<std::pair<int, int>> &pr) -> bool {
  // pd37route: per-thread scratch, reused across nets (t is rebuilt in
  // full by splitToUnitEdges; on failure the caller does not read it);
  // pin layer ranges from a sorted list instead of a std::map.
  pr.clear();
  static thread_local NetTree legs;
  static thread_local std::vector<Point> pinTiles;
  pinTiles.clear();
  for (const Pin &pn : nets[i].net->pins) {
    pinTiles.push_back({pn.x, pn.y});
  }
  if (!buildNetTree(segs2DOf(i), legs, /*dropCycles=*/true, &pinTiles)) {
    return false;
  }
  splitToUnitEdges(legs, t);
  if (laPins) {
    static thread_local std::vector<std::array<int, 4>> at; // (x, y, lowest, highest)
    at.clear();
    for (const Pin &pn : nets[i].net->pins) {
      at.push_back({pn.x, pn.y, pn.layer, pn.layer});
    }
    std::sort(at.begin(), at.end());
    size_t w = 0;
    for (size_t r = 0; r < at.size(); ++r) {
      if (w > 0 && at[w - 1][0] == at[r][0] && at[w - 1][1] == at[r][1]) {
        at[w - 1][2] = std::min(at[w - 1][2], at[r][2]);
        at[w - 1][3] = std::max(at[w - 1][3], at[r][3]);
      } else {
        at[w++] = at[r];
      }
    }
    at.resize(w);
    pr.assign(t.nodes.size(), {-1, -1});
    for (size_t u = 0; u < t.nodes.size(); ++u) {
      std::array<int, 4> k{t.nodes[u].x, t.nodes[u].y, INT_MIN, INT_MIN};
      auto it = std::lower_bound(at.begin(), at.end(), k);
      if (it != at.end() && (*it)[0] == t.nodes[u].x && (*it)[1] == t.nodes[u].y) {
        pr[u] = {(*it)[2], (*it)[3]};
      }
    }
  }
  return true;
}

// negotiateViaAssignment, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void negotiateViaAssignmentPart4(T0 &nets, T1 &nthu, T2 &viaAware, T3 &keepSegs2D, T4 &order) {
  for (size_t i = 0; i < order.size(); ++i) {
    order[i] = i;
  }
  if (nthu && viaAware) {
    std::vector<size_t> pins(nets.size());
    std::vector<long long> tileEdges(nets.size(), 0);
    for (size_t i = 0; i < nets.size(); ++i) {
      dropDegenerateSegs(nets[i]);
      keepSegs2D(i);
      pins[i] = nets[i].net->pins.size();
      for (const Seg &sg : nets[i].segs) {
        if (sg.l1 == sg.l2) {
          tileEdges[i] += std::abs(sg.x2 - sg.x1) + std::abs(sg.y2 - sg.y1);
        }
      }
    }
    order = laNetOrder(pins, tileEdges);
    if (!gLaFirstRank.empty()) { // Part 279
      std::vector<long long> ids(nets.size());
      for (size_t i = 0; i < nets.size(); ++i) {
        ids[i] = nets[i].net->id;
      }
      const size_t n = laApplyFirst(order, ids, gLaFirstRank);
      std::cerr << "layer assignment: " << n << " listed nets first";
      if (n) {
        std::cerr << ", starting with net " << ids[order[0]];
      }
      std::cerr << "\n";
    }
  }
}

// negotiateViaAssignmentLambdaAssignRound0: the body of the helper assignRound0 of negotiateViaAssignment.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26> auto negotiateViaAssignmentLambdaAssignRound0(T0 &g, T1 &nets, T2 &maxRounds, T3 &viaWeight, T4 &laTrace, T5 &nthu, T6 &pinRange, T7 &lp, T8 &ru, T9 &rvu, T10 &viaCap, T11 &vp, T12 &viaAware, T13 &wireHistH, T14 &wireHistV, T15 &charges, T16 &trees, T17 &pack16, T18 &segs2D16, T19 &segs2D, T20 &usesTreeDP, T21 &laFailTree, T22 &laFailDp, T23 &laFailMu, T24 &laFailNames, T25 &buildLaTree, T26 &laPhase, size_t i) {
  NetClock netClock(nets[i].net, kNtLayer); // Part 131
  LayerBiasScope layerBias(nets[i].net);   // Part 133
  using PhClock = std::chrono::steady_clock;
  const PhClock::time_point ph0 = laTrace ? PhClock::now() : PhClock::time_point();
  PhClock::time_point ph1 = ph0, ph2 = ph0;
  struct PhaseRec {
    std::function<void()> f;
    ~PhaseRec() { guardedFlush(f, "a layer-assignment phase time"); }
  } phaseRec{[&]() {
    if (!laTrace) {
      return;
    }
    const PhClock::time_point ph3 = PhClock::now();
    if (ph1 == ph0) {
      ph1 = ph2 = ph3; // no tree DP: all of it counts as commit
    } else if (ph2 == ph0) {
      ph2 = ph3;
    }
    laPhase[i] = {static_cast<float>(std::chrono::duration<double>(ph1 - ph0).count()),
                  static_cast<float>(std::chrono::duration<double>(ph2 - ph1).count()),
                  static_cast<float>(std::chrono::duration<double>(ph3 - ph2).count())};
  }};
  RoutedNet &rn = nets[i];
  dropDegenerateSegs(rn);
  if (!viaAware) {
    for (Seg &s : rn.segs) {
      assignSegmentLayer(g, ru, lp, rn.net->minWidth, s);
    }
    stitchViasForNet(rn);
    stitchPinAccessForNet(rn);
    return;
  }
  // pd37route: per-thread scratch, reused across nets.
  static thread_local std::vector<int> edgeLayer;
  int rootLayer = 0;
  static thread_local std::vector<std::pair<int, int>> nodeStackRange;
  static thread_local NetTree laTree;
  static thread_local std::vector<std::pair<int, int>> laPr;
  bool built = nthu ? (viaAware && buildLaTree(i, laTree, laPr)) : buildNetTree(rn.segs, trees[i]);
  // pd37route (memory): with no negotiation rounds a net's packed 2D
  // route is read only by its own tree build just above; free it now
  // (its own entry, so safe on any thread).
  if (nthu && maxRounds <= 0) {
    negotiateViaAssignmentFreeSegs2D(pack16, segs2D16, segs2D, i);
  }
  NetTree &tree = nthu ? laTree : trees[i];
  const std::vector<std::pair<int, int>> &pr0 = nthu ? laPr : pinRange[i];
  if (laTrace) {
    ph1 = PhClock::now();
  }
  TreeRowsScope treeRows(rn.net, tree, g.nLayers); // Part 227 (does nothing without PD39ROUTE_TIMING_TREE)
  const bool dpOk = built && layerAssignDP(g, ru, rvu, viaCap, lp, rn.net->minWidth, tree, edgeLayer, rootLayer,
                                           nodeStackRange, viaWeight, &vp.hist, wireHistH, wireHistV, nthu,
                                           pr0.empty() ? nullptr : &pr0);
  if (laTrace) {
    ph2 = PhClock::now();
  }
  if (!dpOk) { // Part 213: which half failed (the tree, or the DP on a built tree), and a few names
    negotiateViaAssignmentNoteFailure(built, rn, laFailDp, laFailTree, laFailMu, laFailNames);
  }
  if (dpOk) {
    commitNetTree(g, ru, rvu, rn.net->minWidth, tree, edgeLayer, nodeStackRange, rn,
                  &charges[i]);
    stitchPinAccessForNetChargingVias(g, rvu, rn, &charges[i]);
    chargeViaDemand(g, ru, rn.segs, &charges[i]);
    usesTreeDP[i] = 1;
    return;
  }
  for (Seg &s : rn.segs) {
    assignSegmentLayer(g, ru, lp, rn.net->minWidth, s);
  }
  stitchViasForNet(rn);
  stitchPinAccessForNetChargingVias(g, rvu, rn, &charges[i]);
  // Greedy-fallback nets are never rerouted, so their charge (logged only
  // for the via demand) is never undone.
  chargeViaDemand(g, ru, rn.segs, &charges[i]);
}

// negotiateViaAssignment, part 5: pd37route: layer assignment touches only its 2D route's tiles (and
template <class T0, class T1, class T2, class T3, class T4, class T5> void negotiateViaAssignmentPart5(T0 &g, T1 &nets, T2 &laLap, T3 &order, T4 &assignRound0, T5 &round0Work) {
  laLap("setup (trees, order, tables)");
  if (gThreads <= 1) {
    for (size_t k = 0; k < nets.size(); ++k) {
      assignRound0(order[k]);
    }
  } else {
    // pd37route: layer assignment touches only its 2D route's tiles (and
    // pins, on the route) and one GCell around them -- so a net's cells
    // are those of each segment's 3-tile-wide strip, not its whole box.
    const int cell = gLaCell > 0 ? gLaCell : gCommuteCell; // pd39route (Part 129)
    const int cw = (g.nx + cell - 1) / cell, ch = (g.ny + cell - 1) / cell;
    CellsOfFn stripCells = [&](size_t k, std::vector<uint32_t> &out) {
      const RoutedNet &rn = nets[order[k]];
      auto addRect = [&](int x0, int y0, int x1, int y1) {
        x0 = std::max(0, x0 - 1) / cell;
        y0 = std::max(0, y0 - 1) / cell;
        x1 = std::min(g.nx - 1, x1 + 1) / cell;
        y1 = std::min(g.ny - 1, y1 + 1) / cell;
        for (int cy = y0; cy <= y1; ++cy) {
          for (int cx = x0; cx <= x1; ++cx) {
            out.push_back(static_cast<uint32_t>(cy * cw + cx));
          }
        }
      };
      for (const Seg &sg : rn.segs) {
        addRect(std::min(sg.x1, sg.x2), std::min(sg.y1, sg.y2), std::max(sg.x1, sg.x2), std::max(sg.y1, sg.y2));
      }
      for (const Pin &pn : rn.net->pins) {
        addRect(pn.x, pn.y, pn.x, pn.y);
      }
      if (out.empty()) {
        addRect(0, 0, g.nx - 1, g.ny - 1); // nothing to place: everything, conservatively
      }
    };
    if (gCommuteTestIgnoreOverlap) {
      for (size_t k = nets.size(); k-- > 0;) {
        assignRound0(order[k]);
      }
    } else {
      // Part 132: a net's estimated layer-assignment work, from its 2D route
      // (read before any position runs, so no thread has touched it yet).
      std::function<double(size_t)> laWork = [&](size_t k) {
        const RoutedNet &rn = nets[order[k]];
        double w = 1.0 + static_cast<double>(rn.net->pins.size());
        for (const Seg &sg : rn.segs) {
          if (sg.l1 == sg.l2) {
            w += std::abs(sg.x2 - sg.x1) + std::abs(sg.y2 - sg.y1);
          }
        }
        return w;
      };
      size_t edges = runCommutingDagFn(nets.size(), static_cast<size_t>(cw) * ch, stripCells, gThreads,
                                       [&](size_t k) { assignRound0(order[k]); }, gLaCrit ? &laWork : nullptr);
      round0Work = ", " + std::to_string(gThreads) + " threads, " + std::to_string(edges) + " dependencies";
    }
  }

  laLap("round 0 (graph build and run)");
}

// negotiateViaAssignment, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void negotiateViaAssignmentPart6(T0 &nets, T1 &laTrace, T2 &usesTreeDP, T3 &laFailTree, T4 &laFailDp, T5 &laFailNames, T6 &laPhase) {
  { // Part 213: nets whose tree or DP failed take the greedy per-segment path and are never revisited -- count them
    size_t greedy = 0, greedyWire = 0;
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!usesTreeDP[i] && nets[i].net && nets[i].net->pins.size() >= 2) {
        bool wire = false;
        for (const Seg &sg : nets[i].segs) {
          wire = wire || (sg.l1 == sg.l2 && (sg.x1 != sg.x2 || sg.y1 != sg.y2));
        }
        greedy += 1;
        greedyWire += wire;
      }
    }
    std::cerr << "layer assignment round 0: " << greedyWire << " nets with wire took the greedy per-segment path ("
              << greedy << " without a tree DP in all; tree build failed " << laFailTree.load() << ", DP failed "
              << laFailDp.load() << ")";
    for (const std::string &nm : laFailNames) {
      std::cerr << (&nm == &laFailNames.front() ? ": " : ", ") << nm;
    }
    std::cerr << "\n";
  }
  if (gTimingTree.on()) { // Part 227 (e2e_settings.py reads this line)
    std::cerr << "layer assignment round 0: path-aware timing rows on " << gTimingTree.used.load() << " net trees, "
              << gTimingTree.fellBack.load() << " fell back to the net's row (driver or a sink off the tree)\n";
  }
  if (laTrace) { // Part 132: where round 0's per-net time goes, all nets and nets >= 10 ms
    double all[3] = {0, 0, 0}, big[3] = {0, 0, 0};
    size_t nBig = 0;
    for (const auto &ph : laPhase) {
      const double tot = ph[0] + ph[1] + ph[2];
      for (int k = 0; k < 3; ++k) {
        all[k] += ph[k];
      }
      if (tot >= 1e-2) {
        ++nBig;
        for (int k = 0; k < 3; ++k) {
          big[k] += ph[k];
        }
      }
    }
    std::cerr << "layer assignment timing: round 0 per net -- tree " << all[0] << " s, dynamic program " << all[1]
              << " s, commit " << all[2] << " s; nets >= 10 ms (" << nBig << "): tree " << big[0] << " s, dynamic program "
              << big[1] << " s, commit " << big[2] << " s\n";
  }
}

// negotiateViaAssignment, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void negotiateViaAssignmentPart7(T0 &g, T1 &nets, T2 &rep, T3 &ru, T4 &rvu, T5 &viaCap, T6 &trace) {
  rep.bestOverflow = totalRealOverflow(g, ru, rvu, viaCap, /*includeVia=*/false);
  rep.bestRound = 0;
  rep.roundsRun = 1;
  if (trace) {
    std::cerr << "round 0: overflow " << rep.bestOverflow << "\n";
  }
  memTrace("layer assignment round 0", &nets);
}

// negotiateViaAssignment, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void negotiateViaAssignmentPart8(T0 &nets, T1 &laTrace, T2 &laLap, T3 &round0Work, T4 &stageObjective) {
  laLap("overflow count");
  if (gStages.on && laTrace) {
    double obj = stageObjective();
    laLap("stage objective (score)");
    (void)obj;
  }
  if (gStages.on) {
    gStages.mark("layer assignment, round 0", &nets, -1, stageObjective(),
                 std::to_string(nets.size()) + " nets" + round0Work);
  }
}
