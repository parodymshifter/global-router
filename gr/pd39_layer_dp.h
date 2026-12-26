// pd39_layer_dp.h -- layer assignment's dynamic program over a net's tree (layerAssignDP), one struct since Part 293. Included once, by
// pd39_core16.h; not a standalone header: it uses the types the code before it declares.
#pragma once

#include "pd39_la_dump.h" // Part 291: the instance dump

/// One tile edge a wire would cross, as the cost sees it.
struct LayerTile {
  bool horizontal; ///< horizontal: its direction
  int at;          ///< where it is at: its column (horizontal) or row
  size_t idx;      ///< idx: its index on the layer asked about
  long long use;   ///< its usage with the wire added
  double hist;     ///< its wire history (1 without one)
};

/// The root's cheapest layer.
struct LayerRootPick {
  double cost = 0;   ///< the whole tree's cost
  int layer = 0;     ///< the root's reference layer
  Range range{0, 0}; ///< the root's via stack
};

/// One run of the dynamic program: its inputs, and its tables in the thread's scratch. Rooted at node 0; see the comment above
/// kLaOverflowPenalty for what the tables hold.
struct LayerDp {
  static constexpr double kInf = std::numeric_limits<double>::max() / 4; ///< infinity (kInf): no such assignment

  const RoutingGrid &g;                                ///< the grid
  const RealUsage &ru;                                 ///< ru: wire usage per layer
  const RealViaUsage &rvu;                             ///< rvu: via usage
  const std::vector<int> &viaCap;                      ///< via capacity per layer pair
  const RealLayerPlan &lp;                             ///< lp: the layers of each direction
  int width;                                           ///< the net's wire width
  const NetTree &t;                                    ///< the net's tree
  double viaWeight;                                    ///< the via cost's factor (usage-priced vias)
  const std::vector<double> *historyVia;               ///< via history, or null
  const std::vector<double> *historyWireH;             ///< horizontal wire history, or null
  const std::vector<double> *historyWireV;             ///< vertical wire history, or null
  bool nthuCost;                                       ///< pd3route's cost: overflow first, vias second
  const std::vector<std::pair<int, int>> *nodePinRange; ///< per node: its pins' lowest and highest layer, or null
  LayerAssignDPLaScratch &sc;                          ///< sc: this thread's scratch tables
  int L;                                               ///< the number of layers
  bool vdCache;                                        ///< via demand cached: whether stacks pay via demand
  int rangeNode = -1;                                  ///< the node sc.ranges is filled for

  /// The children of node v, as edges.
  LayerAssignDPIntSpan childrenOf(int v) const {
    return {sc.childList.data() + sc.childStart[v], static_cast<size_t>(sc.childStart[v + 1] - sc.childStart[v])};
  }

  /// Orders the nodes breadth first from node 0 and notes each one's parent edge; false when the tree is in pieces.
  bool rootTree() {
    sc.parentEdge.assign(t.nodes.size(), -1);
    sc.visited.assign(t.nodes.size(), 0);
    sc.q.assign(1, 0);
    sc.visited[0] = 1;
    for (size_t qi = 0; qi < sc.q.size(); ++qi) {
      const int u = sc.q[qi];
      for (int ei : t.adj[u]) {
        const int v = (t.edges[ei].a == u) ? t.edges[ei].b : t.edges[ei].a;
        if (!sc.visited[v]) {
          sc.visited[v] = 1;
          sc.parentEdge[v] = ei;
          sc.q.push_back(v);
        }
      }
    }
    return sc.q.size() == t.nodes.size();
  }

  /// Lists every node's child edges.
  void listChildren() {
    const int n = static_cast<int>(t.nodes.size());
    sc.childStart.assign(n + 1, 0);
    sc.childList.clear();
    for (int v = 0; v < n; ++v) {
      for (int ei : t.adj[v]) {
        if (ei != sc.parentEdge[v]) {
          sc.childList.push_back(ei);
        }
      }
      sc.childStart[v + 1] = static_cast<int>(sc.childList.size());
    }
  }

  /// Empties the tables.
  void clearTables() {
    const size_t n = t.nodes.size(), slots = t.edges.size() * static_cast<size_t>(L);
    sc.dp.assign(slots, kInf);
    if (vdCache) {
      sc.vdTerm.resize(n * L);
      sc.vdCount.assign(n * L, 0);
      sc.vdReady.assign(n, 0);
      sc.vdNonneg.assign(n, 1); // Part 264: every term's product at the node is >= 0
    }
    sc.choiceOff.assign(t.edges.size(), 0);
    sc.choiceFlat.clear();
    sc.rangeTable.assign(slots, Range{0, 0});
  }

  /// `total` plus one tile's exact marginal score on layer l (pd33route; history still scales it) and, for a critical net, its
  /// delay-weighted wirelength (Part 133) -- by edge ei's own path-aware row when PD39ROUTE_TIMING_TREE gave the net one (Part 227).
  GR_INLINE double addScoredTile(double total, const LayerTile &tile, int ei, int l, int amount) const {
    total += tile.hist * scoreMarginal(g, tile.horizontal, tile.idx, tile.use - amount, amount);
    if (tLayerBias) {
      const long long cap = gScore.capOf(tile.horizontal, tile.idx);
      const double bias = tEdgeRows ? rowBiasAt(tEdgeRows + static_cast<size_t>(ei) * static_cast<size_t>(L), tEdgeRowMax[ei], l,
                                                tile.use, cap)
                                    : layerBiasAt(l, tile.use, cap);
      total += bias * gScore.unitLength * static_cast<double>(tile.horizontal ? gScore.xPitch[tile.at] : gScore.yPitch[tile.at]);
    }
    return total;
  }

  /// pd3route: NTHU-Route 2.0's layer assignment treats wire capacity as a hard constraint (Layerassignment.cpp's DP only descends
  /// into a layer whose 3D edge still has room). Here each tile edge this net would push over its real capacity costs
  /// kLaOverflowPenalty per unit of overflow (times its wire history, so later negotiation rounds still see memory), which
  /// dominates any via count a net can have -- overflow first, vias second, lexicographically. A tile with room costs only
  /// kLaBalance * fill, a tie-break toward emptier layers too small to ever outweigh one via (PD39ROUTE_LA_SOFT changes both prices). Per tile, not averaged over the leg:
  /// one full tile inside a long leg costs as much as a full short leg.
  double hardWireCost(const NetTree::Edge &e, int ei, int l, int amount) const {
    const std::vector<double> *historyWire = e.horizontal ? historyWireH : historyWireV;
    double total = 0.0;
    for (int c = e.lo; c < e.hi; ++c) {
      const size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
      const long long u = (e.horizontal ? ru.h[idx] : ru.v[idx]) + amount;
      const long long capT = e.horizontal ? g.hcap[idx] : g.vcap[idx];
      const double h = historyWire ? (*historyWire)[idx] : 1.0;
      if (gScore.on) {
        total = addScoredTile(total, {e.horizontal, c, idx, u, h}, ei, l, amount);
      } else if (u > capT) {
        total += gLaPrices.overflow * h * static_cast<double>(u - capT);
      } else {
        total += gLaPrices.fill * static_cast<double>(u) / static_cast<double>(std::max<long long>(1, capT));
      }
    }
    return total;
  }

  /// The older cost: the leg's mean fill on layer l times its worst wire history.
  double meanWireCost(const NetTree::Edge &e, int l, int amount) const {
    const std::vector<double> *historyWire = e.horizontal ? historyWireH : historyWireV;
    long long usage = 0, cap = 0;
    double hist = 1.0;
    for (int c = e.lo; c < e.hi; ++c) {
      const size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
      usage += (e.horizontal ? ru.h[idx] : ru.v[idx]) + amount;
      cap += std::max(1, e.horizontal ? g.hcap[idx] : g.vcap[idx]);
      if (historyWire) {
        hist = std::max(hist, (*historyWire)[idx]);
      }
    }
    return hist * static_cast<double>(usage) / static_cast<double>(cap);
  }

  /// The cost of tree edge ei's wire on layer l; kInf on a layer of the other direction.
  double wireCost(int ei, int l) const {
    const NetTree::Edge &e = t.edges[static_cast<size_t>(ei)];
    const std::vector<int> &candidates = e.horizontal ? lp.hLayers : lp.vLayers;
    if (std::find(candidates.begin(), candidates.end(), l) == candidates.end()) {
      return kInf;
    }
    const int amount = width + g.minSpacing[l];
    return nthuCost ? hardWireCost(e, ei, l, amount) : meanWireCost(e, l, amount);
  }

  /// The cost of a via stack over layers lo..hi at tile (x, y). pd3route: ISPD 2008 scoring gives vias no capacity -- a via costs
  /// one unit of wirelength per layer crossed, nothing more -- so NTHU's objective is the via count; this project's via-site
  /// capacity model is not scored and is left out of that cost entirely.
  double stackCost(int x, int y, int lo, int hi) const {
    if (lo >= hi) {
      return 0.0;
    }
    if (nthuCost) {
      return gScore.on ? gScore.unitVia * static_cast<double>(hi - lo) : static_cast<double>(hi - lo);
    }
    double total = 0;
    for (int l = lo; l < hi; ++l) {
      const size_t idx = viaIndex(g, x, y, l);
      const double hist = historyVia ? (*historyVia)[idx] : 1.0;
      total += hist * static_cast<double>(rvu.usage[idx] + 1) / static_cast<double>(std::max(1, viaCap[l]));
    }
    return total * viaWeight;
  }

  /// The two factors of one via-demand charge of `amount` on a tile edge.
  std::pair<double, double> viaTerm(bool h, size_t idx, int amount) const {
    const long long use = (h ? ru.h[idx] : ru.v[idx]) + amount;
    const long long capT = h ? g.hcap[idx] : g.vcap[idx];
    const std::vector<double> *historyWire = h ? historyWireH : historyWireV;
    const double hist = historyWire ? (*historyWire)[idx] : 1.0;
    if (gScore.on) {
      return {hist, scoreMarginal(g, h, idx, use - amount, amount)};
    }
    if (use > capT) {
      return {gLaPrices.overflow * hist, static_cast<double>(use - capT)};
    }
    return {gLaPrices.fill * static_cast<double>(use) / static_cast<double>(std::max<long long>(1, capT)), 1.0};
  }

  /// Fills node u's via-demand terms, every layer's.
  void fillViaTerms(int u) {
    for (int z = 1; z < L; ++z) {
      const size_t slot = static_cast<size_t>(u) * L + z;
      forViaDemandEdges(g, t.nodes[u].x, t.nodes[u].y, z, [&](bool h, size_t idx, int amount) {
        const std::pair<double, double> term = viaTerm(h, idx, amount);
        if (!(term.first * term.second >= 0)) {
          sc.vdNonneg[u] = 0;
        }
        sc.vdTerm[slot][sc.vdCount[slot]++] = term;
      });
    }
    sc.vdReady[u] = 1;
  }

  /// Adds to range rs's cost the via demand of node u's stack [lo, hi] (PD33ROUTE_VIA_DEMAND), priced like a wire tile: every layer
  /// z in [max(lo, 1), hi) that no edge at the node covers -- the parent edge (ref, except at the root, whose ref is virtual) or a
  /// child's chosen layer -- charges its two layer-z edges. The children choose first; the term then prices that choice.
  GR_INLINE double withStackDemand(int u, int ref, int rs, int lo, int hi) const {
    double total = sc.ranges.base[rs];
    const uint64_t cov = sc.ranges.cov[rs];
    for (int z = std::max(lo, 1); z < hi; ++z) {
      if ((u != 0 && z == ref) || ((cov >> z) & 1u)) {
        continue;
      }
      const size_t slot = static_cast<size_t>(u) * L + z;
      for (int k = 0; k < sc.vdCount[slot]; ++k) {
        total += sc.vdTerm[slot][k].first * sc.vdTerm[slot][k].second;
      }
    }
    return total;
  }

  /// Resolves node u: its cheapest stack when its parent edge is on layer ref, and its children's layers; false when no range of layers reaches
  /// the parent's layer and the pins'.
  bool resolve(int u, int ref, const LayerAssignDPIntSpan &children, double &outTotal, Range &outRange, std::vector<int> &outChoice) {
    if (vdCache && !sc.vdReady[u]) {
      fillViaTerms(u);
    }
    if (rangeNode != u) {
      rangeNode = u;
      sc.ranges.fill(L, kInf, children.size(), [&](size_t k, int l) { return sc.dp[static_cast<size_t>(children[k]) * L + l]; },
                     [&](int lo, int hi) { return stackCost(t.nodes[u].x, t.nodes[u].y, lo, hi); });
    }
    int loMax = ref, hiMin = ref;
    if (nodePinRange && (*nodePinRange)[u].first >= 0) {
      loMax = std::min(loMax, (*nodePinRange)[u].first);
      hiMin = std::max(hiMin, (*nodePinRange)[u].second);
    }
    const LayerRanges &r = sc.ranges;
    const RangePick pick = r.cheapest(L, kInf, loMax, hiMin, !vdCache || sc.vdNonneg[u], [&](int rs, int lo, int hi) {
      return vdCache ? withStackDemand(u, ref, rs, lo, hi) : r.base[rs];
    });
    outTotal = pick.cost;
    if (pick.range >= 0) {
      outRange = {pick.range / L, pick.range % L};
      const int *choice = r.choice.data() + static_cast<size_t>(pick.range) * r.kids;
      outChoice.assign(choice, choice + r.kids);
    }
    return pick.any;
  }

  /// Fills the table's row for the edge above node u: per layer, the edge's wire and the cheapest way to finish below it.
  void solveNode(int u) {
    const int pe = sc.parentEdge[u];
    const LayerAssignDPIntSpan children = childrenOf(u);
    sc.choiceOff[pe] = static_cast<int>(sc.choiceFlat.size());
    sc.choiceFlat.resize(sc.choiceFlat.size() + static_cast<size_t>(L) * children.size(), 0);
    std::vector<int> &choice = sc.choiceTmp;
    for (int l = 0; l < L; ++l) {
      const double base = wireCost(pe, l);
      if (base >= kInf) {
        continue;
      }
      double nodeTotal;
      Range range;
      choice.clear();
      if (!resolve(u, l, children, nodeTotal, range, choice)) {
        continue; // no via-stack range covers every child at this parent layer
      }
      sc.dp[static_cast<size_t>(pe) * L + l] = base + nodeTotal;
      sc.rangeTable[static_cast<size_t>(pe) * L + l] = range;
      std::copy(choice.begin(), choice.end(), sc.choiceFlat.begin() + sc.choiceOff[pe] + l * children.size());
    }
  }

  /// The root has no parent edge to agree with: its children are resolved against every reference layer, and the cheapest is kept.
  LayerRootPick pickRoot() {
    const LayerAssignDPIntSpan children = childrenOf(0);
    LayerRootPick best;
    best.cost = kInf;
    sc.bestRootChoice.assign(children.size(), 0);
    for (int r = 0; r < L; ++r) {
      double total;
      Range range;
      sc.choiceTmp.clear();
      if (resolve(0, r, children, total, range, sc.choiceTmp) && total < best.cost) {
        best = {total, r, range};
        sc.bestRootChoice.assign(sc.choiceTmp.begin(), sc.choiceTmp.end());
      }
    }
    return best;
  }

  /// Solves the net: fills the tables, leaves first, and picks the root's layer; false when no assignment exists.
  bool solve(LayerRootPick &root) {
    listChildren();
    clearTables();
    for (auto it = sc.q.rbegin(); it != sc.q.rend(); ++it) {
      if (sc.parentEdge[*it] >= 0) { // the root is resolved after this loop
        solveNode(*it);
      }
    }
    root = pickRoot();
    return root.cost < kInf; // every real layer pair has finite via cost -- defensive only
  }

  /// Reads the choices back from the root down: every edge's layer and every other node's stack.
  void traceBack(std::vector<int> &edgeLayer, std::vector<std::pair<int, int>> &nodeStackRange) {
    std::vector<int> &stack = sc.stack;
    stack.clear();
    auto take = [&](const LayerAssignDPIntSpan &children, const int *layers) {
      for (size_t k = 0; k < children.size(); ++k) {
        edgeLayer[children[k]] = layers[k];
        stack.push_back(children[k]);
      }
    };
    take(childrenOf(0), sc.bestRootChoice.data());
    while (!stack.empty()) {
      const int e = stack.back();
      stack.pop_back();
      const int l = edgeLayer[e];
      const int u = (sc.parentEdge[t.edges[e].a] == e) ? t.edges[e].a : t.edges[e].b;
      nodeStackRange[u] = sc.rangeTable[static_cast<size_t>(e) * L + l];
      const LayerAssignDPIntSpan children = childrenOf(u);
      take(children, sc.choiceFlat.data() + sc.choiceOff[e] + l * children.size());
    }
  }

  /// PD39ROUTE_LA_DUMP: writes this call and its answer; `start` is when it began.
  void dump(const std::vector<int> &edgeLayer, const LayerRootPick &root, const std::vector<std::pair<int, int>> &nodeStackRange,
            std::chrono::steady_clock::time_point start) {
    const long long ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
    const double viaUnit = nthuCost ? (gScore.on ? gScore.unitVia : 1.0) : -1.0; // -1: usage-priced vias (not dumped)
    laDumpInstance(t, {L, kInf, viaUnit, vdCache, nodePinRange}, sc, {edgeLayer, root.layer, root.cost, nodeStackRange, ns},
                   [&](int ei, int l) { return wireCost(ei, l); }, [&](int u, int, int) { fillViaTerms(u); });
  }
};
