// pd39_core15.h -- part 15 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 13293-14148 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// Called once per round boundary (never mid-round, never per-net -- same
// discipline updateHistory's own header requires: `rvu` must be the
// settled, whole-run usage snapshot at a round boundary). `viaCap` is
// indexed by layer (viaCapacityPerLayerPair's own convention); a via site's
// layer is recovered from its flat index via `idx / (g.nx*g.ny)`, the exact
// inverse of viaIndex's own `(lowerLayer*ny+y)*nx+x` formula.
void updateViaHistory(const RoutingGrid &g, ViaPrices &vp, const RealViaUsage &rvu,
                       const std::vector<int> &viaCap, double histStep, HistMode mode,
                       double histFactor, int streakThreshold = 1, bool scaleByOverflow = false,
                       bool relaxEnabled = true, double ratioExponent = 1.0,
                       double exponentEscalation = 0.0) {
  size_t plane = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  for (size_t idx = 0; idx < rvu.usage.size(); ++idx) {
    int l = static_cast<int>(idx / plane);
    int cap = (l >= 0 && l < static_cast<int>(viaCap.size())) ? viaCap[l] : 1;
    if (cap <= 0) {
      continue;
    }
    long long usage = rvu.usage[idx];
    if (usage > cap) {
      ++vp.streak[idx];
      if (vp.streak[idx] < streakThreshold) {
        continue;
      }
      double ratio = scaleByOverflow ? static_cast<double>(usage) / cap : 1.0;
      double before = vp.hist[idx];
      if (mode == HistMode::kAdditive) {
        vp.hist[idx] = std::min(kHistoryCap, vp.hist[idx] + histStep * ratio);
        if (relaxEnabled) {
          vp.histOps.push(idx, {vp.hist[idx] - before, false});
        }
      } else if (mode == HistMode::kMultiplicative) {
        vp.hist[idx] = std::min(kHistoryCap, vp.hist[idx] * (1.0 + (histFactor - 1.0) * ratio));
        if (relaxEnabled) {
          vp.histOps.push(idx, {vp.hist[idx] / before, true});
        }
      } else {
        double effExponent =
            ratioExponent + exponentEscalation * static_cast<double>(vp.histOps.size(idx));
        vp.hist[idx] =
            std::min(kHistoryCap, vp.hist[idx] * detmath::pow(static_cast<double>(usage) / cap, effExponent));
        if (relaxEnabled) {
          vp.histOps.push(idx, {vp.hist[idx] / before, true});
        }
      }
    } else {
      vp.streak[idx] = 0;
      if (relaxEnabled && !vp.histOps.empty(idx)) {
        HistOp op = vp.histOps.pop(idx);
        vp.hist[idx] = op.multiplicative ? std::max(1.0, vp.hist[idx] / op.amountOrFactor)
                                          : std::max(1.0, vp.hist[idx] - op.amountOrFactor);
      }
    }
  }
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: LIFO-relaxable history cost on real
// per-layer wire edges -- a direct port of ViaPrices/updateViaHistory
// above (itself ported from kroute.cpp), keyed by real wire-edge index
// (g.hIndex/g.vIndex) instead of via-site index. See the file header for
// why this specifically targets the 57.6% "distribution-only" share of
// the real overflow gap that historyVia alone cannot reach.
// ---------------------------------------------------------------------------
struct WirePrices {
  std::vector<double> histH, histV;
  // pd35route (memory): 1-byte saturating streaks (were int); identical for
  // any streak threshold <= 255 (updateWireHistory refuses more).
  std::vector<uint8_t> streakH, streakV;
  OpStacks histOpsH, histOpsV; // pd35route: sparse (see OpStacks)
  explicit WirePrices(const RoutingGrid &g, bool allocate = true)
      : histH(allocate ? g.hCount() : 0, 1.0), histV(allocate ? g.vCount() : 0, 1.0),
        streakH(allocate ? g.hCount() : 0, 0), streakV(allocate ? g.vCount() : 0, 0) {}
};

// Called once per round boundary, same discipline as updateViaHistory.
// Deliberately no std::max(1, ...) clamp on the `usage > cap` trigger --
// unlike viaCap (an internal heuristic that is never legitimately zero),
// a real per-layer wire edge's declared capacity CAN legitimately be zero
// (a preferred-direction zeroing, or a .gr adjustment), and any usage
// there is a real, full-magnitude overflow gr_verify would charge in
// full -- the same lesson this file's own predecessor's metric fix
// established for the overflow-computation functions. The clamp still
// applies, correctly, inside the scaleByOverflow ratio term below, where
// capacity is used as a divisor, not compared for overflow.
void updateWireHistory(const RoutingGrid &g, WirePrices &wp, const RealUsage &ru, double histStep,
                        HistMode mode, double histFactor, int streakThreshold = 1,
                        bool scaleByOverflow = false, bool relaxEnabled = true,
                        double ratioExponent = 1.0, double exponentEscalation = 0.0) {
  if (streakThreshold > 255) {
    fail("wire history streak threshold above 255 (1-byte streaks)");
  }
  auto update = [&](std::vector<double> &hist, std::vector<uint8_t> &streak,
                     OpStacks &histOps, const std::vector<int32_t> &usage,
                     const std::vector<int> &cap) {
    for (size_t idx = 0; idx < usage.size(); ++idx) {
      long long u = usage[idx];
      int c = cap[idx];
      if (u > c) {
        if (streak[idx] < 255) {
          ++streak[idx];
        }
        if (streak[idx] < streakThreshold) {
          continue;
        }
        double ratio = scaleByOverflow ? static_cast<double>(u) / std::max(1, c) : 1.0;
        double before = hist[idx];
        if (mode == HistMode::kAdditive) {
          hist[idx] = std::min(kHistoryCap, hist[idx] + histStep * ratio);
          if (relaxEnabled) {
            histOps.push(idx, {hist[idx] - before, false});
          }
        } else if (mode == HistMode::kMultiplicative) {
          hist[idx] = std::min(kHistoryCap, hist[idx] * (1.0 + (histFactor - 1.0) * ratio));
          if (relaxEnabled) {
            histOps.push(idx, {hist[idx] / before, true});
          }
        } else {
          double effExponent =
              ratioExponent + exponentEscalation * static_cast<double>(histOps.size(idx));
          hist[idx] = std::min(
              kHistoryCap,
              hist[idx] * detmath::pow(static_cast<double>(u) / std::max(1, c), effExponent));
          if (relaxEnabled) {
            histOps.push(idx, {hist[idx] / before, true});
          }
        }
      } else {
        streak[idx] = 0;
        if (relaxEnabled && !histOps.empty(idx)) {
          HistOp op = histOps.pop(idx);
          hist[idx] = op.multiplicative ? std::max(1.0, hist[idx] / op.amountOrFactor)
                                         : std::max(1.0, hist[idx] - op.amountOrFactor);
        }
      }
    }
  };
  update(wp.histH, wp.streakH, wp.histOpsH, ru.h, g.hcap);
  update(wp.histV, wp.streakV, wp.histOpsV, ru.v, g.vcap);
}

// A net's real topology, reconstructed from rn.segs geometry rather than
// read from rn.mst -- see the file header for why rn.mst cannot be
// trusted (escalated/MSMV nets never update it). Every wire leg gets
// split at every other leg's endpoint that lies strictly inside its own
// span (a mid-span MSMV attachment point), so no edge's endpoint is ever
// buried inside another edge's span -- the result is a genuine tree.
struct NetTree {
  std::vector<Point> nodes;
  struct Edge {
    int a, b; // node indices
    bool horizontal;
    int cross, lo, hi;
  };
  std::vector<Edge> edges;
  std::vector<std::vector<int>> adj; // node index -> incident edge indices
};

/// Orders a layer-assignment tree's nodes breadth first from `root`: parent (-1 at the root), the edge's length and its index per
/// node. False when the nodes are not one tree (the caller then keeps the net's own row).
static bool treeRowsOrder(const NetTree &t, int root, std::vector<int> &order, std::vector<int> &parent, std::vector<int> &len,
                          std::vector<int> &viaEdge) {
  const size_t N = t.nodes.size();
  parent.assign(N, -2);
  len.assign(N, 0);
  viaEdge.assign(N, -1);
  order.assign(1, root);
  parent[static_cast<size_t>(root)] = -1;
  for (size_t k = 0; k < order.size(); ++k) {
    const int u = order[k];
    for (int ei : t.adj[static_cast<size_t>(u)]) {
      const NetTree::Edge &ed = t.edges[static_cast<size_t>(ei)];
      const int v = ed.a == u ? ed.b : ed.a;
      if (parent[static_cast<size_t>(v)] != -2) {
        continue;
      }
      parent[static_cast<size_t>(v)] = u;
      len[static_cast<size_t>(v)] = ed.hi - ed.lo;
      viaEdge[static_cast<size_t>(v)] = ei;
      order.push_back(v);
    }
  }
  return order.size() == N;
}

// Roots a layer-assignment NetTree at the driver and sets tEdgeRows for its edges, when PD39ROUTE_TIMING_TREE lists
// the net and it is biased (tLayerBias set). Fallback (driver or a sink not a node): leaves tEdgeRows null.
struct TreeRowsScope {
  const double *prevRows = tEdgeRows, *prevMax = tEdgeRowMax;
  TreeRowsScope(const Net *n, const NetTree &t, int L) {
    const TimingTree::Entry *e = gTimingTree.on() && tLayerBias ? gTimingTree.entryFor(n) : nullptr;
    if (!e || t.edges.empty() || static_cast<size_t>(L) != gTimingTree.R.size()) {
      return;
    }
    const size_t N = t.nodes.size();
    static thread_local std::vector<std::pair<long long, int>> byTile; // (tile, node), sorted
    byTile.resize(N);
    for (size_t v = 0; v < N; ++v) {
      byTile[v] = {(static_cast<long long>(t.nodes[v].y) << 32) | static_cast<unsigned>(t.nodes[v].x),
                   static_cast<int>(v)};
    }
    std::sort(byTile.begin(), byTile.end());
    auto nodeAt = [&](int x, int y) -> int {
      const long long k = (static_cast<long long>(y) << 32) | static_cast<unsigned>(x);
      auto it = std::lower_bound(byTile.begin(), byTile.end(), std::make_pair(k, INT_MIN));
      return it != byTile.end() && it->first == k ? it->second : -1;
    };
    static thread_local std::vector<int> order, parent, len, viaEdge;
    static thread_local std::vector<double> cap, crit, nodeRows, nodeMax, rows, rmax;
    const int root = n->pins.empty() ? -1 : nodeAt(n->pins[0].x, n->pins[0].y);
    cap.assign(N, 0.0);
    crit.assign(N, 0.0);
    bool ok = root >= 0;
    for (uint32_t k = e->s0; ok && k < e->s1; ++k) {
      const TimingTree::Sink &sk = gTimingTree.sinks[k];
      const int v = static_cast<size_t>(sk.pin) < n->pins.size()
                        ? nodeAt(n->pins[static_cast<size_t>(sk.pin)].x, n->pins[static_cast<size_t>(sk.pin)].y)
                        : -1;
      if (v < 0) {
        ok = false;
        break;
      }
      cap[static_cast<size_t>(v)] += sk.cap;
      crit[static_cast<size_t>(v)] += sk.crit;
    }
    if (!ok) {
      gTimingTree.fellBack.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    if (!treeRowsOrder(t, root, order, parent, len, viaEdge)) { // not one tree: keep the row
      gTimingTree.fellBack.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    gTimingTree.edgeRows(*e, order, parent, len, cap, crit, nodeRows, nodeMax);
    rows.assign(t.edges.size() * static_cast<size_t>(L), 0.0);
    rmax.assign(t.edges.size(), 0.0);
    for (size_t v = 0; v < N; ++v) {
      if (viaEdge[v] >= 0) {
        const size_t ei = static_cast<size_t>(viaEdge[v]);
        std::copy(nodeRows.begin() + static_cast<long>(v * static_cast<size_t>(L)),
                  nodeRows.begin() + static_cast<long>((v + 1) * static_cast<size_t>(L)),
                  rows.begin() + static_cast<long>(ei * static_cast<size_t>(L)));
        rmax[ei] = nodeMax[v];
      }
    }
    tEdgeRows = rows.data();
    tEdgeRowMax = rmax.data();
    gTimingTree.used.fetch_add(1, std::memory_order_relaxed);
  }
  ~TreeRowsScope() {
    tEdgeRows = prevRows;
    tEdgeRowMax = prevMax;
  }
};

// Returns false if the raw segment geometry doesn't reduce to a clean
// tree (a redundant/overlapping leg produced a cycle, or some other
// unexpected disconnection) -- callers must fall back to the
// independent-greedy path on failure, never treat a failed
// reconstruction as safe to route around silently. This is the
// self-protecting escape hatch this generation's own known risks
// disclose: giant nets and other least-exercised shapes degrade to
// fr5route's own already-proven-correct behavior rather than risking a
// new correctness bug on unusual topology.
// pd3route: `dropCycles` (kNthu mode) skips a tile stretch that would
// close a cycle instead of failing the whole net -- a cycle-closing
// stretch is redundant wire (its ends are already connected), so dropping
// it keeps the net connected and only removes wire. Without it a net whose
// wires form a cycle (e.g. a giant net's fixed-pattern route) fell back to
// the old greedy per-segment layer choice, which put adaptec1's 2271-pin
// n7807 on zero-capacity layers (all 16 of its remaining overflow, Part
// 62). `pinTiles`: pins lying on a wire become nodes too, so every edge is
// split at pins and a dropped stretch can never contain one.
// pd39route (Part 133): the same tree as buildNetTreeReference (below; kept
// for the self-test), in O(n log n). The reference re-sorted its whole node
// index every 16 new nodes and tested every pin against every leg -- both
// quadratic, and 43% of layer assignment's time on the nets of 10 ms or
// more (mempool_cluster_ranking, Part 132). Here: every node is known before
// the first edge (leg endpoints, then pins lying on a leg, in that order),
// so the first-seen order comes from one sort; pins are tested against legs
// sorted by line with a running maximum of their far ends; a leg's interior
// nodes are one range of nodes sorted by (line, position).
struct BuildNetTreeCand {
  long long key;
  int seq, x, y;
};

struct BuildNetTreeScratch {
  std::vector<BuildNetTreeCand> cand;
  std::vector<std::pair<long long, int>> index; // (key, node), sorted by key
  std::vector<std::pair<long long, int>> fresh; // nodes made after the index (defensive)
  std::vector<std::pair<int, int>> first;       // (sequence, cand position) of each key's first sighting
  std::vector<const Seg *> legs;
  std::vector<std::array<int, 3>> hLegs, vLegs; // (line, lo, running max of hi within the line)
  std::vector<std::array<int, 3>> byRow, byCol; // (y, x, node), (x, y, node)
  std::vector<int> uf;
  std::vector<std::pair<int, int>> onLine;
};

// buildNetTree, part 1: the next statements of the test
template <class T0> void buildNetTreePart1(T0 &t) {
  t.nodes.clear();
  t.edges.clear();
}

// buildNetTree, part 2: the next statements of the test
template <class T0> void buildNetTreePart2(T0 &sc) {
  sc.index.clear();
  sc.fresh.clear();
}

// buildNetTreeLambdaLookup: the body of the helper lookup of buildNetTree.
template <class T0> auto buildNetTreeLambdaLookup(T0 &sc, long long k) -> int {
  auto it = std::lower_bound(sc.index.begin(), sc.index.end(), std::make_pair(k, INT_MIN));
  if (it != sc.index.end() && it->first == k) {
    return it->second;
  }
  for (const auto &f : sc.fresh) {
    if (f.first == k) {
      return f.second;
    }
  }
  return -1;
}

// buildNetTreeLambdaNodeFor: the body of the helper nodeFor of buildNetTree.
template <class T0, class T1, class T2, class T3> auto buildNetTreeLambdaNodeFor(T0 &t, T1 &sc, T2 &keyOf, T3 &lookup, int x, int y) -> int {
  long long k = keyOf(x, y);
  int found = lookup(k);
  if (found >= 0) {
    return found;
  }
  int idx = static_cast<int>(t.nodes.size());
  t.nodes.push_back({x, y});
  sc.fresh.push_back({k, idx});
  sc.uf.push_back(idx); // only a malformed (diagonal) leg gets here; the reference wrote past its end
  return idx;
}

// buildNetTree, part 3: the next statements of the test
template <class T0, class T1> void buildNetTreePart3(T0 &segs, T1 &legs) {
  legs.clear();
  for (const Seg &s : segs) {
    if (s.l1 == s.l2 && (s.x1 != s.x2 || s.y1 != s.y2)) {
      legs.push_back(&s);
    }
  }
}

// buildNetTree, part 4: the next statements of the test
template <class T0> void buildNetTreePart4(T0 &cand) {
  cand.clear();
}

// buildNetTree, part 5: a leg on `line` with lo <= c <= hi exists
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void buildNetTreePart5(T0 &t, T1 &pinTiles, T2 &sc, T3 &keyOf, T4 &legs, T5 &cand, T6 &seq) {
  for (const Seg *s : legs) {
    cand.push_back({keyOf(s->x1, s->y1), seq++, s->x1, s->y1});
    cand.push_back({keyOf(s->x2, s->y2), seq++, s->x2, s->y2});
  }
  if (pinTiles && !pinTiles->empty()) {
    sc.hLegs.clear();
    sc.vLegs.clear();
    for (const Seg *s : legs) {
      if (s->y1 == s->y2) {
        sc.hLegs.push_back({s->y1, std::min(s->x1, s->x2), std::max(s->x1, s->x2)});
      } else if (s->x1 == s->x2) {
        sc.vLegs.push_back({s->x1, std::min(s->y1, s->y2), std::max(s->y1, s->y2)});
      }
    }
    for (auto *list : {&sc.hLegs, &sc.vLegs}) {
      std::sort(list->begin(), list->end());
      for (size_t j = 1; j < list->size(); ++j) {
        if ((*list)[j][0] == (*list)[j - 1][0]) {
          (*list)[j][2] = std::max((*list)[j][2], (*list)[j - 1][2]);
        }
      }
    }
    // a leg on `line` with lo <= c <= hi exists
    auto covered = [](const std::vector<std::array<int, 3>> &list, int line, int c) {
      auto it = std::upper_bound(list.begin(), list.end(), std::array<int, 3>{line, c, INT_MAX});
      if (it == list.begin()) {
        return false;
      }
      --it;
      return (*it)[0] == line && (*it)[2] >= c;
    };
    for (const Point &p : *pinTiles) {
      if (covered(sc.hLegs, p.y, p.x) || covered(sc.vLegs, p.x, p.y)) {
        cand.push_back({keyOf(p.x, p.y), seq++, p.x, p.y});
      }
    }
  }
  std::sort(cand.begin(), cand.end(), [](const BuildNetTreeCand &a, const BuildNetTreeCand &b) {
    return a.key != b.key ? a.key < b.key : a.seq < b.seq;
  });
  sc.first.clear();
  for (size_t j = 0; j < cand.size(); ++j) {
    if (j == 0 || cand[j].key != cand[j - 1].key) {
      sc.first.push_back({cand[j].seq, static_cast<int>(j)});
    }
  }
  std::sort(sc.first.begin(), sc.first.end());
  sc.index.resize(sc.first.size());
  for (size_t nidx = 0; nidx < sc.first.size(); ++nidx) {
    const BuildNetTreeCand &c = cand[static_cast<size_t>(sc.first[nidx].second)];
    t.nodes.push_back({c.x, c.y});
    sc.index[nidx] = {c.key, static_cast<int>(nidx)};
  }
}

// buildNetTree, part 6: the next statements of the test
template <class T0, class T1> void buildNetTreePart6(T0 &t, T1 &sc) {
  std::sort(sc.index.begin(), sc.index.end());

  sc.byRow.clear();
  sc.byCol.clear();
  for (int i = 0; i < static_cast<int>(t.nodes.size()); ++i) {
    sc.byRow.push_back({t.nodes[i].y, t.nodes[i].x, i});
    sc.byCol.push_back({t.nodes[i].x, t.nodes[i].y, i});
  }
  std::sort(sc.byRow.begin(), sc.byRow.end());
  std::sort(sc.byCol.begin(), sc.byCol.end());
}

// buildNetTree, part 7: the next statements of the test
template <class T0, class T1> void buildNetTreePart7(T0 &t, T1 &uf) {
  uf.resize(t.nodes.size());
  for (size_t i = 0; i < uf.size(); ++i) {
    uf[i] = static_cast<int>(i);
  }
}

// buildNetTreeLambdaFind: the body of the helper find of buildNetTree.
template <class T0> auto buildNetTreeLambdaFind(T0 &uf, int a) {
  while (uf[a] != a) {
    uf[a] = uf[uf[a]];
    a = uf[a];
  }
  return a;
}

// buildNetTreeLambdaAddEdge: the body of the helper addEdge of buildNetTree.
template <class T0, class T1, class T2> auto buildNetTreeLambdaAddEdge(T0 &t, T1 &uf, T2 &find, int a, int b, bool horizontal, int cross, int lo, int hi) {
  int ra = find(a), rb = find(b);
  if (ra == rb) {
    return false; // a cycle -- two legs already connect these nodes
  }
  uf[ra] = rb;
  t.edges.push_back({a, b, horizontal, cross, lo, hi});
  return true;
}

// buildNetTreeStep: one statement of buildNetTree that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4> std::optional<bool> buildNetTreeStep(T0 &dropCycles, T1 &sc, T2 &nodeFor, T3 &legs, T4 &addEdge) {
for (const Seg *s : legs) {
  bool horizontal = s->y1 == s->y2;
  int lo = horizontal ? std::min(s->x1, s->x2) : std::min(s->y1, s->y2);
  int hi = horizontal ? std::max(s->x1, s->x2) : std::max(s->y1, s->y2);
  int cross = horizontal ? s->y1 : s->x1;

  // the nodes strictly inside the leg, by position (one node per tile)
  std::vector<std::pair<int, int>> &onLine = sc.onLine; // (coord along axis, node index)
  onLine.clear();
  const std::vector<std::array<int, 3>> &line = horizontal ? sc.byRow : sc.byCol;
  for (auto it = std::upper_bound(line.begin(), line.end(), std::array<int, 3>{cross, lo, INT_MAX});
       it != line.end() && (*it)[0] == cross && (*it)[1] < hi; ++it) {
    onLine.push_back({(*it)[1], (*it)[2]});
  }

  int prevNode = nodeFor(horizontal ? lo : cross, horizontal ? cross : lo);
  int prevCoord = lo;
  for (auto &pr : onLine) {
    if (!addEdge(prevNode, pr.second, horizontal, cross, prevCoord, pr.first) && !dropCycles) {
      return std::optional<bool>(false);
    }
    prevNode = pr.second;
    prevCoord = pr.first;
  }
  int lastNode = nodeFor(horizontal ? hi : cross, horizontal ? cross : hi);
  if (!addEdge(prevNode, lastNode, horizontal, cross, prevCoord, hi) && !dropCycles) {
    return std::optional<bool>(false);
  }
}
  return std::nullopt;
}

// buildNetTree, part 8: the next statements of the test
template <class T0> void buildNetTreePart8(T0 &t) {
  if (t.adj.size() > t.nodes.size()) {
    t.adj.resize(t.nodes.size());
  }
  for (std::vector<int> &a : t.adj) {
    a.clear();
  }
  t.adj.resize(t.nodes.size());
  for (int i = 0; i < static_cast<int>(t.edges.size()); ++i) {
    t.adj[t.edges[i].a].push_back(i);
    t.adj[t.edges[i].b].push_back(i);
  }
}

bool buildNetTree(const std::vector<Seg> &segs, NetTree &t, bool dropCycles = false,
                  const std::vector<Point> *pinTiles = nullptr) {
  buildNetTreePart1(t);
  static thread_local BuildNetTreeScratch sc;
  buildNetTreePart2(sc);
  auto keyOf = [](int x, int y) { return (static_cast<long long>(x) << 32) ^ static_cast<unsigned>(y); };
  auto lookup = [&](long long k) -> int { return buildNetTreeLambdaLookup(sc, k); };
  auto nodeFor = [&](int x, int y) -> int { return buildNetTreeLambdaNodeFor(t, sc, keyOf, lookup, x, y); };
  std::vector<const Seg *> &legs = sc.legs;
  buildNetTreePart3(segs, legs);
  if (legs.empty()) {
    if (!segs.empty()) {
      nodeFor(segs.front().x1, segs.front().y1);
    }
    t.adj.clear(); // as before: a single-tile tree has no adjacency
    return true; // a single-tile net -- nothing to split or assign
  }
  std::vector<BuildNetTreeCand> &cand = sc.cand;
  buildNetTreePart4(cand);
  int seq = 0;
  buildNetTreePart5(t, pinTiles, sc, keyOf, legs, cand, seq);
  buildNetTreePart6(t, sc);
  std::vector<int> &uf = sc.uf;
  buildNetTreePart7(t, uf);
  auto find = [&](int a) { return buildNetTreeLambdaFind(uf, a); };
  auto addEdge = [&](int a, int b, bool horizontal, int cross, int lo, int hi) { return buildNetTreeLambdaAddEdge(t, uf, find, a, b, horizontal, cross, lo, hi); };
  if (auto optPart = buildNetTreeStep(dropCycles, sc, nodeFor, legs, addEdge)) {
    return std::move(*optPart);
  }
  buildNetTreePart8(t);
  if (t.edges.size() != t.nodes.size() - 1) {
    return false;
  }
  int root = find(0);
  for (size_t i = 1; i < t.nodes.size(); ++i) {
    if (find(static_cast<int>(i)) != root) {
      return false;
    }
  }
  return true;
}

// pd39route (Part 133): the pre-Part-133 tree builder, unchanged, kept only
// as the self-test's reference for buildNetTree above.
struct BuildNetTreeReferenceScratch {
  std::vector<std::pair<long long, int>> index; // (key, node), sorted by key
  std::vector<std::pair<long long, int>> fresh; // added since the last sort
  std::vector<const Seg *> legs;
  std::vector<std::pair<int, int>> byY, byX; // (coord, node), sorted
  std::vector<int> uf;
  std::vector<std::pair<int, int>> onLine;
};

// buildNetTreeReference, part 1: the next statements of the test
template <class T0> void buildNetTreeReferencePart1(T0 &t) {
  t.nodes.clear();
  t.edges.clear();
}

// buildNetTreeReference, part 2: the next statements of the test
template <class T0> void buildNetTreeReferencePart2(T0 &sc) {
  sc.index.clear();
  sc.fresh.clear();
}

// buildNetTreeReferenceLambdaNodeFor: the body of the helper nodeFor of buildNetTreeReference.
template <class T0, class T1, class T2, class T3> auto buildNetTreeReferenceLambdaNodeFor(T0 &t, T1 &sc, T2 &keyOf, T3 &lookup, int x, int y) -> int {
  long long k = keyOf(x, y);
  int found = lookup(k);
  if (found >= 0) {
    return found;
  }
  int idx = static_cast<int>(t.nodes.size());
  t.nodes.push_back({x, y});
  sc.fresh.push_back({k, idx});
  if (sc.fresh.size() >= 16) { // merge the recent ones into the sorted index
    sc.index.insert(sc.index.end(), sc.fresh.begin(), sc.fresh.end());
    std::sort(sc.index.begin(), sc.index.end());
    sc.fresh.clear();
  }
  return idx;
}

// buildNetTreeReference, part 3: the next statements of the test
template <class T0, class T1> void buildNetTreeReferencePart3(T0 &segs, T1 &legs) {
  legs.clear();
  for (const Seg &s : segs) {
    if (s.l1 == s.l2 && (s.x1 != s.x2 || s.y1 != s.y2)) {
      legs.push_back(&s);
    }
  }
}

// buildNetTreeReference, part 4: nodes by row and by column, in index order within each (as the
template <class T0, class T1, class T2, class T3, class T4> void buildNetTreeReferencePart4(T0 &t, T1 &pinTiles, T2 &sc, T3 &nodeFor, T4 &legs) {
  for (const Seg *s : legs) {
    nodeFor(s->x1, s->y1);
    nodeFor(s->x2, s->y2);
  }
  if (pinTiles) {
    for (const Point &p : *pinTiles) {
      for (const Seg *s : legs) {
        if ((s->y1 == s->y2 && p.y == s->y1 && p.x >= std::min(s->x1, s->x2) && p.x <= std::max(s->x1, s->x2)) ||
            (s->x1 == s->x2 && p.x == s->x1 && p.y >= std::min(s->y1, s->y2) && p.y <= std::max(s->y1, s->y2))) {
          nodeFor(p.x, p.y);
          break;
        }
      }
    }
  }

  // nodes by row and by column, in index order within each (as the
  // per-coordinate vectors of the std::map version held them)
  sc.byY.clear();
  sc.byX.clear();
  for (int i = 0; i < static_cast<int>(t.nodes.size()); ++i) {
    sc.byY.push_back({t.nodes[i].y, i});
    sc.byX.push_back({t.nodes[i].x, i});
  }
  std::sort(sc.byY.begin(), sc.byY.end());
  std::sort(sc.byX.begin(), sc.byX.end());
}

// buildNetTreeReference, part 5: the next statements of the test
template <class T0, class T1> void buildNetTreeReferencePart5(T0 &t, T1 &uf) {
  uf.resize(t.nodes.size());
  for (size_t i = 0; i < uf.size(); ++i) {
    uf[i] = static_cast<int>(i);
  }
}

// buildNetTreeReferenceStep: one statement of buildNetTreeReference that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5> std::optional<bool> buildNetTreeReferenceStep(T0 &t, T1 &dropCycles, T2 &sc, T3 &nodeFor, T4 &legs, T5 &addEdge) {
for (const Seg *s : legs) {
  bool horizontal = s->y1 == s->y2;
  int lo = horizontal ? std::min(s->x1, s->x2) : std::min(s->y1, s->y2);
  int hi = horizontal ? std::max(s->x1, s->x2) : std::max(s->y1, s->y2);
  int cross = horizontal ? s->y1 : s->x1;

  std::vector<std::pair<int, int>> &onLine = sc.onLine; // (coord along axis, node index)
  onLine.clear();
  const std::vector<std::pair<int, int>> &line = horizontal ? sc.byY : sc.byX;
  for (auto it = std::lower_bound(line.begin(), line.end(), std::make_pair(cross, INT_MIN));
       it != line.end() && it->first == cross; ++it) {
    int ni = it->second;
    int coord = horizontal ? t.nodes[ni].x : t.nodes[ni].y;
    if (coord > lo && coord < hi) {
      onLine.push_back({coord, ni});
    }
  }
  std::sort(onLine.begin(), onLine.end());

  int prevNode = nodeFor(horizontal ? lo : cross, horizontal ? cross : lo);
  int prevCoord = lo;
  for (auto &pr : onLine) {
    if (!addEdge(prevNode, pr.second, horizontal, cross, prevCoord, pr.first) && !dropCycles) {
      return std::optional<bool>(false);
    }
    prevNode = pr.second;
    prevCoord = pr.first;
  }
  int lastNode = nodeFor(horizontal ? hi : cross, horizontal ? cross : hi);
  if (!addEdge(prevNode, lastNode, horizontal, cross, prevCoord, hi) && !dropCycles) {
    return std::optional<bool>(false);
  }
}
  return std::nullopt;
}

// buildNetTreeReference, part 6: the next statements of the test
template <class T0> void buildNetTreeReferencePart6(T0 &t) {
  if (t.adj.size() > t.nodes.size()) {
    t.adj.resize(t.nodes.size());
  }
  for (std::vector<int> &a : t.adj) {
    a.clear();
  }
  t.adj.resize(t.nodes.size());
  for (int i = 0; i < static_cast<int>(t.edges.size()); ++i) {
    t.adj[t.edges[i].a].push_back(i);
    t.adj[t.edges[i].b].push_back(i);
  }
}

bool buildNetTreeReference(const std::vector<Seg> &segs, NetTree &t, bool dropCycles = false,
                           const std::vector<Point> *pinTiles = nullptr) {
  buildNetTreeReferencePart1(t);
  static thread_local BuildNetTreeReferenceScratch sc;
  buildNetTreeReferencePart2(sc);
  auto keyOf = [](int x, int y) { return (static_cast<long long>(x) << 32) ^ static_cast<unsigned>(y); };
  auto lookup = [&](long long k) -> int {
    auto it = std::lower_bound(sc.index.begin(), sc.index.end(), std::make_pair(k, INT_MIN));
    if (it != sc.index.end() && it->first == k) {
      return it->second;
    }
    for (const auto &f : sc.fresh) {
      if (f.first == k) {
        return f.second;
      }
    }
    return -1;
  };
  auto nodeFor = [&](int x, int y) -> int { return buildNetTreeReferenceLambdaNodeFor(t, sc, keyOf, lookup, x, y); };
  std::vector<const Seg *> &legs = sc.legs;
  buildNetTreeReferencePart3(segs, legs);
  if (legs.empty()) {
    if (!segs.empty()) {
      nodeFor(segs.front().x1, segs.front().y1);
    }
    t.adj.clear(); // as before: a single-tile tree has no adjacency
    return true; // a single-tile net -- nothing to split or assign
  }
  buildNetTreeReferencePart4(t, pinTiles, sc, nodeFor, legs);
  std::vector<int> &uf = sc.uf;
  buildNetTreeReferencePart5(t, uf);
  auto find = [&](int a) {
    while (uf[a] != a) {
      uf[a] = uf[uf[a]];
      a = uf[a];
    }
    return a;
  };
  auto addEdge = [&](int a, int b, bool horizontal, int cross, int lo, int hi) {
    int ra = find(a), rb = find(b);
    if (ra == rb) {
      return false; // a cycle -- two legs already connect these nodes
    }
    uf[ra] = rb;
    t.edges.push_back({a, b, horizontal, cross, lo, hi});
    return true;
  };
  if (auto optPart = buildNetTreeReferenceStep(t, dropCycles, sc, nodeFor, legs, addEdge)) {
    return std::move(*optPart);
  }
  buildNetTreeReferencePart6(t);
  if (t.edges.size() != t.nodes.size() - 1) {
    return false;
  }
  int root = find(0);
  for (size_t i = 1; i < t.nodes.size(); ++i) {
    if (find(static_cast<int>(i)) != root) {
      return false;
    }
  }
  return true;
}

// The tree DP itself, this generation's own fix (see the file header for
// the full derivation): rooted at node 0, for each edge e and each of
// its direction-matching candidate real layers l, dp[e][l] is the total
// cost of e's own wire on layer l plus the cheapest joint resolution of
// every child edge hanging off e's own far (child-side) node, resolved
// via `resolveNode` below -- one shared via-stack range per node, not a
// separate chain per child (fr6route's own overcounting bug). Computed
// bottom-up (leaves first); `childChoice[e][l]` and `edgeRangeTable[e][l]`
// record, respectively, which layer each child took and which stack
// range the node settled on to achieve that minimum, both read back
// during the top-down traceback into the `nodeStackRange` out-parameter
// (indexed by node, for `commitNetTree` to emit exactly one via chain
// per node from). The root itself has no parent edge to agree with, so
// its own direct children are resolved against every candidate "virtual
// reference layer" via the same `resolveNode` helper, and whichever is
// cheapest overall is kept (`rootLayer` out-parameter, plus
// `nodeStackRange[0]`).
// pd3route's layer-assignment cost constants (nthuCost mode). The penalty
// must exceed any via count one net can accumulate; nets here have at most
// ~1000 pins and a few thousand tree nodes, each stack at most 5 layers.
constexpr double kLaOverflowPenalty = 1e6;
constexpr double kLaBalance = 1e-4;

// Part 263 (trace only): PD39ROUTE_LA_DUMP=prefix,every writes every `every`-th layerAssignDP call that succeeds as
// a binary instance (prefix.<n>.bin): the tree, each node's pin layers, each edge's wire cost per layer and each
// node's via-demand terms as this call priced them, the answer, and the call's own time -- so a GPU version of the
// dynamic program can be timed offline on real problems (gr/gpu/la_metal_bench.mm). Never read by routing.
struct LaDump {
  std::string prefix;
  long long every = 0;
  std::atomic<long long> seen{0}, written{0};
};
LaDump gLaDump;

struct LayerAssignDPLaScratch {
  std::vector<int> parentEdge, q, childStart, childList, choiceOff, choiceFlat, choiceTmp, bestRootChoice, stack,
      rangeChoice, rangeOrder;
  std::vector<char> visited, rangeOk, vdReady, vdNonneg;
  std::vector<uint64_t> rangeCov;
  std::vector<double> runBest;
  std::vector<int> runLayer;
  std::vector<double> dp, rangeBase;
  std::vector<std::pair<int, int>> rangeTable;
  std::vector<std::array<std::pair<double, double>, 2>> vdTerm;
  std::vector<uint8_t> vdCount;
};

struct LayerAssignDPIntSpan {
  const int *p = nullptr;
  size_t n = 0;
  size_t size() const { return n; }
  int operator[](size_t i) const { return p[i]; }
  const int *begin() const { return p; }
  const int *end() const { return p + n; }
};

using Range = std::pair<int, int>;

// layerAssignDP, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void layerAssignDPPart1(T0 &t, T1 &edgeLayer, T2 &rootLayer, T3 &nodeStackRange, T4 &n) {
  edgeLayer.assign(t.edges.size(), 0);
  nodeStackRange.assign(n, {0, 0});
  rootLayer = 0;
}

// layerAssignDP, part 2: the next statements of the test
template <class T0, class T1> void layerAssignDPPart2(T0 &n, T1 &parentEdge) {
  parentEdge.assign(n, -1);
}

// layerAssignDP, part 3: the next statements of the test
template <class T0, class T1> void layerAssignDPPart3(T0 &n, T1 &visited) {
  visited.assign(n, 0);
}

// layerAssignDP, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3> void layerAssignDPPart4(T0 &t, T1 &parentEdge, T2 &visited, T3 &q) {
  q.assign(1, 0);
  visited[0] = 1;
  for (size_t qi = 0; qi < q.size(); ++qi) {
    int u = q[qi];
    for (int ei : t.adj[u]) {
      int v = (t.edges[ei].a == u) ? t.edges[ei].b : t.edges[ei].a;
      if (visited[v]) {
        continue;
      }
      visited[v] = 1;
      parentEdge[v] = ei;
      q.push_back(v);
    }
  }
}

// layerAssignDP, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void layerAssignDPPart5(T0 &t, T1 &n, T2 &sc, T3 &parentEdge) {
  sc.childStart.assign(n + 1, 0);
  sc.childList.clear();
  for (int v = 0; v < n; ++v) {
    for (int ei : t.adj[v]) {
      if (ei != parentEdge[v]) {
        sc.childList.push_back(ei);
      }
    }
    sc.childStart[v + 1] = static_cast<int>(sc.childList.size());
  }
}
