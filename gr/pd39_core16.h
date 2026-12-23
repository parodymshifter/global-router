// pd39_core16.h -- part 16 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 14149-15084 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// Sorts the ranges in `order` by base[range], keeping the order of equals: an insertion sort (Part 264's timing below).
template <class Order, class Base> inline void sortByBase(Order &order, const Base &base) {
  for (size_t i = 1; i < order.size(); ++i) {
    const int v = order[i];
    const double b = base[v];
    size_t j = i;
    for (; j > 0 && b < base[order[j - 1]]; --j) {
      order[j] = order[j - 1];
    }
    order[j] = v;
  }
}

// layerAssignDPLambdaWireCostForEdge: the body of the helper wireCostForEdge of layerAssignDP.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto layerAssignDPLambdaWireCostForEdge(T0 &g, T1 &ru, T2 &lp, T3 &width, T4 &t, T5 &historyWireH, T6 &historyWireV, T7 &nthuCost, T8 &L, T9 &kInf, int ei, int l) -> double {
  const NetTree::Edge &e = t.edges[static_cast<size_t>(ei)];
  const std::vector<int> &candidates = e.horizontal ? lp.hLayers : lp.vLayers;
  if (std::find(candidates.begin(), candidates.end(), l) == candidates.end()) {
    return kInf;
  }
  int amount = width + g.minSpacing[l];
  long long usage = 0, cap = 0;
  double hist = 1.0;
  const std::vector<double> *historyWire = e.horizontal ? historyWireH : historyWireV;
  if (nthuCost) {
    // pd3route: NTHU-Route 2.0's layer assignment treats wire capacity as
    // a hard constraint (Layerassignment.cpp's DP only descends into a
    // layer whose 3D edge still has room). Here: each tile edge that this
    // net would push over its real capacity costs kLaOverflowPenalty per
    // unit of overflow (times its wire history, so later negotiation
    // rounds still see memory), which dominates any via count a net can
    // have -- overflow first, vias second, lexicographically. A tile with
    // room costs only kLaBalance * fill, a tie-break toward emptier
    // layers too small to ever outweigh one via. Per tile, not averaged
    // over the leg: one full tile inside a long leg costs as much as a
    // full short leg.
    double total = 0.0;
    for (int c = e.lo; c < e.hi; ++c) {
      size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
      long long u = (e.horizontal ? ru.h[idx] : ru.v[idx]) + amount;
      long long capT = e.horizontal ? g.hcap[idx] : g.vcap[idx];
      double h = historyWire ? (*historyWire)[idx] : 1.0;
      if (gScore.on) {
        // pd33route: the exact marginal score (history still scales it).
        total += h * scoreMarginal(g, e.horizontal, idx, u - amount, amount);
        if (tLayerBias) { // Part 133: delay-weighted wirelength for a critical net
          // Part 227: the edge's own path-aware row when PD39ROUTE_TIMING_TREE gave the net one
          const double bias =
              tEdgeRows ? rowBiasAt(tEdgeRows + static_cast<size_t>(ei) * static_cast<size_t>(L), tEdgeRowMax[ei], l, u,
                                    gScore.capOf(e.horizontal, idx))
                        : layerBiasAt(l, u, gScore.capOf(e.horizontal, idx));
          total += bias * gScore.unitLength *
                   static_cast<double>(e.horizontal ? gScore.xPitch[c] : gScore.yPitch[c]);
        }
        continue;
      }
      if (u > capT) {
        total += kLaOverflowPenalty * h * static_cast<double>(u - capT);
      } else {
        total += kLaBalance * static_cast<double>(u) / static_cast<double>(std::max<long long>(1, capT));
      }
    }
    return total;
  }
  for (int c = e.lo; c < e.hi; ++c) {
    size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
    usage += (e.horizontal ? ru.h[idx] : ru.v[idx]) + amount;
    cap += std::max(1, e.horizontal ? g.hcap[idx] : g.vcap[idx]);
    if (historyWire) {
      hist = std::max(hist, (*historyWire)[idx]);
    }
  }
  return hist * static_cast<double>(usage) / static_cast<double>(cap);
}

// layerAssignDPLambdaSpanCost: the body of the helper spanCost of layerAssignDP.
template <class T0, class T1, class T2, class T3, class T4, class T5> auto layerAssignDPLambdaSpanCost(T0 &g, T1 &rvu, T2 &viaCap, T3 &viaWeight, T4 &historyVia, T5 &nthuCost, int x, int y, int lo, int hi) -> double {
  if (lo >= hi) {
    return 0.0;
  }
  // pd3route: ISPD 2008 scoring gives vias no capacity -- a via costs one
  // unit of wirelength per layer crossed, nothing more -- so NTHU's
  // objective is the via count. This project's via-site capacity model
  // is not scored and is left out of the cost entirely.
  if (nthuCost) {
    return gScore.on ? gScore.unitVia * static_cast<double>(hi - lo) : static_cast<double>(hi - lo);
  }
  double total = 0;
  for (int l = lo; l < hi; ++l) {
    size_t idx = viaIndex(g, x, y, l);
    double hist = historyVia ? (*historyVia)[idx] : 1.0;
    total +=
        hist * static_cast<double>(rvu.usage[idx] + 1) / static_cast<double>(std::max(1, viaCap[l]));
  }
  return total * viaWeight;
}

// layerAssignDP, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3> void layerAssignDPPart6(T0 &t, T1 &L, T2 &kInf, T3 &dp_) {
  dp_.assign(t.edges.size() * static_cast<size_t>(L), kInf);
}

// layerAssignDP, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void layerAssignDPPart7(T0 &n, T1 &L, T2 &vdCache, T3 &vdTerm, T4 &vdCount, T5 &vdReady, T6 &vdNonneg) {
  if (vdCache) {
    vdTerm.resize(static_cast<size_t>(n) * L);
    vdCount.assign(static_cast<size_t>(n) * L, 0);
    vdReady.assign(n, 0);
    vdNonneg.assign(n, 1);
  }
}

// layerAssignDPLambdaVdFill: the body of the helper vdFill of layerAssignDP.
template <class T0, class T1, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto layerAssignDPLambdaVdFill(T0 &g, T1 &ru, T3 &historyWireH, T4 &historyWireV, T5 &L, T6 &vdTerm, T7 &vdCount, T8 &vdReady, T9 &vdNonneg, int u, int x, int y) {
  for (int z = 1; z < L; ++z) {
    size_t slot = static_cast<size_t>(u) * L + z;
    forViaDemandEdges(g, x, y, z, [&](bool h, size_t idx, int amount) {
      long long uu = (h ? ru.h[idx] : ru.v[idx]) + amount;
      long long capT = h ? g.hcap[idx] : g.vcap[idx];
      const std::vector<double> *hw = h ? historyWireH : historyWireV;
      double hh = hw ? (*hw)[idx] : 1.0;
      std::pair<double, double> t;
      if (gScore.on) {
        t = {hh, scoreMarginal(g, h, idx, uu - amount, amount)};
      } else if (uu > capT) {
        t = {kLaOverflowPenalty * hh, static_cast<double>(uu - capT)};
      } else {
        t = {kLaBalance * static_cast<double>(uu) / static_cast<double>(std::max<long long>(1, capT)), 1.0};
      }
      if (!(t.first * t.second >= 0)) {
        vdNonneg[u] = 0;
      }
      vdTerm[slot][vdCount[slot]++] = t;
    });
  }
  vdReady[u] = 1;
}

// layerAssignDPLambdaFillRanges: the body of the helper fillRanges of layerAssignDP.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> auto layerAssignDPLambdaFillRanges(T0 &L, T1 &kInf, T2 &spanCost, T3 &dpAt, T4 &rangeNode, T5 &rangeKids, T6 &rangeBase, T7 &rangeOk, T8 &rangeChoice, T9 &rangeCov, T10 &rangeOrder, T11 &runBest, T12 &runLayer, int u, int x, int y, const LayerAssignDPIntSpan &children) {
  rangeNode = u;
  rangeKids = children.size();
  const size_t LL = static_cast<size_t>(L) * L;
  rangeBase.assign(LL, 0.0);
  rangeOk.assign(LL, 0);
  rangeCov.assign(LL, 0);
  rangeChoice.assign(LL * rangeKids, 0);
  runBest.resize(rangeKids);
  runLayer.resize(rangeKids);
  for (int lo = 0; lo < L; ++lo) {
    for (size_t k = 0; k < rangeKids; ++k) {
      runBest[k] = kInf;
      runLayer[k] = 0;
    }
    for (int hi = lo; hi < L; ++hi) {
      size_t rs = static_cast<size_t>(lo) * L + hi;
      double total = spanCost(x, y, lo, hi);
      bool feasible = true;
      int *choice = rangeKids ? &rangeChoice[rs * rangeKids] : nullptr;
      uint64_t cov = 0;
      for (size_t k = 0; k < rangeKids; ++k) {
        const double d = dpAt(children[k], hi);
        if (d < kInf && d < runBest[k]) {
          runBest[k] = d;
          runLayer[k] = hi;
        }
      }
      for (size_t k = 0; k < rangeKids; ++k) {
        if (runBest[k] >= kInf) {
          feasible = false;
          break;
        }
        total += runBest[k];
        choice[k] = runLayer[k];
        cov |= uint64_t(1) << runLayer[k];
      }
      rangeBase[rs] = total;
      rangeOk[rs] = feasible;
      rangeCov[rs] = cov;
    }
  }
  rangeOrder.clear();
  for (int rs = 0; rs < static_cast<int>(LL); ++rs) {
    if (rangeOk[rs]) {
      rangeOrder.push_back(rs);
    }
  }
  // stable insertion sort by base (at most L (L + 1) / 2 ranges): std::stable_sort's order. Part 264 timed three
  // orderings on 38377 dumped instances (gr/gpu/la_metal_bench.mm, LA_ORDER): insertion 0.753 s, std::stable_sort
  // 0.770 s, a heap popped only as far as each parent layer reads 0.828 s.
  sortByBase(rangeOrder, rangeBase);
}

// layerAssignDPLambdaResolveNode: the body of the helper resolveNode of layerAssignDP.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> auto layerAssignDPLambdaResolveNode(T0 &nodePinRange, T1 &L, T2 &kInf, T3 &vdCache, T4 &vdTerm, T5 &vdCount, T6 &vdReady, T7 &vdNonneg, T8 &vdFill, T9 &rangeNode, T10 &rangeKids, T11 &rangeBase, T12 &rangeChoice, T13 &rangeCov, T14 &rangeOrder, T15 &fillRanges, int u, int x, int y, int ref, const LayerAssignDPIntSpan &children, double &outTotal, Range &outRange, std::vector<int> &outChoice) -> bool {
  if (vdCache && !vdReady[u]) {
    vdFill(u, x, y);
  }
  if (rangeNode != u) {
    fillRanges(u, x, y, children);
  }
  outTotal = kInf;
  bool any = false;
  int bestRs = -1;
  int loMax = ref, hiMin = ref;
  if (nodePinRange && (*nodePinRange)[u].first >= 0) {
    loMax = std::min(loMax, (*nodePinRange)[u].first);
    hiMin = std::max(hiMin, (*nodePinRange)[u].second);
  }
  const bool stop = !vdCache || vdNonneg[u];
  for (int rs : rangeOrder) {
    const int lo = rs / L, hi = rs % L;
    if (lo > loMax || hi < hiMin) {
      continue;
    }
    any = true;
    if (stop && rangeBase[rs] > outTotal) {
      break;
    }
    double total = rangeBase[rs];
    // pd33route: the stack's via demand (PD33ROUTE_VIA_DEMAND), priced
    // like a wire tile (nthuCost): every layer z in [max(lo, 1), hi)
    // that no edge at this node covers -- the parent edge (ref, except
    // at the root, whose ref is virtual) or a child's chosen layer --
    // charges its two layer-z edges at (x, y). The children choose
    // first, independently; the term then prices that choice.
    if (vdCache) {
      for (int z = std::max(lo, 1); z < hi; ++z) {
        if ((u != 0 && z == ref) || ((rangeCov[rs] >> z) & 1u)) {
          continue;
        }
        size_t slot = static_cast<size_t>(u) * L + z;
        for (int k = 0; k < vdCount[slot]; ++k) {
          total += vdTerm[slot][k].first * vdTerm[slot][k].second;
        }
      }
    }
    if (total < outTotal || (bestRs >= 0 && total == outTotal && rs < bestRs)) {
      outTotal = total;
      bestRs = rs;
    }
  }
  if (bestRs >= 0) {
    outRange = {bestRs / L, bestRs % L};
    const int *choice = rangeKids ? &rangeChoice[static_cast<size_t>(bestRs) * rangeKids] : nullptr;
    outChoice.assign(choice, choice + rangeKids);
  }
  return any;
}

// layerAssignDP, part 8: the next statements of the test
template <class T0, class T1, class T2> void layerAssignDPPart8(T0 &t, T1 &sc, T2 &L) {
  sc.choiceOff.assign(t.edges.size(), 0);
  sc.choiceFlat.clear();
  sc.rangeTable.assign(t.edges.size() * static_cast<size_t>(L), Range{0, 0});
}

// layerAssignDP, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void layerAssignDPPart9(T0 &t, T1 &sc, T2 &parentEdge, T3 &order, T4 &childOfNode, T5 &L, T6 &kInf, T7 &wireCostForEdge, T8 &dpAt, T9 &resolveNode, T10 &choice) {
  for (auto it = order.rbegin(); it != order.rend(); ++it) {
    int u = *it;
    int pe = parentEdge[u];
    if (pe < 0) {
      continue; // root -- resolved after this loop
    }
    const LayerAssignDPIntSpan children = childOfNode(u);
    sc.choiceOff[pe] = static_cast<int>(sc.choiceFlat.size());
    sc.choiceFlat.resize(sc.choiceFlat.size() + static_cast<size_t>(L) * children.size(), 0);

    for (int l = 0; l < L; ++l) {
      double base = wireCostForEdge(pe, l);
      if (base >= kInf) {
        continue;
      }
      double nodeTotal;
      Range range;
      choice.clear();
      if (!resolveNode(u, t.nodes[u].x, t.nodes[u].y, l, children, nodeTotal, range, choice)) {
        continue; // no via-stack range covers every child at this parent layer
      }
      dpAt(pe, l) = base + nodeTotal;
      sc.rangeTable[static_cast<size_t>(pe) * L + l] = range;
      std::copy(choice.begin(), choice.end(), sc.choiceFlat.begin() + sc.choiceOff[pe] + l * children.size());
    }
  }
}

// layerAssignDP, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void layerAssignDPPart10(T0 &t, T1 &L, T2 &resolveNode, T3 &choice, T4 &rootChildren, T5 &bestRootCost, T6 &bestRootLayer, T7 &bestRootRange, T8 &bestRootChoice) {
  bestRootChoice.assign(rootChildren.size(), 0);
  for (int r = 0; r < L; ++r) {
    double total;
    Range range;
    choice.clear();
    if (!resolveNode(0, t.nodes[0].x, t.nodes[0].y, r, rootChildren, total, range, choice)) {
      continue;
    }
    if (total < bestRootCost) {
      bestRootCost = total;
      bestRootLayer = r;
      bestRootRange = range;
      bestRootChoice.assign(choice.begin(), choice.end());
    }
  }
}

// layerAssignDP, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3> void layerAssignDPPart11(T0 &rootLayer, T1 &nodeStackRange, T2 &bestRootLayer, T3 &bestRootRange) {
  rootLayer = bestRootLayer;
  nodeStackRange[0] = bestRootRange;
}

// layerAssignDP, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void layerAssignDPPart12(T0 &t, T1 &edgeLayer, T2 &nodeStackRange, T3 &sc, T4 &parentEdge, T5 &childOfNode, T6 &L, T7 &rootChildren, T8 &bestRootChoice, T9 &stack) {
  stack.clear();
  for (size_t k = 0; k < rootChildren.size(); ++k) {
    int ce = rootChildren[k];
    edgeLayer[ce] = bestRootChoice[k];
    stack.push_back(ce);
  }
  while (!stack.empty()) {
    int e = stack.back();
    stack.pop_back();
    int l = edgeLayer[e];
    int u = (parentEdge[t.edges[e].a] == e) ? t.edges[e].a : t.edges[e].b;
    nodeStackRange[u] = sc.rangeTable[static_cast<size_t>(e) * L + l];
    const LayerAssignDPIntSpan children = childOfNode(u);
    for (size_t k = 0; k < children.size(); ++k) {
      int ce = children[k];
      edgeLayer[ce] = sc.choiceFlat[sc.choiceOff[e] + l * children.size() + k];
      stack.push_back(ce);
    }
  }
}

// layerAssignDP, part 13: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void layerAssignDPPart13(T0 &t, T1 &edgeLayer, T2 &rootLayer, T3 &nodeStackRange, T4 &nthuCost, T5 &nodePinRange, T6 &n, T7 &laDumpThis, T8 &laDumpT0, T9 &L, T10 &kInf, T11 &wireCostForEdge, T12 &vdCache, T13 &vdTerm, T14 &vdCount, T15 &vdReady, T16 &vdFill, T17 &bestRootCost) {
  if (laDumpThis) { // Part 263 (trace only): the instance, priced again from the same (unchanged) usage
    const long long ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - laDumpT0).count();
    const int m = static_cast<int>(t.edges.size());
    const double viaUnit = nthuCost ? (gScore.on ? gScore.unitVia : 1.0) : -1.0; // -1: usage-priced vias (not dumped)
    std::vector<double> W(static_cast<size_t>(m) * L);
    for (int e = 0; e < m; ++e) {
      for (int l = 0; l < L; ++l) {
        W[static_cast<size_t>(e) * L + l] = wireCostForEdge(e, l);
      }
    }
    if (vdCache) {
      for (int u = 0; u < n; ++u) {
        if (!vdReady[u]) {
          vdFill(u, t.nodes[u].x, t.nodes[u].y);
        }
      }
    }
    const long long k = gLaDump.written.fetch_add(1, std::memory_order_relaxed);
    std::ofstream f(gLaDump.prefix + "." + std::to_string(k) + ".bin", std::ios::binary);
    auto i32 = [&](int32_t v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
    auto f64 = [&](double v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
    i32(0x3144414C); // "LAD1"
    i32(L);
    i32(n);
    i32(m);
    i32((vdCache ? 1 : 0) | (nodePinRange ? 2 : 0));
    f64(viaUnit);
    f64(kInf);
    for (int u = 0; u < n; ++u) {
      i32(t.nodes[u].x);
      i32(t.nodes[u].y);
      i32(nodePinRange ? (*nodePinRange)[u].first : -1);
      i32(nodePinRange ? (*nodePinRange)[u].second : -1);
    }
    for (int e = 0; e < m; ++e) {
      i32(t.edges[e].a);
      i32(t.edges[e].b);
      i32(t.edges[e].horizontal ? 1 : 0);
    }
    for (double w : W) {
      f64(w);
    }
    if (vdCache) {
      for (int u = 0; u < n; ++u) {
        for (int z = 0; z < L; ++z) {
          const size_t slot = static_cast<size_t>(u) * L + z;
          const int c = z == 0 ? 0 : vdCount[slot];
          i32(c);
          for (int j = 0; j < 2; ++j) {
            f64(j < c ? vdTerm[slot][j].first : 0.0);
            f64(j < c ? vdTerm[slot][j].second : 0.0);
          }
        }
      }
    }
    i32(rootLayer);
    f64(bestRootCost);
    for (int e = 0; e < m; ++e) {
      i32(edgeLayer[e]);
    }
    for (int u = 0; u < n; ++u) {
      i32(nodeStackRange[u].first);
      i32(nodeStackRange[u].second);
    }
    f.write(reinterpret_cast<const char *>(&ns), sizeof ns);
  }
}

bool layerAssignDP(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu,
                    const std::vector<int> &viaCap, const RealLayerPlan &lp, int width,
                    const NetTree &t, std::vector<int> &edgeLayer, int &rootLayer,
                    std::vector<std::pair<int, int>> &nodeStackRange, double viaWeight = 1.0,
                    const std::vector<double> *historyVia = nullptr,
                    const std::vector<double> *historyWireH = nullptr,
                    const std::vector<double> *historyWireV = nullptr, bool nthuCost = false,
                    const std::vector<std::pair<int, int>> *nodePinRange = nullptr) {
  int n = static_cast<int>(t.nodes.size());
  layerAssignDPPart1(t, edgeLayer, rootLayer, nodeStackRange, n);
  if (t.edges.empty()) {
    return true; // single-tile net -- nothing to assign
  }
  const bool laDumpThis = gLaDump.every > 0 && gLaDump.seen.fetch_add(1, std::memory_order_relaxed) % gLaDump.every == 0;
  const auto laDumpT0 = laDumpThis ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
  static thread_local LayerAssignDPLaScratch sc;
  std::vector<int> &parentEdge = sc.parentEdge;
  layerAssignDPPart2(n, parentEdge);
  std::vector<char> &visited = sc.visited;
  layerAssignDPPart3(n, visited);
  std::vector<int> &q = sc.q;
  layerAssignDPPart4(t, parentEdge, visited, q);
  if (static_cast<int>(q.size()) != n) {
    return false; // buildNetTree should already guarantee this never fires
  }
  const std::vector<int> &order = q; // the BFS order (what `order` collected)
  layerAssignDPPart5(t, n, sc, parentEdge);
  auto childOfNode = [&](int v) {
    return LayerAssignDPIntSpan{sc.childList.data() + sc.childStart[v], static_cast<size_t>(sc.childStart[v + 1] - sc.childStart[v])};
  };
  int L = g.nLayers;
  const double kInf = std::numeric_limits<double>::max() / 4;
  auto wireCostForEdge = [&](int ei, int l) -> double { return layerAssignDPLambdaWireCostForEdge(g, ru, lp, width, t, historyWireH, historyWireV, nthuCost, L, kInf, ei, l); };
  auto spanCost = [&](int x, int y, int lo, int hi) -> double { return layerAssignDPLambdaSpanCost(g, rvu, viaCap, viaWeight, historyVia, nthuCost, x, y, lo, hi); };
  std::vector<double> &dp_ = sc.dp;
  layerAssignDPPart6(t, L, kInf, dp_);
  auto dpAt = [&](int e, int l) -> double & { return dp_[static_cast<size_t>(e) * L + l]; };
  const bool vdCache = nthuCost && gViaDemand.on;
  std::vector<std::array<std::pair<double, double>, 2>> &vdTerm = sc.vdTerm;
  std::vector<uint8_t> &vdCount = sc.vdCount;
  std::vector<char> &vdReady = sc.vdReady;
  std::vector<char> &vdNonneg = sc.vdNonneg; // Part 264: every term's product at the node is >= 0
  layerAssignDPPart7(n, L, vdCache, vdTerm, vdCount, vdReady, vdNonneg);
  auto vdFill = [&](int u, int x, int y) { return layerAssignDPLambdaVdFill(g, ru, historyWireH, historyWireV, L, vdTerm, vdCount, vdReady, vdNonneg, u, x, y); };
  int rangeNode = -1;
  size_t rangeKids = 0;
  std::vector<double> &rangeBase = sc.rangeBase;
  std::vector<char> &rangeOk = sc.rangeOk;
  std::vector<int> &rangeChoice = sc.rangeChoice;
  std::vector<uint64_t> &rangeCov = sc.rangeCov;
  std::vector<int> &rangeOrder = sc.rangeOrder;
  std::vector<double> &runBest = sc.runBest;
  std::vector<int> &runLayer = sc.runLayer;
  auto fillRanges = [&](int u, int x, int y, const LayerAssignDPIntSpan &children) { return layerAssignDPLambdaFillRanges(L, kInf, spanCost, dpAt, rangeNode, rangeKids, rangeBase, rangeOk, rangeChoice, rangeCov, rangeOrder, runBest, runLayer, u, x, y, children); };
  auto resolveNode = [&](int u, int x, int y, int ref, const LayerAssignDPIntSpan &children, double &outTotal, Range &outRange, std::vector<int> &outChoice) -> bool { return layerAssignDPLambdaResolveNode(nodePinRange, L, kInf, vdCache, vdTerm, vdCount, vdReady, vdNonneg, vdFill, rangeNode, rangeKids, rangeBase, rangeChoice, rangeCov, rangeOrder, fillRanges, u, x, y, ref, children, outTotal, outRange, outChoice); };
  layerAssignDPPart8(t, sc, L);
  std::vector<int> &choice = sc.choiceTmp;
  layerAssignDPPart9(t, sc, parentEdge, order, childOfNode, L, kInf, wireCostForEdge, dpAt, resolveNode, choice);
  const LayerAssignDPIntSpan rootChildren = childOfNode(0);
  double bestRootCost = kInf;
  int bestRootLayer = 0;
  Range bestRootRange{0, 0};
  std::vector<int> &bestRootChoice = sc.bestRootChoice;
  layerAssignDPPart10(t, L, resolveNode, choice, rootChildren, bestRootCost, bestRootLayer, bestRootRange, bestRootChoice);
  if (bestRootCost >= kInf) {
    return false; // every real layer pair has finite via cost -- defensive only
  }
  layerAssignDPPart11(rootLayer, nodeStackRange, bestRootLayer, bestRootRange);
  std::vector<int> &stack = sc.stack;
  layerAssignDPPart12(t, edgeLayer, nodeStackRange, sc, parentEdge, childOfNode, L, rootChildren, bestRootChoice, stack);
  layerAssignDPPart13(t, edgeLayer, rootLayer, nodeStackRange, nthuCost, nodePinRange, n, laDumpThis, laDumpT0, L, kInf, wireCostForEdge, vdCache, vdTerm, vdCount, vdReady, vdFill, bestRootCost);
  return true;
}

// Commits the DP's own chosen layers: rebuilds rn.segs entirely from the
// reconstructed tree (replacing whatever it held going in), charges real
// wire usage for every edge, and emits + charges exactly one via chain
// per node, spanning that node's own resolved stack range
// (`nodeStackRange`, from `layerAssignDP` above) -- skipped entirely
// when a node's range is empty (every edge there already agrees).
// `charge`, this file's own new parameter (nullptr default preserves every
// pre-existing self-test call site's own behavior), logs every increment
// made here so the negotiation loop can undo/redo this exact commit later
// without a geometry re-walk -- see NetCharge's own comment above.
void commitNetTree(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, int width,
                    const NetTree &t, const std::vector<int> &edgeLayer,
                    const std::vector<std::pair<int, int>> &nodeStackRange, RoutedNet &rn,
                    NetCharge *charge = nullptr) {
  std::vector<Seg> segs;
  for (size_t ei = 0; ei < t.edges.size(); ++ei) {
    const NetTree::Edge &e = t.edges[ei];
    int l = edgeLayer[ei];
    int amount = width + g.minSpacing[l];
    for (int c = e.lo; c < e.hi; ++c) {
      size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
      if (e.horizontal) {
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
    }
    if (e.horizontal) {
      segs.push_back({e.lo, e.cross, l, e.hi, e.cross, l});
    } else {
      segs.push_back({e.cross, e.lo, l, e.cross, e.hi, l});
    }
  }

  for (size_t u = 0; u < t.nodes.size(); ++u) {
    int lo = nodeStackRange[u].first, hi = nodeStackRange[u].second;
    if (lo >= hi) {
      continue; // every edge at this node already agrees -- no stack needed
    }
    int x = t.nodes[u].x, y = t.nodes[u].y;
    for (int l = lo; l < hi; ++l) {
      size_t idx = viaIndex(g, x, y, l);
      rvu.usage[idx] += 1;
      if (charge) {
        charge->rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
      segs.push_back({x, y, l, x, y, l + 1});
    }
  }

  rn.segs = std::move(segs);
}

// Assigns one real layer to an already-merged straight-leg Seg (every wire
// Seg in this file's whole lineage already spans a full leg, not a unit
// tile-edge -- confirmed via commitPath's and commitCandidate's own merge-
// adjacent-same-direction-steps logic -- so this assigns one real layer
// per leg, matching the granularity every prior real-layer router in this
// project already uses). Picks, among the direction-matching real-layer
// candidates, the one with the lowest usage-over-capacity ratio summed
// over every unit tile-edge the leg covers -- then charges every one of
// those covered edges into `ru`, not just the first. Deliberately simpler
// than this file's own (permanently degenerate, single-candidate in this
// lineage) bestHLayer/bestVLayer: a plain usage/capacity ratio, no
// negotiated pricing, is the right amount of mechanism for a single-pass
// greedy fill -- see the file header for why a full parallel real-layer
// negotiation loop is out of scope for this generation.
void assignSegmentLayer(const RoutingGrid &g, RealUsage &ru, const RealLayerPlan &lp,
                         int width, Seg &s) {
  bool horizontal = s.y1 == s.y2;
  const std::vector<int> &candidates = horizontal ? lp.hLayers : lp.vLayers;
  int a = horizontal ? std::min(s.x1, s.x2) : std::min(s.y1, s.y2);
  int b = horizontal ? std::max(s.x1, s.x2) : std::max(s.y1, s.y2);
  int cross = horizontal ? s.y1 : s.x1;

  int best = candidates.front();
  double bestCost = std::numeric_limits<double>::max();
  for (int l : candidates) {
    int amount = width + g.minSpacing[l];
    long long usage = 0, cap = 0;
    for (int t = a; t < b; ++t) {
      size_t idx = horizontal ? g.hIndex(t, cross, l) : g.vIndex(cross, t, l);
      usage += (horizontal ? ru.h[idx] : ru.v[idx]) + amount;
      cap += std::max(1, horizontal ? g.hcap[idx] : g.vcap[idx]);
    }
    double cost = static_cast<double>(usage) / static_cast<double>(cap);
    if (cost < bestCost) {
      bestCost = cost;
      best = l;
    }
  }

  int amount = width + g.minSpacing[best];
  for (int t = a; t < b; ++t) {
    size_t idx = horizontal ? g.hIndex(t, cross, best) : g.vIndex(cross, t, best);
    if (horizontal) {
      ru.h[idx] += amount;
    } else {
      ru.v[idx] += amount;
    }
  }
  s.l1 = s.l2 = best;
}

// Bug found and fixed during this generation's own real-benchmark
// verification: the first version of stitchViasForNet only grouped by
// *segment endpoints*, but MSMV's whole defining mechanism (see
// fr1route.cpp's/vroute.cpp's header) is attaching a net's growing wire
// to any point on its own already-committed wire, mid-span, not just at
// the two ends of some other tree edge. Once a majority of nets escalate
// to the slow/MSMV tier (75993 of 176716 on adaptec1), a huge number of
// real layer mismatches happen exactly at these mid-span attachment
// points, which the endpoint-only version silently never saw -- gr_verify
// caught this as "route is in more than one piece" on thousands of real
// nets (5974 on adaptec1) even after the pin-access fix resolved the
// separate incomplete-nets bug. `coverageAt` below fixes this by
// recording every real layer present at *every unit tile* a Seg's full
// span covers, not just its two endpoints -- exactly matching how
// gr_verify's own connectivity check (and the real physical wire) treats
// two same-layer segments sharing any tile as already connected there,
// and two different-layer segments sharing a tile as needing a real via.
std::map<std::pair<int, int>, std::set<int>> coverageAt(const std::vector<Seg> &segs) {
  std::map<std::pair<int, int>, std::set<int>> cov;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      // A via: a single point, present at both layers it bridges.
      cov[{s.x1, s.y1}].insert(s.l1);
      cov[{s.x1, s.y1}].insert(s.l2);
      continue;
    }
    if (s.x1 == s.x2) {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        cov[{s.x1, y}].insert(s.l1);
      }
    } else {
      for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
        cov[{x, s.y1}].insert(s.l1);
      }
    }
  }
  return cov;
}

// After every Seg in a net has a real layer, physically stitch together
// any tile where two legs (or a leg and a mid-span MSMV attachment)
// occupy the same (x,y) on different real layers -- a separate,
// unoptimized connectivity pass (via cost/capacity is not charged or
// optimized in this generation, see the file header). For every tile
// with more than one distinct layer present, picks the minimum as the
// reference layer and appends a chain of unit via Segs stepping from the
// reference to every other distinct layer present, one real layer at a
// time -- transitively connecting everything at that tile through the
// reference layer.
void stitchViasForNet(RoutedNet &rn) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (auto &entry : cov) {
    if (entry.second.size() < 2) {
      continue; // every leg at this tile already agrees -- nothing to stitch
    }
    std::vector<int> layers(entry.second.begin(), entry.second.end()); // std::set: already sorted
    int ref = layers.front();
    int x = entry.first.first, y = entry.first.second;
    for (size_t i = 1; i < layers.size(); ++i) {
      for (int l = ref; l < layers[i]; ++l) {
        vias.push_back({x, y, l, x, y, l + 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// Bug found and fixed during this generation's own real-benchmark
// verification, not caught by any hand-built self-test until one was
// added specifically to catch it (see testPinAccessLayerIsAlwaysReached):
// gr_verify (matching eval2008.pl's own real scoring -- gr_verify.cpp's
// own comment: "The route must reach the pin's exact declared layer, not
// merely its tile on some other layer") requires a net's route to touch
// each pin's exact (x, y, layer) triple, not just its tile on any layer.
// fr1route through fr4route's uniform single-layer output happened to
// satisfy this by coincidence -- these benchmarks apparently declare
// most/all pins on layer index 0 -- masking the gap entirely; this file's
// own greedy layer choice, once wires genuinely spread across multiple
// real layers, broke it at massive scale (98% of adaptec1's routed nets
// came back "incomplete" before this fix). assignSegmentLayer/
// stitchViasForNet only ever reason about the *tree's own* internal
// layer choices -- neither one knows where a net's real pins declared
// they must be reached, because RoutedNet::pts never retained pin layers
// in the first place (route()'s own net-construction loop only ever kept
// {x, y}). This pass re-derives that requirement directly from
// `rn.net->pins` (untouched by anything upstream, including
// Steinerization, which only ever appends new points and never touches
// an original pin's own (x, y)) rather than threading pin layers through
// the whole Steinerization pipeline. Must run after stitchViasForNet (and
// re-derive coverage fresh, including its new vias), so a pin's own tile
// is checked against the single, fully-connected layer set
// stitchViasForNet already established there -- not a stale or partial
// view of it.
void stitchPinAccessForNet(RoutedNet &rn) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (const Pin &p : rn.net->pins) {
    auto it = cov.find({p.x, p.y});
    if (it == cov.end() || it->second.empty()) {
      continue; // the tree already spans every pin's (x,y) by construction
    }
    if (it->second.count(p.layer)) {
      continue; // already reached
    }
    int have = *it->second.begin(); // any layer already connected at this tile
    if (p.layer > have) {
      for (int l = have; l < p.layer; ++l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l + 1});
      }
    } else {
      for (int l = have; l > p.layer; --l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l - 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// Bug found (a third one) during this generation's own real-benchmark
// verification: eval2008.pl's own scorer treats any segment whose two
// endpoints match exactly, on the same layer -- (x,y,l)-(x,y,l) -- as a
// hard error ("null route"). route()'s own inherited candidate-commit
// code (commitCandidate, this file's own priceCandidate/commitCandidate,
// unchanged since vroute.cpp) emits exactly this whenever an L/Z-shape
// candidate's own leg happens to be zero-length (its two endpoints
// already share that axis coordinate) -- `segs.push_back({leg.a,
// leg.cross, l, leg.b, leg.cross, l})` with leg.a==leg.b. This has been
// present, silently, in every router in this whole lineage since it was
// first written -- confirmed byte-for-byte identical in fr4route's own
// earlier real adaptec1 output (net n7807 alone had over 200 of them).
// It was never caught because gr_verify doesn't flag it and eval2008.pl
// was never run against any 2D-collapsed generation's raw single-layer
// output before this one. A zero-length segment contributes nothing to
// real wirelength or overflow either way, so dropping it changes no
// measured behavior -- it only removes dead output eval2008.pl is
// stricter about than gr_verify. Rather than patch multiple frozen,
// inherited emission sites (commitCandidate, commitPath, routeGiantNet),
// this generation -- already doing substantial segment post-processing
// -- filters every one out before layer assignment even runs.
void dropDegenerateSegs(RoutedNet &rn) {
  rn.segs.erase(std::remove_if(rn.segs.begin(), rn.segs.end(),
                                [](const Seg &s) {
                                  return s.x1 == s.x2 && s.y1 == s.y2 && s.l1 == s.l2;
                                }),
                rn.segs.end());
}

// This file's own new mechanism: identical to the inherited
// stitchPinAccessForNet above (a pin's own required layer is a fixed
// constraint, not a DP variable -- see the file header), except it also
// charges the new RealViaUsage for every via step it inserts, previously
// entirely uncharged even though via capacity is now modeled everywhere
// else. Kept as a separate function, rather than a flag on the original,
// so NV2ROUTE_VIA_AWARE=0's fallback path stays a byte-for-byte
// reproduction of fr5route's own uncharged behavior. `charge` (nullptr
// default) logs every rvu increment here too -- easy to forget, since it's
// charged outside commitNetTree proper; testChargeLogRoundTripIsExact
// exists specifically to catch a miss here.
void stitchPinAccessForNetChargingVias(const RoutingGrid &g, RealViaUsage &rvu, RoutedNet &rn,
                                        NetCharge *charge = nullptr) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (const Pin &p : rn.net->pins) {
    auto it = cov.find({p.x, p.y});
    if (it == cov.end() || it->second.empty()) {
      continue;
    }
    if (it->second.count(p.layer)) {
      continue;
    }
    int have = *it->second.begin();
    int lo = std::min(have, p.layer), hi = std::max(have, p.layer);
    for (int l = lo; l < hi; ++l) {
      size_t idx = viaIndex(g, p.x, p.y, l);
      rvu.usage[idx] += 1;
      if (charge) {
        charge->rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
    }
    if (p.layer > have) {
      for (int l = have; l < p.layer; ++l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l + 1});
      }
    } else {
      for (int l = have; l > p.layer; --l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l - 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: the negotiation loop itself. Three small
// helpers first, each a direct port of a kroute.cpp counterpart (named in
// each one's own comment), generalized from kroute's separate H/V wire-edge
// arrays to this file's own combined "wire index + via index" charge log.
// ---------------------------------------------------------------------------

// Overflow summed over the union of two charge logs' own touched indices --
// kroute.cpp's own overflowOverUnion, ported. Deduplicates first (a
// resource touched by both `a` and `b` is counted once), so the caller is
// free to pass the same charge for both arguments (as the negotiation loop
// does for its own "before" measurement) without double-counting.
//
// `includeVia` (default true, preserving every pre-existing call site's own
// behavior): whether via-site usage-over-viaCap counts toward the total.
// Confirmed by reading gr_verify.cpp's own totalOverflow computation
// (gr_verify.cpp's own `scan` calls, husage/g.hcap and vusage/g.vcap only)
// -- the real ISPD scoring charges overflow against wire edges only; via
// sites are never a capacitied resource in the actual metric. `viaCap`
// here has always been this project's own internal heuristic (inherited
// from mroute, unchanged since fr6route) for steering the DP's cost
// function away from busy via sites, not a real constraint. The
// negotiation loop's own accept/revert decision passes false, so it judges
// outcomes by the metric that is actually scored; this function's own
// general-purpose default stays true so it remains reusable wherever via
// congestion genuinely is the thing being measured (as in this file's own
// testSupervisedRevertPrimitivesDetectAndUndoAWorseningMove).
long long localOverflow(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                         const std::vector<int> &viaCap, const NetCharge &a, const NetCharge &b,
                         bool includeVia = true) {
  std::set<size_t> hSeen, vSeen, rvuSeen;
  auto addRu = [&](const NetCharge &c) {
    for (const ChargeEntry &e : c.ruH) {
      hSeen.insert(e.idx);
    }
    for (const ChargeEntry &e : c.ruV) {
      vSeen.insert(e.idx);
    }
  };
  addRu(a);
  addRu(b);
  if (includeVia) {
    for (size_t idx : a.rvuIdx) {
      rvuSeen.insert(idx);
    }
    for (size_t idx : b.rvuIdx) {
      rvuSeen.insert(idx);
    }
  }
  size_t plane = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  long long total = 0;
  // No std::max(1, ...) clamp here, deliberately -- unlike wireCostForEdge's
  // own use of that clamp (protecting a cost *denominator* from division by
  // zero), gr_verify.cpp's own totalOverflow computation (its `scan` calls:
  // `ov = use[i] - cap[i]`) never clamps capacity, so a real declared-zero
  // edge (a preferred-direction zeroing, or a .gr adjustment that reduces
  // capacity to 0) legitimately contributes its full usage as overflow, not
  // usage-1. Clamping here would silently undercount by exactly 1 per such
  // edge relative to the real scored metric -- found via the small (~0.4%)
  // gap between this file's own internal "best round" number and gr_verify's
  // independently-computed real overflow on the same output.
  for (size_t idx : hSeen) {
    total += std::max(0LL, static_cast<long long>(ru.h[idx]) - g.hcap[idx]);
  }
  for (size_t idx : vSeen) {
    total += std::max(0LL, static_cast<long long>(ru.v[idx]) - g.vcap[idx]);
  }
  for (size_t idx : rvuSeen) {
    int l = static_cast<int>(idx / plane);
    int cap = (l >= 0 && l < static_cast<int>(viaCap.size())) ? viaCap[l] : 1;
    total += std::max(0LL, static_cast<long long>(rvu.usage[idx]) - std::max(1, cap));
  }
  return total;
}

// Whether a net's own currently-charged resources are, right now, over
// capacity anywhere -- kroute.cpp's own netOverflowed, ported: O(that net's
// own charged cells), never a grid scan, so candidate selection stays cheap
// regardless of grid size. Deliberately keeps checking via sites against
// `viaCap` even though it is only a heuristic, not a real scored capacity
// (see localOverflow's own comment): this function only decides who is
// *eligible* for reprocessing, not whether a reprocessing attempt is kept,
// and a net sitting at a heavily-used via site is exactly the net whose own
// choice might change once historyVia (also driven by this same heuristic)
// has grown -- casting that wider net costs nothing but a cheap reprocessing
// attempt, which the real-overflow-only accept/revert step below will
// reject if it doesn't actually help.
bool netOverflowedVia(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                       const std::vector<int> &viaCap, const NetCharge &c) {
  // No std::max(1, ...) clamp on wire capacity here either -- same reason
  // as localOverflow's own comment: gr_verify's real definition never
  // clamps, and a genuinely zero-capacity edge with nonzero usage is a
  // real overflow, worth flagging as a reprocessing candidate.
  for (const ChargeEntry &e : c.ruH) {
    if (ru.h[e.idx] > g.hcap[e.idx]) {
      return true;
    }
  }
  for (const ChargeEntry &e : c.ruV) {
    if (ru.v[e.idx] > g.vcap[e.idx]) {
      return true;
    }
  }
  size_t plane = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  for (size_t idx : c.rvuIdx) {
    int l = static_cast<int>(idx / plane);
    int cap = (l >= 0 && l < static_cast<int>(viaCap.size())) ? viaCap[l] : 1;
    if (rvu.usage[idx] > std::max(1, cap)) {
      return true;
    }
  }
  return false;
}

// pd3route: netOverflowedVia without the via-site check (kNthu mode).
bool netOverflowedWire(const RoutingGrid &g, const RealUsage &ru, const NetCharge &c) {
  for (const ChargeEntry &e : c.ruH) {
    if (ru.h[e.idx] > g.hcap[e.idx]) {
      return true;
    }
  }
  for (const ChargeEntry &e : c.ruV) {
    if (ru.v[e.idx] > g.vcap[e.idx]) {
      return true;
    }
  }
  return false;
}

// Whole-grid total overflow -- kroute.cpp's own totalOverflow, generalized
// with the same `includeVia` escape hatch as localOverflow above (default
// true for general-purpose reuse; the negotiation loop's own round-boundary
// bookkeeping passes false so bestRound/convergence/patience all track the
// real, wire-only scored metric gr_verify reports, not a combined metric
// inflated by via sites that were never a real capacity to begin with).
long long totalRealOverflow(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                             const std::vector<int> &viaCap, bool includeVia = true) {
  long long total = 0;
  // No clamp -- see localOverflow's own comment.
  for (size_t i = 0; i < ru.h.size(); ++i) {
    total += std::max(0LL, static_cast<long long>(ru.h[i]) - g.hcap[i]);
  }
  for (size_t i = 0; i < ru.v.size(); ++i) {
    total += std::max(0LL, static_cast<long long>(ru.v[i]) - g.vcap[i]);
  }
  if (includeVia) {
    for (int l = 0; l < static_cast<int>(viaCap.size()); ++l) {
      int cap = std::max(1, viaCap[l]);
      for (int y = 0; y < g.ny; ++y) {
        for (int x = 0; x < g.nx; ++x) {
          total += std::max(0LL, static_cast<long long>(rvu.usage[viaIndex(g, x, y, l)]) - cap);
        }
      }
    }
  }
  return total;
}
